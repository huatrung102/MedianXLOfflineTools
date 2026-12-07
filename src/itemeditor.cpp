#include "itemeditor.h"
#include "itemdatabase.h"
#include "itemparser.h"
#include "propertiesdisplaymanager.h"
#include "resourcepathmanager.hpp"
#include "helpers.h"

#include <QDataStream>
#include <QDateTime>
#include <QMap>
#include <QPair>
#include <QSet>


namespace
{
// item bit layout, offsets without 'JM'
const int kStatIdLength = Enums::CharacterStats::StatCodeLength;
const int kStatListEnd = Enums::ItemProperties::End;
const int kIdentifiedFlagOffset = 4, kSocketedFlagOffset = 11, kCompactFlagOffset = 21, kJustSavedFlagOffset = 23, kRunewordFlagOffset = 26;
const int kVersionOffset = 32, kVersionLength = 10, kItemVersion = 101;
const int kInsertedItemsOffset = 92, kInsertedItemsLength = 3, kSeedOffset = 95, kSeedLength = 32; // seed: D2MOO dwInitSeed, MXLOT's guid
const int kSocketsLength = 4, kRunewordIdLength = 16, kSetItemIdLength = 15, kAutoPrefixLength = 11, kMagicAffixLength = 11, kQuantityLength = 9;
const int kIsPrefixStat = 410, kIsSuffixStat = 411; // Sigma's affix counters, every magic affix adds one
const int kSocketedLocation = 6, kSetListsNumber = 5;
const int kThrowMinDamage = 159, kThrowMaxDamage = 160, kItemMinDamagePercent = 18;

typedef QPair<int, quint32> StatKey; // stat id, param
typedef QMap<StatKey, qint64> StatValues;

bool fail(QString *error, const QString &message)
{
    if (error)
        *error = message;
    return false;
}

// ItemInfo::bitString is reversed: item bit k (counted from the item start, 'JM' excluded) is at index length - 1 - k
QString fieldBits(quint64 value, int width) { return binaryStringFromNumber(value, false, width); }
QString bitRange(const QString &bits, int from, int to) { return bits.mid(bits.length() - to, to - from); }
quint64 readBits(const QString &bits, int offset, int width) { return bits.mid(bits.length() - offset - width, width).toULongLong(0, 2); }
void writeBits(QString &bits, int offset, int width, quint64 value) { bits.replace(bits.length() - offset - width, width, fieldBits(value, width)); }
void insertBits(QString &bits, int offset, const QString &field) { bits.insert(bits.length() - offset, field); }
void removeBits(QString &bits, int offset, int width) { bits.remove(bits.length() - offset - width, width); }
bool fitsBits(qint64 value, int width) { return value >= 0 && width < 63 && value < (static_cast<qint64>(1) << width); }

void padToBytes(QString &bits)
{
    if (int extraBits = bits.length() % 8)
        bits.prepend(QString(8 - extraBits, kZeroChar));
}

class BitBuilder
{
public:
    void append(quint64 value, int width) { _bits.prepend(fieldBits(value, width)); }
    void appendBits(const QString &reversedBits) { _bits.prepend(reversedBits); }
    void appendCode(const QByteArray &code)
    {
        QByteArray padded = code.leftJustified(4, ' ', true);
        for (int i = 0; i < 4; ++i)
            append(static_cast<quint8>(padded.at(i)), 8);
    }
    const QString &bits() const { return _bits; }

private:
    QString _bits;
};

QByteArray bytesFromBits(const QString &bits)
{
    QByteArray bytes;
    for (int i = 0, n = bits.length(); i < n; i += 8)
        bytes.prepend(static_cast<char>(bits.mid(i, 8).toShort(0, 2)));
    return bytes;
}

quint32 randomGuid()
{
    static quint32 state = 0;
    if (!state)
        state = static_cast<quint32>(QDateTime::currentMSecsSinceEpoch()) ^ static_cast<quint32>(QCoreApplication::applicationPid()) ^ 0x9E3779B9u;
    // xorshift32
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

QString statListBits(const ItemStatList &stats) // validated stats, returns reversed bits including the terminator
{
    BitBuilder builder;
    foreach (const ItemStat &stat, stats)
    {
        ItemPropertyTxt *txt = ItemDataBase::Properties()->value(stat.id);
        builder.append(stat.id, kStatIdLength);
        if (txt->paramBits)
            builder.append(stat.param, txt->paramBits);
        QList<int> group = ItemEditor::statGroup(stat.id);
        for (int i = 0; i < group.size(); ++i)
        {
            ItemPropertyTxt *memberTxt = ItemDataBase::Properties()->value(group.at(i));
            builder.append(static_cast<quint64>(static_cast<qint64>(stat.values.at(i)) + memberTxt->add), memberTxt->bits);
        }
    }
    builder.append(kStatListEnd, kStatIdLength);
    return builder.bits();
}

bool readStatList(const QString &bits, int offset, ItemStatList *stats, int *endOffset)
{
    stats->clear();
    for (int pos = offset, length = bits.length(); offset >= 0 && pos + kStatIdLength <= length;)
    {
        int id = static_cast<int>(readBits(bits, pos, kStatIdLength));
        pos += kStatIdLength;
        if (id == kStatListEnd)
        {
            *endOffset = pos;
            return true;
        }

        ItemPropertyTxt *txt = ItemDataBase::Properties()->value(id);
        if (!txt || !txt->bits)
            return false;
        ItemStat stat;
        stat.id = id;
        if (txt->paramBits)
        {
            if (pos + txt->paramBits > length)
                return false;
            stat.param = static_cast<quint32>(readBits(bits, pos, txt->paramBits));
            pos += txt->paramBits;
        }
        foreach (int memberId, ItemEditor::statGroup(id))
        {
            ItemPropertyTxt *memberTxt = ItemDataBase::Properties()->value(memberId);
            if (!memberTxt || !memberTxt->bits || pos + memberTxt->bits > length)
                return false;
            stat.values << static_cast<int>(static_cast<qint64>(readBits(bits, pos, memberTxt->bits)) - memberTxt->add);
            pos += memberTxt->bits;
        }
        stats->append(stat);
    }
    return false;
}

// reads 'JM'-less item bits (padded) and optional socketed items; returns 0 unless everything reads back unchanged
ItemInfo *parseItemBits(const QString &bits, const QStringList &childrenBits)
{
    QByteArray bytes = ItemParser::kItemHeader + bytesFromBits(bits);
    foreach (const QString &childBits, childrenBits)
        bytes += ItemParser::kItemHeader + bytesFromBits(childBits);

    QDataStream ds(bytes);
    ds.setByteOrder(QDataStream::LittleEndian);
    ItemInfo *parsed = ItemParser::parseItem(ds, bytes);

    bool ok = parsed && parsed->status == ItemInfo::Ok && parsed->bitString == bits && parsed->socketablesInfo.size() == childrenBits.size();
    for (int i = 0; ok && i < childrenBits.size(); ++i)
    {
        ItemInfo *child = parsed->socketablesInfo.at(i);
        ok = child && child->status == ItemInfo::Ok && child->bitString == childrenBits.at(i);
    }
    if (!ok)
    {
        delete parsed;
        return 0;
    }
    return parsed;
}

// replaces the item's fields with the re-read ones, keeping what the loaders set from the save file layout
void adoptParsedItem(ItemInfo *item, ItemInfo *parsed, bool adoptChildren)
{
    int location = item->location, storage = item->storage, row = item->row, column = item->column, whereEquipped = item->whereEquipped;
    quint32 plugyPage = item->plugyPage;
    bool shouldDeleteEverything = item->shouldDeleteEverything;
    PropertiesMultiMap oldProps = item->props, oldRwProps = item->rwProps;
    ItemsList oldChildren = item->socketablesInfo;

    *item = *parsed;
    item->location = location;
    item->storage = storage;
    item->row = row;
    item->column = column;
    item->whereEquipped = whereEquipped;
    item->plugyPage = plugyPage;
    item->shouldDeleteEverything = shouldDeleteEverything;
    item->hasChanged = true;

    if (adoptChildren)
    {
        qDeleteAll(oldChildren);
        parsed->socketablesInfo.clear();
    }
    else
        item->socketablesInfo = oldChildren; // the re-read copies stay in parsed and are deleted with it
    parsed->props.clear();
    parsed->rwProps.clear();
    qDeleteAll(oldProps);
    qDeleteAll(oldRwProps);
    delete parsed;
}

bool replaceItemBits(ItemInfo *item, const QString &dataBits, const QStringList *newChildrenBits, QString *error)
{
    QString bits = dataBits;
    padToBytes(bits);
    QStringList childrenBits;
    if (newChildrenBits)
        childrenBits = *newChildrenBits;
    else
        foreach (ItemInfo *child, item->socketablesInfo)
            childrenBits << child->bitString;

    ItemInfo *parsed = parseItemBits(bits, childrenBits);
    if (!parsed || parsed->rwPropsEndOffset != dataBits.length())
    {
        delete parsed;
        return fail(error, ItemEditor::tr("The changed item could not be read back, so the change was not applied."));
    }
    adoptParsedItem(item, parsed, newChildrenBits != 0);
    return true;
}

QString socketedItemBits(const QByteArray &code, int socketIndex, quint64 version)
{
    BitBuilder builder;
    builder.append((1u << kIdentifiedFlagOffset) | (1u << kCompactFlagOffset) | (1u << kJustSavedFlagOffset), 32);
    builder.append(version, kVersionLength);
    builder.append(kSocketedLocation, 3);
    builder.append(0, 4);           // body position
    builder.append(socketIndex, 4); // column
    builder.append(0, 4);           // row
    builder.append(0, 3);           // storage
    builder.appendCode(code);
    QString bits = builder.bits();
    padToBytes(bits);
    return bits;
}

void addStat(StatValues *values, int statId, quint32 param, qint64 value, bool replace)
{
    if (statId < 0 || !value) // the game doesn't add zero values
        return;
    StatKey key(statId, param);
    if (replace)
        (*values)[key] = value;
    else
        (*values)[key] += value;
}

int damageBonus(int baseDamage, int bonus, bool isMinimum) // keeps base + bonus above zero like the game
{
    if (baseDamage && baseDamage + bonus <= 0)
        return isMinimum ? 1 - baseDamage : -baseDamage;
    return bonus;
}

void addDamage(StatValues *values, const ItemBase *base, int value, bool isMinimum)
{
    bool isWeapon = ItemParser::itemTypesInheritFromType(base->types, "weap");
    int oneHand = isMinimum ? base->min1hDmg : base->max1hDmg, twoHand = isMinimum ? base->min2hDmg : base->max2hDmg, thrown = isMinimum ? base->minThrowDmg : base->maxThrowDmg;
    if (!isWeapon || oneHand || !twoHand)
        addStat(values, isMinimum ? Enums::ItemProperties::MinimumDamage : Enums::ItemProperties::MaximumDamage, 0, damageBonus(oneHand, value, isMinimum), false);
    if (!isWeapon || twoHand || !oneHand)
        addStat(values, isMinimum ? Enums::ItemProperties::MinimumDamageSecondary : Enums::ItemProperties::MaximumDamageSecondary, 0, damageBonus(twoHand, value, isMinimum), false);
    if (!isWeapon || base->isThrowable)
        addStat(values, isMinimum ? kThrowMinDamage : kThrowMaxDamage, 0, damageBonus(thrown, value, isMinimum), false);
}

struct NewItem
{
    QByteArray code;
    int ilvl, quality, setItemId, autoPrefix;
    ItemStatList mainStats, setStats[kSetListsNumber];

    NewItem() : ilvl(1), quality(Enums::ItemQuality::Normal), setItemId(0), autoPrefix(0) {}
};

bool hasStat(const ItemStatList &stats, int statId)
{
    foreach (const ItemStat &stat, stats)
        if (stat.id == statId)
            return true;
    return false;
}

ItemInfo *buildItem(const NewItem &spec, const ItemBase *base, QString *error)
{
    using namespace Enums;
    if (ItemParser::itemTypesInheritFromType(base->types, "book"))
    {
        fail(error, ItemEditor::tr("Tomes cannot be created."));
        return 0;
    }
    for (int i = 0; i < kSetListsNumber; ++i)
        foreach (const ItemStat &stat, spec.mainStats + spec.setStats[i])
            if (!ItemEditor::isStatValid(stat, error))
                return 0;

    bool isArmor = ItemParser::itemTypesInheritFromType(base->types, "armo"), isWeapon = ItemParser::itemTypesInheritFromType(base->types, "weap");
    BitBuilder builder;
    builder.append((1u << kIdentifiedFlagOffset) | (1u << kJustSavedFlagOffset), 32);
    builder.append(kItemVersion, kVersionLength);
    builder.append(ItemLocation::Stored, 3);
    builder.append(0, 4); // body position
    builder.append(0, 4); // column
    builder.append(0, 4); // row
    builder.append(ItemStorage::Inventory, 3);
    builder.appendCode(spec.code);
    builder.append(0, kInsertedItemsLength);
    builder.append(randomGuid(), 32);
    builder.append(qBound(1, spec.ilvl, static_cast<int>(ItemEditor::MaxItemLevel)), 7);
    builder.append(spec.quality, 4);
    builder.append(base->varInvGfx ? 1 : 0, 1); // variable graphics flag + index
    if (base->varInvGfx)
        builder.append(0, 3);
    builder.append(spec.autoPrefix ? 1 : 0, 1);
    if (spec.autoPrefix)
        builder.append(spec.autoPrefix, kAutoPrefixLength);
    if (spec.quality == ItemQuality::Set)
        builder.append(spec.setItemId, kSetItemIdLength);
    else if (spec.quality == ItemQuality::Magic)
    {
        builder.append(0, kMagicAffixLength); // no prefix
        builder.append(0, kMagicAffixLength); // no suffix
    }
    builder.append(0, 1); // realm data flag

    if (isArmor)
    {
        ItemPropertyTxt *txt = ItemDataBase::Properties()->value(ItemProperties::Defence);
        int defense = base->maxDefense;
        if (hasStat(spec.mainStats, ItemProperties::EnhancedDefence) || hasStat(spec.mainStats, ItemProperties::Defence))
            ++defense; // the game raises the base defense of such items above the maximum
        if (!fitsBits(static_cast<qint64>(defense) + txt->add, txt->bits))
        {
            fail(error, ItemEditor::tr("The defense of the base item doesn't fit in the item."));
            return 0;
        }
        builder.append(defense + txt->add, txt->bits);
    }
    if (isArmor || isWeapon)
    {
        ItemPropertyTxt *maxTxt = ItemDataBase::Properties()->value(ItemProperties::DurabilityMax), *txt = ItemDataBase::Properties()->value(ItemProperties::Durability);
        int durability = base->hasNoDurability ? 0 : base->durability;
        builder.append(durability + maxTxt->add, maxTxt->bits);
        if (durability)
            builder.append(durability + txt->add, txt->bits);
    }
    if (base->isStackable)
        builder.append(qMin(static_cast<int>(base->maxStack), (1 << kQuantityLength) - 1), kQuantityLength);

    int setListsMask = 0;
    if (spec.quality == ItemQuality::Set)
    {
        for (int i = 0; i < kSetListsNumber; ++i)
            if (!spec.setStats[i].isEmpty())
                setListsMask |= 1 << i;
        builder.append(setListsMask, kSetListsNumber);
    }
    builder.appendBits(statListBits(spec.mainStats));
    for (int i = 0; i < kSetListsNumber; ++i)
        if (setListsMask & (1 << i))
            builder.appendBits(statListBits(spec.setStats[i]));

    QString bits = builder.bits();
    int dataLength = bits.length();
    padToBytes(bits);
    ItemInfo *item = parseItemBits(bits, QStringList());
    if (!item || item->rwPropsEndOffset != dataLength)
    {
        delete item;
        fail(error, ItemEditor::tr("The new item could not be read back."));
        return 0;
    }
    item->hasChanged = true;
    item->row = item->column = -1;
    return item;
}
} // namespace


QList<int> ItemEditor::statGroup(int statId)
{
    using namespace Enums;
    QList<int> group;
    group << statId;
    switch (statId)
    {
    case ItemProperties::EnhancedDamage:
        group << kItemMinDamagePercent;
        break;
    case ItemProperties::MinimumDamageFire: case ItemProperties::MinimumDamageLightning: case ItemProperties::MinimumDamageMagic:
        group << statId + 1;
        break;
    case ItemProperties::MinimumDamageCold: case ItemProperties::MinimumDamagePoison:
        group << statId + 1 << statId + 2; // max damage and length
        break;
    default:
        break;
    }
    return group;
}

bool ItemEditor::isSavableStat(int statId)
{
    ItemPropertyTxt *txt = statId >= 0 && statId < kStatListEnd ? ItemDataBase::Properties()->value(statId) : 0;
    return txt && txt->bits > 0;
}

qint64 ItemEditor::minStatValue(int statId)
{
    ItemPropertyTxt *txt = ItemDataBase::Properties()->value(statId);
    return txt ? -static_cast<qint64>(txt->add) : 0;
}

qint64 ItemEditor::maxStatValue(int statId)
{
    ItemPropertyTxt *txt = ItemDataBase::Properties()->value(statId);
    return txt && txt->bits ? (static_cast<qint64>(1) << txt->bits) - 1 - txt->add : 0;
}

quint32 ItemEditor::maxStatParam(int statId)
{
    ItemPropertyTxt *txt = ItemDataBase::Properties()->value(statId);
    return txt && txt->paramBits ? static_cast<quint32>((static_cast<quint64>(1) << txt->paramBits) - 1) : 0;
}

QString ItemEditor::statName(int statId)
{
    ItemPropertyTxt *txt = ItemDataBase::Properties()->value(statId);
    return txt ? QString::fromLatin1(txt->stat) : QString::number(statId);
}

bool ItemEditor::isStatValid(const ItemStat &stat, QString *error)
{
    using namespace Enums;
    if (!isSavableStat(stat.id))
        return fail(error, tr("Property %1 cannot be stored in items.").arg(stat.id));
    QList<int> group = statGroup(stat.id);
    if (stat.values.size() != group.size())
        return fail(error, tr("Property %1 needs %2 value(s).").arg(stat.id).arg(group.size()));
    if (stat.param > maxStatParam(stat.id))
        return fail(error, tr("The parameter of %1 must be between 0 and %2.").arg(statName(stat.id)).arg(maxStatParam(stat.id)));
    for (int i = 0; i < group.size(); ++i)
    {
        int memberId = group.at(i);
        if (!isSavableStat(memberId))
            return fail(error, tr("Property %1 cannot be stored in items.").arg(memberId));
        qint64 value = stat.values.at(i);
        if (value < minStatValue(memberId) || value > maxStatValue(memberId))
            return fail(error, tr("The value of %1 must be between %2 and %3.").arg(statName(memberId)).arg(minStatValue(memberId)).arg(maxStatValue(memberId)));
    }

    // values that the item description code uses as indices
    int skillsCount = ItemDataBase::Skills()->size();
    ItemPropertyTxt *txt = ItemDataBase::Properties()->value(stat.id);
    if ((stat.id == ItemProperties::ChargedSkill || ItemDataBase::isCtcProperty(stat.id)) && static_cast<int>(stat.param >> 6) >= skillsCount)
        return fail(error, tr("Skill %1 doesn't exist.").arg(stat.param >> 6));
    if ((txt->descFunc == 33 || txt->descFunc == 37) && static_cast<int>(stat.param) >= skillsCount)
        return fail(error, tr("Skill %1 doesn't exist.").arg(stat.param));
    if (stat.id == ItemProperties::ClassRestriction && (stat.values.at(0) < 0 || stat.values.at(0) > ClassName::classes().size()))
        return fail(error, tr("The class restriction must be between 0 (none) and %1.").arg(ClassName::classes().size()));
    return true;
}

QString ItemEditor::statDescription(const ItemStat &stat)
{
    QString error;
    if (!isStatValid(stat, &error))
        return error;

    QList<int> group = statGroup(stat.id);
    if (stat.id == Enums::ItemProperties::EnhancedDamage)
        return ItemParser::kEnhancedDamageFormat().arg(qMin(stat.values.at(0), stat.values.at(1)));

    QStringList parts;
    for (int i = 0; i < group.size(); ++i)
    {
        ItemProperty prop(stat.values.at(i), i == 0 ? stat.param : 0);
        ItemParser::createDisplayStringForPropertyWithId(group.at(i), &prop);
        QString text = prop.displayString.isEmpty() ? PropertiesDisplayManager::propertyDisplay(&prop, group.at(i)) : prop.displayString;
        ItemDataBase::removeColorCodesFromString(text);
        text.replace(QLatin1String("\\n"), QLatin1String(" ")).replace(QLatin1Char('\n'), QLatin1Char(' '));
        text = text.trimmed();
        if (text.isEmpty()) // the game doesn't show it
        {
            text = statName(group.at(i));
            if (i == 0 && maxStatParam(stat.id))
                text += QString("[%1]").arg(stat.param);
            text += QString(" = %1").arg(stat.values.at(i));
        }
        parts << text;
    }
    return parts.join(QLatin1String(", "));
}

bool ItemEditor::canEdit(ItemInfo *item, QString *reason)
{
    if (!item)
        return fail(reason, tr("No item is selected."));
    if (item->isEar || !item->isExtended)
        return fail(reason, tr("Only items with extended data can be edited (not ears, potions, gems, runes and other simple items)."));
    if (item->status != ItemInfo::Ok)
        return fail(reason, tr("The item was not read correctly, so it can't be edited."));
    if (!ItemDataBase::hasItemEditorData())
        return fail(reason, tr("The item editor data files are missing in '%1'.").arg(ResourcePathManager::dataPathForFileName(QString())));

    ItemStatList mainStats, runewordStats;
    if (!readStats(item, &mainStats, &runewordStats, reason))
        return false;
    int padding = item->bitString.length() - item->rwPropsEndOffset;
    if (padding < 0 || padding >= 8 || item->bitString.left(padding).contains(QLatin1Char('1')))
        return fail(reason, tr("The item contains data that this program doesn't understand, so it can't be edited."));
    return true;
}

bool ItemEditor::readStats(ItemInfo *item, ItemStatList *mainStats, ItemStatList *runewordStats, QString *error)
{
    if (item->socketsNumberOffset < 0 || item->propsOffset < item->socketsNumberOffset || item->propsEndOffset < item->propsOffset
        || item->rwPropsOffset < item->propsEndOffset || item->rwPropsEndOffset < item->rwPropsOffset)
        return fail(error, tr("The layout of the item is unknown, so it can't be edited."));

    int endOffset = -1;
    if (!readStatList(item->bitString, item->propsOffset, mainStats, &endOffset) || endOffset != item->propsEndOffset)
        return fail(error, tr("The item properties could not be read."));
    runewordStats->clear();
    if (item->isRW && (!readStatList(item->bitString, item->rwPropsOffset, runewordStats, &endOffset) || endOffset != item->rwPropsEndOffset))
        return fail(error, tr("The runeword properties could not be read."));
    return true;
}

int ItemEditor::maxSockets(ItemInfo *item)
{
    return item ? maxSockets(ItemDataBase::Items()->value(item->itemType), item->ilvl) : 0;
}

int ItemEditor::maxSockets(const ItemBase *base, int ilvl)
{
    if (!base || !base->hasEditorData)
        return 0;
    int typeMaxSockets = ilvl > 40 ? base->maxSockets40 : (ilvl > 25 ? base->maxSockets25 : base->maxSockets1);
    return qMin(qMin(static_cast<int>(base->gemSockets), typeMaxSockets), static_cast<int>(MaxSockets));
}

bool ItemEditor::applyEdits(ItemInfo *item, int sockets, const ItemStatList &mainStats, const ItemStatList &runewordStats, QString *error)
{
    if (!canEdit(item, error))
        return false;

    int currentSockets = socketsCount(item);
    if (sockets != currentSockets)
    {
        int limit = qMax(maxSockets(item), currentSockets);
        if (item->isRW)
            return fail(error, tr("The number of sockets of a runeword can't be changed."));
        if (sockets < item->socketablesNumber)
            return fail(error, tr("The item has %1 inserted item(s), so it needs at least as many sockets.").arg(item->socketablesNumber));
        if (sockets < 0 || sockets > limit)
            return fail(error, tr("This item can have at most %1 socket(s).").arg(limit));
    }
    if (!item->isRW && !runewordStats.isEmpty())
        return fail(error, tr("Only runewords have runeword properties."));
    foreach (const ItemStat &stat, mainStats + runewordStats)
        if (!isStatValid(stat, error))
            return false;

    QString data = item->bitString.right(item->rwPropsEndOffset);
    QString header = bitRange(data, 0, item->propsOffset);
    if (sockets != currentSockets)
    {
        if (item->isSocketed && sockets > 0)
            writeBits(header, item->socketsNumberOffset, kSocketsLength, sockets);
        else if (item->isSocketed)
        {
            removeBits(header, item->socketsNumberOffset, kSocketsLength);
            writeBits(header, kSocketedFlagOffset, 1, 0);
        }
        else
        {
            insertBits(header, item->socketsNumberOffset, fieldBits(sockets, kSocketsLength));
            writeBits(header, kSocketedFlagOffset, 1, 1);
        }
    }
    QString setLists = bitRange(data, item->propsEndOffset, item->rwPropsOffset);
    QString newData = (item->isRW ? statListBits(runewordStats) : QString()) + setLists + statListBits(mainStats) + header;
    return replaceItemBits(item, newData, 0, error);
}

QString ItemEditor::runewordName(const RunewordTxt *runeword)
{
    QString name = ItemDataBase::stringFromTblKey(QString::fromLatin1(runeword->nameKey));
    if (name.isEmpty())
        name = QString::fromLatin1(runeword->nameKey);
    ItemDataBase::removeColorCodesFromString(name);
    return name.replace(QLatin1String("\\n"), QLatin1String(" "));
}

bool ItemEditor::canMakeRuneword(ItemInfo *item, const RunewordTxt *runeword, QString *reason)
{
    using namespace Enums;
    if (!canEdit(item, reason))
        return false;
    if (!runeword || !runeword->isComplete || runeword->runes.isEmpty() || runeword->runes.size() > MaxSockets)
        return fail(reason, tr("This runeword can't be made."));
    if (runeword->runes.contains(ItemDataBase::kJewelType))
        return fail(reason, tr("Jewelwords are not supported."));
    if (item->isRW)
        return fail(reason, tr("The item is a runeword already."));
    if (item->quality != ItemQuality::LowQuality && item->quality != ItemQuality::Normal && item->quality != ItemQuality::HighQuality)
        return fail(reason, tr("Runewords can only be made in low quality, normal or superior items."));
    if (item->socketablesNumber > 0)
        return fail(reason, tr("Something is inserted in the item already."));

    ItemBase *base = ItemDataBase::Items()->value(item->itemType);
    if (!ItemParser::itemTypesInheritFromTypes(base->types, runeword->allowedTypes)
        || (!runeword->excludedTypes.isEmpty() && ItemParser::itemTypesInheritFromTypes(base->types, runeword->excludedTypes)))
        return fail(reason, tr("This runeword can't be made in this type of item."));
    int runes = runeword->runes.size(), limit = qMax(maxSockets(item), socketsCount(item));
    if (runes > limit)
        return fail(reason, tr("The runeword needs %1 socket(s), but this item can have at most %2.").arg(runes).arg(limit));
    foreach (const QByteArray &rune, runeword->runes)
        if (!ItemDataBase::Items()->contains(rune))
            return fail(reason, tr("Rune '%1' is unknown.").arg(QString::fromLatin1(rune)));
    return true;
}

QList<RunewordTxt *> ItemEditor::runewordsForItem(ItemInfo *item)
{
    QList<RunewordTxt *> runewords;
    if (canEdit(item))
        foreach (RunewordTxt *runeword, *ItemDataBase::RunewordsTxt())
            if (canMakeRuneword(item, runeword))
                runewords << runeword;
    return runewords;
}

namespace
{
// an item type and every type it inherits from (its parents, their parents...)
void addTypeWithParents(const QByteArray &type, QSet<QByteArray> *types)
{
    if (type.isEmpty() || types->contains(type))
        return;
    types->insert(type);
    foreach (const QByteArray &parent, ItemDataBase::ItemTypes()->value(type).baseItemTypes)
        addTypeWithParents(parent, types);
}

bool containsAny(const QSet<QByteArray> &types, const QList<QByteArray> &codes)
{
    foreach (const QByteArray &code, codes)
        if (types.contains(code))
            return true;
    return false;
}

// for every item type, also the parents of the types of the base items: the classes of the base items of that type, as bits of ItemEditor::runewordClassMask()
const QHash<QByteArray, int> &itemTypeClassMasks()
{
    static QHash<QByteArray, int> masks;
    if (masks.isEmpty())
    {
        const QHash<QByteArray, ItemBase *> &bases = *ItemDataBase::Items();
        for (QHash<QByteArray, ItemBase *>::const_iterator it = bases.constBegin(); it != bases.constEnd(); ++it)
        {
            const ItemBase *base = it.value();
            int bit = ItemEditor::itemClassMask(base);
            QSet<QByteArray> types;
            foreach (const QByteArray &type, base->types)
                addTypeWithParents(type, &types);
            foreach (const QByteArray &type, types)
                masks[type] |= bit;
        }
    }
    return masks;
}
} // namespace

int ItemEditor::itemClassMask(const ItemBase *base)
{
    return base && base->classCode >= 0 && base->classCode < ClassesCount ? 1 << base->classCode : static_cast<int>(OtherClassBit);
}

int ItemEditor::runewordClassMask(const RunewordTxt *runeword)
{
    const QHash<QByteArray, int> &masks = itemTypeClassMasks();
    int mask = 0;
    foreach (const QByteArray &type, runeword->allowedTypes)
    {
        int typeMask = masks.value(type);
        if (!typeMask) // no base item has this type, nothing can be made
            continue;
        bool isOneClass = !(typeMask & OtherClassBit) && !(typeMask & (typeMask - 1)); // a single class bit
        mask |= isOneClass ? typeMask : static_cast<int>(OtherClassBit);
    }
    return mask ? mask : static_cast<int>(OtherClassBit);
}

int ItemEditor::runewordRequiredLevel(const RunewordTxt *runeword)
{
    int level = 0;
    foreach (const QByteArray &code, runeword->runes)
        if (const ItemBase *rune = ItemDataBase::Items()->value(code))
            level = qMax(level, static_cast<int>(rune->rlvl));
    // like the item view: the highest level of the base and the runes, plus the level modifier property
    ItemBase noBase; // the damage properties need a base item, the level modifier doesn't
    foreach (const ItemStat &stat, statsFromProperties(runeword->properties, &noBase))
        if (stat.id == Enums::ItemProperties::RequiredLevel && !stat.values.isEmpty())
            level += stat.values.first();
    return qMax(0, level);
}

bool ItemEditor::runewordFitsItemType(const RunewordTxt *runeword, const QByteArray &itemType)
{
    if (itemType.isEmpty())
        return true;
    // an item of this type: one of its types is allowed and none is excluded
    QSet<QByteArray> types;
    addTypeWithParents(itemType, &types);
    if (containsAny(types, runeword->allowedTypes) && !containsAny(types, runeword->excludedTypes))
        return true;
    // an item of a type below this one: an allowed type inherits from this type, and not from an excluded one
    foreach (const QByteArray &allowedType, runeword->allowedTypes)
    {
        QSet<QByteArray> allowedParents;
        addTypeWithParents(allowedType, &allowedParents);
        if (allowedParents.contains(itemType) && !containsAny(allowedParents, runeword->excludedTypes))
            return true;
    }
    return false;
}

bool ItemEditor::makeRuneword(ItemInfo *item, const RunewordTxt *runeword, QString *error, QStringList *warnings)
{
    if (!canMakeRuneword(item, runeword, error))
        return false;

    ItemStatList runewordStats = statsFromProperties(runeword->properties, ItemDataBase::Items()->value(item->itemType), warnings);
    foreach (const ItemStat &stat, runewordStats)
        if (!isStatValid(stat, error))
            return false;

    // fields are changed from the highest offset to the lowest, so the lower offsets stay valid
    int runes = runeword->runes.size();
    QString data = item->bitString.right(item->rwPropsEndOffset);
    data.prepend(statListBits(runewordStats)); // the runeword list is the last part of the item
    if (item->isSocketed)
        writeBits(data, item->socketsNumberOffset, kSocketsLength, runes);
    else
        insertBits(data, item->socketsNumberOffset, fieldBits(runes, kSocketsLength));
    insertBits(data, item->inscribedNameOffset, fieldBits(runeword->stringId, kRunewordIdLength)); // right after the quality data
    writeBits(data, kSocketedFlagOffset, 1, 1);
    writeBits(data, kRunewordFlagOffset, 1, 1);
    writeBits(data, kInsertedItemsOffset, kInsertedItemsLength, runes);

    quint64 version = readBits(data, kVersionOffset, kVersionLength);
    QStringList childrenBits;
    for (int i = 0; i < runes; ++i)
        childrenBits << socketedItemBits(runeword->runes.at(i), i, version);
    return replaceItemBits(item, data, &childrenBits, error);
}

ItemInfo *ItemEditor::cloneItem(ItemInfo *item, QString *error)
{
    QStringList childrenBits;
    foreach (ItemInfo *child, item->socketablesInfo)
        childrenBits << child->bitString;
    ItemInfo *copy = parseItemBits(item->bitString, childrenBits);
    if (!copy)
    {
        fail(error, tr("The item could not be copied."));
        return 0;
    }
    copy->location = item->location;
    copy->storage = item->storage;
    copy->row = item->row;
    copy->column = item->column;
    copy->whereEquipped = item->whereEquipped;
    copy->plugyPage = item->plugyPage;
    return copy;
}

ItemInfo *ItemEditor::duplicateItem(ItemInfo *item, QString *error)
{
    if (!item || item->status != ItemInfo::Ok)
    {
        fail(error, tr("The item was not read correctly, so it can't be copied."));
        return 0;
    }

    // the game gives every new item a random seed, so the copy gets one too
    QString bits = item->bitString;
    if (item->isExtended && !item->isEar)
        writeBits(bits, kSeedOffset, kSeedLength, randomGuid());
    QStringList childrenBits;
    foreach (ItemInfo *child, item->socketablesInfo)
    {
        QString childBits = child->bitString;
        if (child->isExtended && !child->isEar)
            writeBits(childBits, kSeedOffset, kSeedLength, randomGuid());
        childrenBits << childBits;
    }

    ItemInfo *copy = parseItemBits(bits, childrenBits);
    if (!copy)
    {
        fail(error, tr("The item could not be copied."));
        return 0;
    }
    copy->hasChanged = true;
    copy->row = copy->column = -1;
    return copy;
}

ItemInfo *ItemEditor::createSetItem(int setItemId, int ilvl, QString *error, QStringList *warnings)
{
    const SetItemTxt *setItem = ItemDataBase::SetItemsTxt()->value(setItemId);
    const ItemBase *base = setItem ? ItemDataBase::Items()->value(setItem->itemCode) : 0;
    if (!base || !base->hasEditorData || !ItemDataBase::Sets()->contains(setItemId))
    {
        fail(error, tr("Set item %1 is unknown.").arg(setItemId));
        return 0;
    }

    NewItem spec;
    spec.code = setItem->itemCode;
    spec.ilvl = ilvl;
    spec.quality = Enums::ItemQuality::Set;
    spec.setItemId = setItemId;
    QList<TxtPropertyRoll> mainProperties = setItem->properties, listProperties[kSetListsNumber];
    for (int i = 0; i < setItem->partialBonuses.size(); ++i)
    {
        const TxtPropertyRoll &bonus = setItem->partialBonuses.at(i);
        if (bonus.property < 0)
            continue;
        if (setItem->addFunc)
            listProperties[qMin(i / 2, kSetListsNumber - 1)] << bonus;
        else
            mainProperties << bonus;
    }
    spec.mainStats = statsFromProperties(mainProperties, base, warnings);
    for (int i = 0; i < kSetListsNumber; ++i)
        spec.setStats[i] = statsFromProperties(listProperties[i], base, warnings);
    return buildItem(spec, base, error);
}

ItemInfo *ItemEditor::createBaseItem(const QByteArray &itemCode, int ilvl, QString *error, QStringList *warnings)
{
    const ItemBase *base = ItemDataBase::Items()->value(itemCode);
    if (!base || !base->hasEditorData)
    {
        fail(error, tr("Base item '%1' is unknown.").arg(QString::fromLatin1(itemCode)));
        return 0;
    }

    NewItem spec;
    spec.code = itemCode;
    spec.ilvl = ilvl;
    if (const AutoMagicTxt *autoMagic = autoMagicForBase(base, ilvl))
    {
        spec.autoPrefix = autoMagic->index + 1;
        spec.mainStats = statsFromProperties(autoMagic->properties, base, warnings);
    }
    return buildItem(spec, base, error);
}

const AutoMagicTxt *ItemEditor::autoMagicForBase(const ItemBase *base, int ilvl)
{
    if (!base->autoPrefixGroup)
        return 0;
    const AutoMagicTxt *chosen = 0;
    foreach (const AutoMagicTxt *row, *ItemDataBase::AutoMagic())
        if (row->group == base->autoPrefixGroup && row->isSpawnable && row->frequency > 0 && row->level <= ilvl && (!row->maxLevel || ilvl <= row->maxLevel)
            && ItemParser::itemTypesInheritFromTypes(base->types, row->allowedTypes)
            && (row->excludedTypes.isEmpty() || !ItemParser::itemTypesInheritFromTypes(base->types, row->excludedTypes)))
            chosen = row; // the last match has the highest level
    return chosen;
}

namespace
{
int worstRoll(int min, int max) { return ItemEditor::bestRoll(min, max) == max ? min : max; }

// turns properties.txt properties into stat values like the game, using the best or the worst end of every range
StatValues rollProperties(const QList<TxtPropertyRoll> &properties, const ItemBase *base, bool useBestRoll, QStringList *warnings)
{
    using namespace Enums;
    StatValues values;
    const QList<TxtPropertyFunctions> *txtProperties = ItemDataBase::TxtProperties();
    foreach (const TxtPropertyRoll &roll, properties)
    {
        if (roll.property < 0)
            continue;
        if (roll.property >= txtProperties->size())
        {
            if (warnings)
                *warnings << ItemEditor::tr("properties.txt row %1 is unknown and was skipped.").arg(roll.property);
            continue;
        }

        // the value returned by the first function is passed to the next ones (e.g. all resistances)
        const TxtPropertyFunctions &functions = txtProperties->at(roll.property);
        int rolled = useBestRoll ? ItemEditor::bestRoll(roll.min, roll.max) : worstRoll(roll.min, roll.max), firstValue = 0;
        for (int i = 0; i < functions.size(); ++i)
        {
            const TxtPropertyFunction &function = functions.at(i);
            bool replace = function.set;
            int value = 0;
            switch (function.func)
            {
            case 1: case 2:
                value = rolled;
                addStat(&values, function.stat, 0, value, replace);
                break;
            case 3: case 4: case 8:
                value = firstValue ? firstValue : rolled;
                addStat(&values, function.stat, 0, value, replace);
                break;
            case 5: case 6: // min or max damage
                value = firstValue ? firstValue : rolled;
                addDamage(&values, base, value, function.func == 5);
                break;
            case 7: // enhanced damage
                value = firstValue ? firstValue : rolled;
                addStat(&values, kItemMinDamagePercent, 0, value, false);
                addStat(&values, ItemProperties::EnhancedDamage, 0, value, false);
                break;
            case 11: // chance to cast: param is skill << 6 + level, value is the chance
            {
                int chance = roll.min > 0 ? roll.min : 5, level = roll.max;
                if (level <= 0)
                {
                    if (warnings)
                        *warnings << ItemEditor::tr("The skill level of properties.txt row %1 depends on the item level, level 1 is used.").arg(roll.property);
                    level = 1;
                }
                value = chance;
                addStat(&values, function.stat, (static_cast<quint32>(roll.param) << 6) + (level & 63), value, replace);
                break;
            }
            case 12: // random parameter (e.g. a monster), value from the param column
                value = roll.param;
                addStat(&values, function.stat, static_cast<quint32>(qMax(roll.min, roll.max)), value, replace);
                break;
            case 15:
                value = roll.min;
                if (function.stat == ItemProperties::MinimumDamage)
                    addDamage(&values, base, value, true);
                else
                    addStat(&values, function.stat, 0, value, replace);
                break;
            case 16:
                value = roll.max;
                if (function.stat == ItemProperties::MaximumDamage)
                    addDamage(&values, base, value, false);
                else
                    addStat(&values, function.stat, 0, value, replace);
                break;
            case 17:
                value = roll.param ? roll.param : rolled;
                if (function.stat == ItemProperties::MaximumDamage)
                    addDamage(&values, base, value, false);
                else
                    addStat(&values, function.stat, 0, value, replace);
                break;
            case 19: // charged skill: param is skill << 6 + level, value is max charges << 8 + charges
            {
                int level = roll.max > 0 ? roll.max : 1, charges = roll.min;
                if (!charges)
                    charges = 5;
                else
                {
                    if (charges < 0)
                        charges = level * -charges / 8 - charges;
                    charges = qBound(1, charges, 255);
                }
                value = charges;
                addStat(&values, function.stat, (static_cast<quint32>(roll.param) << 6) + (level & 63), (charges << 8) + charges, replace);
                break;
            }
            case 21: // param from properties.txt (e.g. the class of class skills)
                value = rolled;
                addStat(&values, function.stat, static_cast<quint32>(function.val), value, replace);
                break;
            case 22: // skill
                value = rolled;
                addStat(&values, function.stat, static_cast<quint16>(roll.param), value, replace);
                break;
            case 24: case 27: // 27 is Sigma's own function, handled like 24
                value = firstValue ? firstValue : rolled;
                addStat(&values, function.stat, static_cast<quint32>(roll.param), value, replace);
                break;
            default:
                if (warnings)
                    *warnings << ItemEditor::tr("Function %1 of properties.txt row %2 is not supported and was skipped.").arg(function.func).arg(roll.property);
                break;
            }
            if (i == 0)
                firstValue = value;
        }
    }
    return values;
}
} // namespace

ItemStatList ItemEditor::statsFromProperties(const QList<TxtPropertyRoll> &properties, const ItemBase *base, QStringList *warnings)
{
    StatValues values = rollProperties(properties, base, true, warnings);

    // like the game: sorted by stat and param, zero values skipped, pairs written after the first id
    ItemStatList stats;
    QSet<int> writtenGroupMembers;
    for (StatValues::const_iterator it = values.constBegin(); it != values.constEnd(); ++it)
    {
        int statId = it.key().first;
        quint32 param = it.key().second;
        if (!it.value() || (param == 0 && writtenGroupMembers.contains(statId)))
            continue;
        if (!isSavableStat(statId))
        {
            if (warnings)
                *warnings << tr("%1 is not saved in items and was skipped.").arg(statName(statId));
            continue;
        }
        if (param > maxStatParam(statId))
        {
            if (warnings)
                *warnings << tr("The parameter %1 of %2 doesn't fit and the property was skipped.").arg(param).arg(statName(statId));
            continue;
        }

        QList<int> group = statGroup(statId);
        ItemStat stat(statId, param, QList<int>());
        for (int i = 0; i < group.size(); ++i)
        {
            qint64 value = i == 0 ? it.value() : values.value(StatKey(group.at(i), 0)), clamped = qBound(minStatValue(group.at(i)), value, maxStatValue(group.at(i)));
            if (clamped != value && warnings)
                *warnings << tr("%1 %2 doesn't fit in the item and was set to %3.").arg(statName(group.at(i))).arg(value).arg(clamped);
            stat.values << static_cast<int>(clamped);
            if (i > 0)
                writtenGroupMembers << group.at(i);
        }
        stats << stat;
    }
    return stats;
}

StatRanges ItemEditor::rangesFromProperties(const QList<TxtPropertyRoll> &properties, const ItemBase *base)
{
    StatValues best = rollProperties(properties, base, true, 0), worst = rollProperties(properties, base, false, 0);
    StatRanges ranges;
    for (StatValues::const_iterator it = best.constBegin(); it != best.constEnd(); ++it)
        ranges[it.key()] = StatRange(worst.value(it.key()), it.value());
    for (StatValues::const_iterator it = worst.constBegin(); it != worst.constEnd(); ++it)
        if (!ranges.contains(it.key()))
            ranges[it.key()] = StatRange(it.value(), 0); // the best roll is 0, so the game doesn't add the stat
    return ranges;
}

namespace
{
// adds the properties of a saved affix id (row + 1, 0 if absent); false if the row is unknown
bool addAffixProperties(QList<TxtPropertyRoll> *properties, const QList<AutoMagicTxt *> *table, int savedId)
{
    if (!savedId)
        return true;
    const AutoMagicTxt *row = table->value(savedId - 1);
    if (!row)
        return false;
    *properties += row->properties;
    return true;
}
} // namespace

bool ItemEditor::statRanges(ItemInfo *item, StatRanges *mainRanges, StatRanges *runewordRanges)
{
    using namespace Enums;
    mainRanges->clear();
    runewordRanges->clear();
    const ItemBase *base = item && item->isExtended && !item->isEar ? ItemDataBase::Items()->value(item->itemType) : 0;
    if (!base || ItemDataBase::TxtProperties()->isEmpty())
        return false;

    QList<TxtPropertyRoll> properties;
    bool isKnown = addAffixProperties(&properties, ItemDataBase::AutoMagic(), item->autoPrefix);
    switch (item->quality)
    {
    case ItemQuality::LowQuality: case ItemQuality::Normal:
        break;
    case ItemQuality::HighQuality:
        if (const QualityItemTxt *row = ItemDataBase::QualityItemsTxt()->value(item->nonMagicType))
            properties += row->properties;
        else
            isKnown = false;
        break;
    case ItemQuality::Magic: case ItemQuality::Rare:
        for (int i = 0; i < 3; ++i)
        {
            if (!addAffixProperties(&properties, ItemDataBase::MagicPrefixes(), item->magicPrefixes[i]))
                isKnown = false;
            if (!addAffixProperties(&properties, ItemDataBase::MagicSuffixes(), item->magicSuffixes[i]))
                isKnown = false;
        }
        break;
    case ItemQuality::Set:
        if (const SetItemTxt *setItem = ItemDataBase::SetItemsTxt()->value(item->setOrUniqueId))
        {
            properties += setItem->properties;
            if (!setItem->addFunc) // partial set bonuses are item properties then (no 2.14.6 set item has any)
                properties += setItem->partialBonuses;
        }
        else
            isKnown = false;
        break;
    case ItemQuality::Unique:
        if (const UniqueItemTxt *uniqueItem = ItemDataBase::UniqueItemsTxt()->value(item->setOrUniqueId))
            properties += uniqueItem->properties;
        else
            isKnown = false;
        break;
    default: // crafted and honorific items get bonuses that aren't saved in the item
        isKnown = false;
        break;
    }
    if (isKnown)
    {
        *mainRanges = rangesFromProperties(properties, base);
        // a magic or rare item without affixes is made by this editor (custom item): it gets what magic affixes can roll on its base
        bool hasAffixes = false;
        for (int i = 0; i < 3; ++i)
            hasAffixes = hasAffixes || item->magicPrefixes[i] || item->magicSuffixes[i];
        if ((item->quality == ItemQuality::Magic || item->quality == ItemQuality::Rare) && !hasAffixes)
        {
            StatRanges possible = possibleStatRanges(base, item->ilvl);
            for (StatRanges::const_iterator it = possible.constBegin(); it != possible.constEnd(); ++it)
            {
                StatRanges::iterator existing = mainRanges->find(it.key());
                if (existing == mainRanges->end())
                    mainRanges->insert(it.key(), it.value());
                else // the auto prefix adds to it
                {
                    existing->worst += it.value().worst;
                    existing->best += it.value().best;
                }
            }
        }
    }

    if (item->isRW)
    {
        if (const RunewordTxt *runeword = runewordOfItem(item))
            *runewordRanges = rangesFromProperties(runeword->properties, base);
        else
            isKnown = false;
    }
    return isKnown;
}

bool ItemEditor::canCreateCustomItem(const ItemBase *base, QString *reason)
{
    if (!base || !base->hasEditorData)
        return fail(reason, tr("The base item is unknown."));
    if (isQuestBase(base))
        return fail(reason, tr("This is a quest or special item: the game and this program expect its own properties, so it can't be made here. "
                               "To get another one, right-click an existing one and use \"Copy item\"."));
    if (base->isCompactSave)
        return fail(reason, tr("This item is saved without properties (like gems, runes and potions), so it can't get any."));
    if (ItemParser::itemTypesInheritFromType(base->types, "book"))
        return fail(reason, tr("Tomes cannot be created."));
    return true;
}

namespace
{
// widens a range to include another one; the end with the larger absolute value is the best
void mergeRange(StatRanges *ranges, const QPair<int, quint32> &key, const StatRange &range)
{
    StatRanges::iterator it = ranges->find(key);
    if (it == ranges->end())
    {
        ranges->insert(key, range);
        return;
    }
    qint64 low = qMin(qMin(it->worst, it->best), qMin(range.worst, range.best)), high = qMax(qMax(it->worst, it->best), qMax(range.worst, range.best));
    bool isHighBest = qAbs(high) >= qAbs(low);
    *it = StatRange(isHighBest ? low : high, isHighBest ? high : low);
}
} // namespace

StatRanges ItemEditor::possibleStatRanges(const ItemBase *base, int ilvl)
{
    StatRanges ranges;
    if (!base || !base->hasEditorData)
        return ranges;

    const QList<AutoMagicTxt *> *tables[] = { ItemDataBase::MagicPrefixes(), ItemDataBase::MagicSuffixes() };
    for (int table = 0; table < 2; ++table)
    {
        foreach (const AutoMagicTxt *row, *tables[table])
        {
            // the rows the game can roll on this base at this item level
            if (!row->isSpawnable || row->frequency <= 0 || row->level > ilvl || (row->maxLevel && ilvl > row->maxLevel)
                || !ItemParser::itemTypesInheritFromTypes(base->types, row->allowedTypes)
                || (!row->excludedTypes.isEmpty() && ItemParser::itemTypesInheritFromTypes(base->types, row->excludedTypes)))
                continue;

            StatRanges rowRanges = rangesFromProperties(row->properties, base);
            for (StatRanges::const_iterator it = rowRanges.constBegin(); it != rowRanges.constEnd(); ++it)
            {
                int statId = it.key().first;
                ItemPropertyTxt *txt = ItemDataBase::Properties()->value(statId);
                bool isShownStat = txt && (txt->descFunc || statGroupFirst(statId) != statId); // the other stats of a group are shown with the first one
                if (statId != kIsPrefixStat && statId != kIsSuffixStat && isSavableStat(statId) && isShownStat)
                    mergeRange(&ranges, it.key(), it.value());
            }
        }
    }
    return ranges;
}

int ItemEditor::statGroupFirst(int statId)
{
    using namespace Enums;
    switch (statId)
    {
    case kItemMinDamagePercent:
        return ItemProperties::EnhancedDamage;
    case ItemProperties::MaximumDamageFire: case ItemProperties::MaximumDamageLightning: case ItemProperties::MaximumDamageMagic: case ItemProperties::MaximumDamageCold:
    case ItemProperties::MaximumDamagePoison:
        return statId - 1;
    case ItemProperties::DurationCold: case ItemProperties::DurationPoison:
        return statId - 2;
    default:
        return statId;
    }
}

ItemStatList ItemEditor::mergedStats(const ItemStatList &first, const ItemStatList &second)
{
    QMap<QPair<int, quint32>, ItemStat> merged;
    foreach (const ItemStat &stat, first + second)
    {
        QPair<int, quint32> key(stat.id, stat.param);
        QMap<QPair<int, quint32>, ItemStat>::iterator it = merged.find(key);
        if (it == merged.end())
            merged.insert(key, stat);
        else
            for (int i = 0; i < it->values.size() && i < stat.values.size(); ++i)
                it->values[i] += stat.values.at(i);
    }
    return merged.values(); // sorted by stat and param like the game writes them
}

bool ItemEditor::isDamageStat(int statId, bool *isMinimum)
{
    using namespace Enums;
    bool isMinimumDamage = statId == ItemProperties::MinimumDamage || statId == ItemProperties::MinimumDamageSecondary || statId == kThrowMinDamage;
    if (isMinimum)
        *isMinimum = isMinimumDamage;
    return isMinimumDamage || statId == ItemProperties::MaximumDamage || statId == ItemProperties::MaximumDamageSecondary || statId == kThrowMaxDamage;
}

ItemStatList ItemEditor::damageStats(const ItemBase *base, int value, bool isMinimum)
{
    StatValues values;
    if (base)
        addDamage(&values, base, value, isMinimum);
    ItemStatList stats;
    for (StatValues::const_iterator it = values.constBegin(); it != values.constEnd(); ++it)
        stats << ItemStat(it.key().first, it.key().second, QList<int>() << static_cast<int>(it.value()));
    return stats;
}

ItemInfo *ItemEditor::createCustomItem(const QByteArray &itemCode, int ilvl, const ItemStatList &stats, QString *error, QStringList *warnings)
{
    const ItemBase *base = ItemDataBase::Items()->value(itemCode);
    QString reason;
    if (!canCreateCustomItem(base, &reason))
    {
        fail(error, reason);
        return 0;
    }

    NewItem spec;
    spec.code = itemCode;
    spec.ilvl = ilvl;
    spec.quality = Enums::ItemQuality::Magic;
    ItemStatList autoPrefixStats;
    if (const AutoMagicTxt *autoMagic = autoMagicForBase(base, ilvl)) // the game gives magic items their base's auto prefix too
    {
        spec.autoPrefix = autoMagic->index + 1;
        autoPrefixStats = statsFromProperties(autoMagic->properties, base, warnings);
    }
    spec.mainStats = mergedStats(autoPrefixStats, stats);
    return buildItem(spec, base, error);
}

bool ItemEditor::statRange(const StatRanges &ranges, const ItemStat &stat, int groupIndex, StatRange *range)
{
    QList<int> group = statGroup(stat.id);
    if (groupIndex < 0 || groupIndex >= group.size())
        return false;
    // the other stats of a group are rolled without a param
    StatRanges::const_iterator it = ranges.constFind(groupIndex == 0 ? qMakePair(stat.id, stat.param) : qMakePair(group.at(groupIndex), 0u));
    if (it == ranges.constEnd())
        return false;
    *range = it.value();
    return true;
}

const RunewordTxt *ItemEditor::runewordOfItem(ItemInfo *item)
{
    const ItemBase *base = item && item->isRW ? ItemDataBase::Items()->value(item->itemType) : 0;
    if (!base)
        return 0;
    QList<QByteArray> runes;
    foreach (ItemInfo *socketable, item->socketablesInfo)
        runes << socketable->itemType;
    // like ItemParser's runeword name: the inserted runes and the item type decide
    foreach (const RunewordTxt *runeword, *ItemDataBase::RunewordsTxt())
        if (runeword->isComplete && runeword->runes == runes && ItemParser::itemTypesInheritFromTypes(base->types, runeword->allowedTypes)
            && (runeword->excludedTypes.isEmpty() || !ItemParser::itemTypesInheritFromTypes(base->types, runeword->excludedTypes)))
            return runeword;
    return 0;
}

QString ItemEditor::rangeText(const StatRange &range)
{
    qint64 low = qMin(range.worst, range.best), high = qMax(range.worst, range.best);
    if (low == high)
        return QString::number(low);
    return low < 0 ? tr("%1 to %2", "range of values, e.g. -50 to -40").arg(low).arg(high) : QString("%1-%2").arg(low).arg(high);
}


// whole items as fields

ItemFields::ItemFields() : flags(0), version(kItemVersion), locationBits(0), insertedItems(0), seed(0), ilvl(1), quality(Enums::ItemQuality::Normal),
    variableGraphics(-1), hasAutoPrefix(false), autoPrefix(0), qualityType(0), magicPrefix(0), magicSuffix(0), setOrUniqueId(0), runewordId(0),
    realmBit(0), tomeBits(-1), defense(0), maxDurability(0), durability(0), quantity(0), sockets(0), setListsMask(0)
{
    rareNames[0] = rareNames[1] = 0;
    for (int i = 0; i < 6; ++i)
        rareAffixes[i] = 0;
}

namespace
{
const int kLocationBitsLength = 18, kLowOrSuperiorTypeLength = 3, kRareNameLength = 8, kRareAffixesNumber = 6, kTomeBitsLength = 5;
const int kNameCharacterLength = 7, kMaxNameCharacters = 16, kVariableGraphicsLength = 3;

// reads an item's bits from its start ('JM' excluded); a read past the end marks the reader as failed
class FieldReader
{
public:
    explicit FieldReader(const QString &bits) : _bits(bits), _pos(0), _isOk(true) {}

    quint64 read(int width)
    {
        if (!_isOk || _pos + width > _bits.length())
        {
            _isOk = false;
            return 0;
        }
        quint64 value = readBits(_bits, _pos, width);
        _pos += width;
        return value;
    }
    bool readStats(ItemStatList *stats)
    {
        int end = -1;
        if (!_isOk || !readStatList(_bits, _pos, stats, &end))
            return _isOk = false;
        _pos = end;
        return true;
    }
    int pos() const { return _pos; }
    bool isOk() const { return _isOk; }

private:
    const QString &_bits;
    int _pos;
    bool _isOk;
};

bool isArmorBase(const ItemBase *base) { return ItemParser::itemTypesInheritFromType(base->types, "armo"); }
bool isWeaponBase(const ItemBase *base) { return ItemParser::itemTypesInheritFromType(base->types, "weap"); }

// the stat values fit in their saved widths (they may still be values the item descriptions can't show, see ItemEditor::isStatValid())
bool statsFit(const ItemStatList &stats, QString *error)
{
    foreach (const ItemStat &stat, stats)
    {
        QList<int> group = ItemEditor::statGroup(stat.id);
        if (!ItemEditor::isSavableStat(stat.id) || stat.values.size() != group.size() || stat.param > ItemEditor::maxStatParam(stat.id))
            return fail(error, ItemEditor::tr("Property %1 can't be saved.").arg(stat.id));
        for (int i = 0; i < group.size(); ++i)
            if (stat.values.at(i) < ItemEditor::minStatValue(group.at(i)) || stat.values.at(i) > ItemEditor::maxStatValue(group.at(i)))
                return fail(error, ItemEditor::tr("The value of %1 must be between %2 and %3.").arg(ItemEditor::statName(group.at(i)))
                                       .arg(ItemEditor::minStatValue(group.at(i))).arg(ItemEditor::maxStatValue(group.at(i))));
    }
    return true;
}

bool appendField(BitBuilder *builder, qint64 value, int width, const QString &name, QString *error)
{
    if (!fitsBits(value, width))
        return fail(error, ItemEditor::tr("%1 (%2) doesn't fit in the item.").arg(name).arg(value));
    builder->append(static_cast<quint64>(value), width);
    return true;
}

bool appendPropertyField(BitBuilder *builder, int statId, int value, const QString &name, QString *error)
{
    ItemPropertyTxt *txt = ItemDataBase::Properties()->value(statId);
    return txt && appendField(builder, static_cast<qint64>(value) + txt->add, txt->bits, name, error);
}

// unpadded bits of the fields
QString fieldsDataBits(const ItemFields &fields, QString *error)
{
    using namespace Enums;
    const ItemBase *base = ItemDataBase::Items()->value(fields.code);
    if (!base)
    {
        fail(error, ItemEditor::tr("Base item '%1' is unknown.").arg(QString::fromLatin1(fields.code)));
        return QString();
    }
    if (!statsFit(fields.mainStats, error) || !statsFit(fields.runewordStats, error))
        return QString();
    for (int i = 0; i < kSetListsNumber; ++i)
        if (!statsFit(fields.setLists[i], error))
            return QString();

    BitBuilder b;
    b.append(fields.flags, 32);
    b.append(fields.version, kVersionLength);
    b.append(fields.locationBits, kLocationBitsLength);
    b.appendCode(fields.code);
    bool ok = appendField(&b, fields.insertedItems, kInsertedItemsLength, ItemEditor::tr("The number of socketed items"), error)
           && appendField(&b, fields.seed, 32, QLatin1String("seed"), error)
           && appendField(&b, fields.ilvl, 7, ItemEditor::tr("The item level"), error)
           && appendField(&b, fields.quality, 4, ItemEditor::tr("The quality"), error);
    if (!ok)
        return QString();
    b.append(fields.variableGraphics >= 0 ? 1 : 0, 1);
    if (fields.variableGraphics >= 0 && !appendField(&b, fields.variableGraphics, kVariableGraphicsLength, QLatin1String("graphics"), error))
        return QString();
    b.append(fields.hasAutoPrefix ? 1 : 0, 1);
    if (fields.hasAutoPrefix && !appendField(&b, fields.autoPrefix, kAutoPrefixLength, QLatin1String("auto prefix"), error))
        return QString();

    switch (fields.quality)
    {
    case ItemQuality::LowQuality: case ItemQuality::HighQuality:
        ok = appendField(&b, fields.qualityType, kLowOrSuperiorTypeLength, ItemEditor::tr("The quality type"), error);
        break;
    case ItemQuality::Normal:
        break;
    case ItemQuality::Magic:
        ok = appendField(&b, fields.magicPrefix, kMagicAffixLength, ItemEditor::tr("The prefix"), error)
          && appendField(&b, fields.magicSuffix, kMagicAffixLength, ItemEditor::tr("The suffix"), error);
        break;
    case ItemQuality::Set: case ItemQuality::Unique:
        ok = appendField(&b, fields.setOrUniqueId, kSetItemIdLength, ItemEditor::tr("The set or unique id"), error);
        break;
    case ItemQuality::Rare: case ItemQuality::Crafted: case ItemQuality::Honorific:
        ok = appendField(&b, fields.rareNames[0], kRareNameLength, ItemEditor::tr("The first name word"), error)
          && appendField(&b, fields.rareNames[1], kRareNameLength, ItemEditor::tr("The second name word"), error);
        for (int i = 0; ok && fields.quality != ItemQuality::Honorific && i < kRareAffixesNumber; ++i)
        {
            b.append(fields.rareAffixes[i] ? 1 : 0, 1);
            if (fields.rareAffixes[i])
                ok = appendField(&b, fields.rareAffixes[i], kMagicAffixLength, ItemEditor::tr("An affix"), error);
        }
        break;
    default:
        fail(error, ItemEditor::tr("Quality %1 is unknown.").arg(fields.quality));
        return QString();
    }
    if (!ok)
        return QString();

    if (fields.hasFlag(ItemFields::RunewordFlag) && !appendField(&b, fields.runewordId, kRunewordIdLength, QLatin1String("runeword id"), error))
        return QString();
    if (fields.hasFlag(ItemFields::PersonalizedFlag))
    {
        if (fields.personalizedName.isEmpty() || fields.personalizedName.length() > kMaxNameCharacters)
        {
            fail(error, ItemEditor::tr("The personalized name must have 1 to %1 characters.").arg(kMaxNameCharacters));
            return QString();
        }
        foreach (char c, fields.personalizedName)
        {
            if (!c || !appendField(&b, static_cast<quint8>(c), kNameCharacterLength, ItemEditor::tr("A character of the name"), error))
                return QString();
        }
        if (fields.personalizedName.length() < kMaxNameCharacters)
            b.append(0, kNameCharacterLength);
    }
    b.append(fields.realmBit ? 1 : 0, 1);
    if (fields.tomeBits >= 0 && !appendField(&b, fields.tomeBits, kTomeBitsLength, QLatin1String("tome"), error))
        return QString();

    bool isArmor = isArmorBase(base);
    if (isArmor && !appendPropertyField(&b, ItemProperties::Defence, fields.defense, ItemEditor::tr("The defense"), error))
        return QString();
    if (isArmor || isWeaponBase(base))
    {
        if (!appendPropertyField(&b, ItemProperties::DurabilityMax, fields.maxDurability, ItemEditor::tr("The durability"), error))
            return QString();
        if (fields.maxDurability && !appendPropertyField(&b, ItemProperties::Durability, fields.durability, ItemEditor::tr("The durability"), error))
            return QString();
    }
    if (base->isStackable && !appendField(&b, fields.quantity, kQuantityLength, ItemEditor::tr("The quantity"), error))
        return QString();
    if (fields.hasFlag(ItemFields::SocketedFlag) && !appendField(&b, fields.sockets, kSocketsLength, ItemEditor::tr("The number of sockets"), error))
        return QString();
    if (fields.quality == ItemQuality::Set)
        b.append(fields.setListsMask & 31, kSetListsNumber);

    b.appendBits(statListBits(fields.mainStats));
    if (fields.quality == ItemQuality::Set)
        for (int i = 0; i < kSetListsNumber; ++i)
            if (fields.setListsMask & (1 << i))
                b.appendBits(statListBits(fields.setLists[i]));
    if (fields.hasFlag(ItemFields::RunewordFlag))
        b.appendBits(statListBits(fields.runewordStats));
    return b.bits();
}
} // namespace

bool ItemEditor::readFields(ItemInfo *item, ItemFields *fields, QString *error)
{
    using namespace Enums;
    if (!item || item->isEar || !item->isExtended)
        return fail(error, tr("Only items with extended data can be edited (not ears, potions, gems, runes and other simple items)."));
    if (item->status != ItemInfo::Ok)
        return fail(error, tr("The item was not read correctly, so it can't be edited."));
    const ItemBase *base = ItemDataBase::Items()->value(item->itemType);
    if (!base || !ItemDataBase::hasItemEditorData())
        return fail(error, tr("The item editor data is missing."));

    const QString &bits = item->bitString;
    FieldReader r(bits);
    ItemFields f;
    f.flags = static_cast<quint32>(r.read(32));
    f.version = static_cast<quint32>(r.read(kVersionLength));
    f.locationBits = static_cast<quint32>(r.read(kLocationBitsLength));
    QByteArray code;
    for (int i = 0; i < 4; ++i)
        code += static_cast<char>(r.read(8));
    f.code = code.trimmed();
    f.insertedItems = static_cast<int>(r.read(kInsertedItemsLength));
    f.seed = static_cast<quint32>(r.read(32));
    f.ilvl = static_cast<int>(r.read(7));
    f.quality = static_cast<int>(r.read(4));
    if (r.read(1))
        f.variableGraphics = static_cast<int>(r.read(kVariableGraphicsLength));
    f.hasAutoPrefix = r.read(1);
    if (f.hasAutoPrefix)
        f.autoPrefix = static_cast<int>(r.read(kAutoPrefixLength));
    switch (f.quality)
    {
    case ItemQuality::LowQuality: case ItemQuality::HighQuality:
        f.qualityType = static_cast<int>(r.read(kLowOrSuperiorTypeLength));
        break;
    case ItemQuality::Normal:
        break;
    case ItemQuality::Magic:
        f.magicPrefix = static_cast<int>(r.read(kMagicAffixLength));
        f.magicSuffix = static_cast<int>(r.read(kMagicAffixLength));
        break;
    case ItemQuality::Set: case ItemQuality::Unique:
        f.setOrUniqueId = static_cast<int>(r.read(kSetItemIdLength));
        break;
    case ItemQuality::Rare: case ItemQuality::Crafted: case ItemQuality::Honorific:
        f.rareNames[0] = static_cast<int>(r.read(kRareNameLength));
        f.rareNames[1] = static_cast<int>(r.read(kRareNameLength));
        for (int i = 0; f.quality != ItemQuality::Honorific && i < kRareAffixesNumber; ++i)
            if (r.read(1))
                f.rareAffixes[i] = static_cast<int>(r.read(kMagicAffixLength));
        break;
    default:
        return fail(error, tr("The quality of the item is unknown, so it can't be edited."));
    }
    if (f.hasFlag(ItemFields::RunewordFlag))
        f.runewordId = static_cast<int>(r.read(kRunewordIdLength));
    if (f.hasFlag(ItemFields::PersonalizedFlag))
    {
        for (int i = 0; i < kMaxNameCharacters; ++i)
        {
            char c = static_cast<char>(r.read(kNameCharacterLength));
            if (!c)
                break;
            f.personalizedName += c;
        }
    }
    f.realmBit = static_cast<int>(r.read(1));
    if (ItemDataBase::isTomeWithScrolls(item))
        f.tomeBits = static_cast<int>(r.read(kTomeBitsLength));

    bool isArmor = isArmorBase(base);
    if (isArmor)
    {
        ItemPropertyTxt *txt = ItemDataBase::Properties()->value(ItemProperties::Defence);
        f.defense = static_cast<int>(static_cast<qint64>(r.read(txt->bits)) - txt->add);
    }
    if (isArmor || isWeaponBase(base))
    {
        ItemPropertyTxt *maxTxt = ItemDataBase::Properties()->value(ItemProperties::DurabilityMax), *txt = ItemDataBase::Properties()->value(ItemProperties::Durability);
        f.maxDurability = static_cast<int>(static_cast<qint64>(r.read(maxTxt->bits)) - maxTxt->add);
        if (f.maxDurability)
            f.durability = static_cast<int>(static_cast<qint64>(r.read(txt->bits)) - txt->add);
    }
    if (base->isStackable)
        f.quantity = static_cast<int>(r.read(kQuantityLength));
    if (f.hasFlag(ItemFields::SocketedFlag))
        f.sockets = static_cast<int>(r.read(kSocketsLength));
    if (f.quality == ItemQuality::Set)
        f.setListsMask = static_cast<int>(r.read(kSetListsNumber));

    r.readStats(&f.mainStats);
    for (int i = 0; i < kSetListsNumber; ++i)
        if (f.quality == ItemQuality::Set && (f.setListsMask & (1 << i)))
            r.readStats(&f.setLists[i]);
    if (f.hasFlag(ItemFields::RunewordFlag))
        r.readStats(&f.runewordStats);
    foreach (ItemInfo *child, item->socketablesInfo)
        f.childrenBits << child->bitString;

    int padding = bits.length() - r.pos();
    if (!r.isOk() || padding < 0 || padding >= 8 || bits.left(padding).contains(QLatin1Char('1')))
        return fail(error, tr("The item contains data that this program doesn't understand, so it can't be edited."));
    QString writtenBits = fieldsBits(f);
    if (writtenBits != bits) // never change what isn't understood
        return fail(error, tr("The item contains data that this program doesn't understand, so it can't be edited."));
    *fields = f;
    return true;
}

QString ItemEditor::fieldsBits(const ItemFields &fields, QString *error)
{
    QString bits = fieldsDataBits(fields, error);
    if (!bits.isEmpty())
        padToBytes(bits);
    return bits;
}

ItemInfo *ItemEditor::itemFromFields(const ItemFields &fields, QString *error)
{
    QString bits = fieldsDataBits(fields, error);
    if (bits.isEmpty())
        return 0;
    int dataLength = bits.length();
    padToBytes(bits);
    ItemInfo *item = parseItemBits(bits, fields.childrenBits);
    if (!item || item->rwPropsEndOffset != dataLength)
    {
        delete item;
        fail(error, tr("The new item could not be read back."));
        return 0;
    }
    item->hasChanged = true;
    item->row = item->column = -1;
    return item;
}

bool ItemEditor::applyFields(ItemInfo *item, const ItemFields &fields, QString *error)
{
    QString bits = fieldsDataBits(fields, error);
    if (bits.isEmpty())
        return false;
    QStringList currentChildren;
    foreach (ItemInfo *child, item->socketablesInfo)
        currentChildren << child->bitString;
    return replaceItemBits(item, bits, fields.childrenBits == currentChildren ? 0 : &fields.childrenBits, error);
}

ItemFields ItemEditor::newItemFields(const QByteArray &code, int ilvl)
{
    using namespace Enums;
    ItemFields f;
    f.setFlag(ItemFields::IdentifiedFlag, true);
    f.setFlag(ItemFields::JustSavedFlag, true);
    f.locationBits = static_cast<quint32>(ItemLocation::Stored) | (static_cast<quint32>(ItemStorage::Inventory) << 15); // placed later by storeItemIn()
    f.code = code;
    f.seed = randomGuid();
    f.ilvl = qBound(1, ilvl, static_cast<int>(MaxItemLevel));
    const ItemBase *base = ItemDataBase::Items()->value(code);
    if (!base)
        return f;
    if (base->varInvGfx)
        f.variableGraphics = 0;
    if (const AutoMagicTxt *autoMagic = autoMagicForBase(base, f.ilvl)) // the game gives the base's auto prefix to most qualities
    {
        f.hasAutoPrefix = true;
        f.autoPrefix = autoMagic->index + 1;
        f.mainStats = statsFromProperties(autoMagic->properties, base);
    }
    resetBaseValues(&f, base);
    return f;
}

bool ItemEditor::canBeEthereal(const ItemBase *base, int quality, QString *reason)
{
    using namespace Enums;
    if (!base || !(isWeaponBase(base) || isArmorBase(base)) || base->hasNoDurability || !base->durability)
        return fail(reason, tr("Only weapons and armor with durability can be ethereal."));
    if (quality == ItemQuality::LowQuality || quality == ItemQuality::Set)
        return fail(reason, tr("Low quality and set items can't be ethereal."));
    if (isQuestBase(base))
        return fail(reason, tr("Quest items can't be ethereal."));
    return true;
}

bool ItemEditor::isAlwaysMagic(const ItemBase *base)
{
    // the game's itemtypes.txt column "Magic"
    static const char *const types[] = { "ring", "amul", "char", "jewl" };
    for (int i = 0; base && i < 4; ++i)
        if (ItemParser::itemTypesInheritFromType(base->types, types[i]))
            return true;
    return false;
}

void ItemEditor::resetBaseValues(ItemFields *fields, const ItemBase *base)
{
    using namespace Enums;
    if (!base)
        return;
    bool isArmor = isArmorBase(base), isEthereal = fields->hasFlag(ItemFields::EtherealFlag);
    if (isArmor)
    {
        fields->defense = base->maxDefense;
        if (hasStat(fields->mainStats, ItemProperties::EnhancedDefence) || hasStat(fields->mainStats, ItemProperties::Defence))
            ++fields->defense; // the game raises the base defense of such items above the maximum
        if (isEthereal)
            fields->defense = fields->defense * 3 / 2;
    }
    if (isArmor || isWeaponBase(base))
    {
        fields->maxDurability = base->hasNoDurability ? 0 : base->durability;
        if (isEthereal && fields->maxDurability)
            fields->maxDurability = fields->maxDurability / 2 + 1;
        fields->durability = fields->maxDurability;
    }
    if (base->isStackable)
        fields->quantity = qMin(static_cast<int>(base->maxStack), (1 << kQuantityLength) - 1);
}

void ItemEditor::setEthereal(ItemFields *fields, const ItemBase *base, bool isEthereal)
{
    if (!base || fields->hasFlag(ItemFields::EtherealFlag) == isEthereal)
        return;
    fields->setFlag(ItemFields::EtherealFlag, isEthereal);
    if (isArmorBase(base))
        fields->defense = isEthereal ? fields->defense * 3 / 2 : (fields->defense * 2 + 2) / 3; // x3/2 rounded down, and back
    if ((isArmorBase(base) || isWeaponBase(base)) && fields->maxDurability)
    {
        fields->maxDurability = isEthereal ? fields->maxDurability / 2 + 1 : (base->hasNoDurability ? 0 : base->durability);
        fields->durability = fields->maxDurability;
    }
}

bool ItemEditor::isValidPersonalizedName(const QString &name, QString *reason)
{
    if (name.isEmpty() || name.length() > 15)
        return fail(reason, tr("The name must have 1 to 15 characters."));
    foreach (QChar c, name)
        if (c.unicode() < 32 || c.unicode() > 126)
            return fail(reason, tr("The name can only have English letters, digits and the usual signs."));
    return true;
}

QList<QByteArray> ItemEditor::tiersOfBase(const QByteArray &code)
{
    // "Name (1)" to "Name (4)" and "Name (Sacred)" of the same kind (weapon, armor, misc) are one family. Tiers 1-4 have the types "<type>,tier",
    // the Sacred tier its own type (e.g. Short Sword: swor,tier and qswd; Crown: crow,tier and qhlm, both helms).
    static QHash<QByteArray, QList<QByteArray> > tiersByCode;
    static bool isBuilt = false;
    if (!isBuilt)
    {
        isBuilt = true;
        static const char *const tierNames[] = { "(1)", "(2)", "(3)", "(4)", "(Sacred)" };
        QMap<QString, QMap<int, QByteArray> > families; // key: kind and name without the tier
        for (QHash<QByteArray, ItemBase *>::const_iterator it = ItemDataBase::Items()->constBegin(); it != ItemDataBase::Items()->constEnd(); ++it)
        {
            QString name = it.value()->name;
            ItemDataBase::removeColorCodesFromString(name);
            name = name.trimmed();
            for (int tier = 0; tier < 5; ++tier)
            {
                QString suffix = QLatin1Char(' ') + QLatin1String(tierNames[tier]);
                if (name.endsWith(suffix))
                {
                    families[QString::number(it.value()->genericType) + QLatin1Char('|') + name.left(name.length() - suffix.length())][tier] = it.key();
                    break;
                }
            }
        }
        for (QMap<QString, QMap<int, QByteArray> >::const_iterator family = families.constBegin(); family != families.constEnd(); ++family)
        {
            QList<QByteArray> members = family->values();
            if (members.size() > 1)
                foreach (const QByteArray &member, members)
                    tiersByCode[member] = members;
        }
    }
    return tiersByCode.value(code);
}

QList<const AutoMagicTxt *> ItemEditor::magicAffixesForBase(const ItemBase *base, int ilvl, bool isPrefix)
{
    QList<const AutoMagicTxt *> affixes;
    if (!base)
        return affixes;
    foreach (const AutoMagicTxt *row, *(isPrefix ? ItemDataBase::MagicPrefixes() : ItemDataBase::MagicSuffixes()))
        if (row->isSpawnable && row->frequency > 0 && row->level <= ilvl && (!row->maxLevel || ilvl <= row->maxLevel)
            && ItemParser::itemTypesInheritFromTypes(base->types, row->allowedTypes)
            && (row->excludedTypes.isEmpty() || !ItemParser::itemTypesInheritFromTypes(base->types, row->excludedTypes)))
            affixes << row;
    return affixes;
}

QList<const RareNameTxt *> ItemEditor::rareNamesForBase(const ItemBase *base, bool isPrefix)
{
    QList<const RareNameTxt *> names;
    if (!base)
        return names;
    foreach (const RareNameTxt *name, *ItemDataBase::RareNames())
        if (name->isPrefix == isPrefix && name->id < (1 << kRareNameLength) && ItemParser::itemTypesInheritFromTypes(base->types, name->allowedTypes)
            && (name->excludedTypes.isEmpty() || !ItemParser::itemTypesInheritFromTypes(base->types, name->excludedTypes))
            && !ItemDataBase::rareNameWord(name).isEmpty())
            names << name;
    return names;
}

QList<int> ItemEditor::uniquesForBase(const QByteArray &code)
{
    QList<int> ids;
    for (QHash<uint, UniqueItemTxt *>::const_iterator it = ItemDataBase::UniqueItemsTxt()->constBegin(); it != ItemDataBase::UniqueItemsTxt()->constEnd(); ++it)
        if (it.value()->itemCode == code && ItemDataBase::Uniques()->contains(it.key()) && !ItemDataBase::Uniques()->value(it.key())->name.isEmpty())
            ids << static_cast<int>(it.key());
    std::sort(ids.begin(), ids.end());
    return ids;
}

QList<int> ItemEditor::superiorTypesForBase(const ItemBase *base)
{
    // like the game (ITEMMODS_CanItemBeHighQuality): a specific kind the item is (or inherits from), else any weapon or armor,
    // where the item's own type must not be one of the specific kinds
    QList<int> rows;
    if (!base || base->types.isEmpty())
        return rows;
    const QList<QByteArray> &types = base->types;
    const QByteArray &ownType = types.first();
    struct Kind { int kind; const char *type; };
    static const Kind specificKinds[] = { { QualityItemTxt::Shield, "shie" }, { QualityItemTxt::Scepter, "scep" }, { QualityItemTxt::Wand, "wand" },
                                          { QualityItemTxt::Staff, "staf" }, { QualityItemTxt::Bow, "bow" }, { QualityItemTxt::Bow, "xbow" },
                                          { QualityItemTxt::Boots, "boot" }, { QualityItemTxt::Gloves, "glov" }, { QualityItemTxt::Belt, "belt" } };
    bool isSpecificWeapon = ownType == "staf" || ownType == "bow" || ownType == "xbow" || ownType == "scep" || ownType == "wand";
    bool isSpecificArmor = ownType == "shie" || ownType == "boot" || ownType == "glov" || ownType == "belt";
    const QList<QualityItemTxt *> &table = *ItemDataBase::QualityItemsTxt();
    for (int row = 0; row < table.size() && row < (1 << kLowOrSuperiorTypeLength); ++row)
    {
        const QualityItemTxt *txt = table.at(row);
        bool fits = false;
        for (int i = 0; i < 9 && !fits; ++i)
            fits = txt->kinds[specificKinds[i].kind] && ItemParser::itemTypesInheritFromType(types, specificKinds[i].type);
        if (!fits)
            fits = (txt->kinds[QualityItemTxt::Weapon] && isWeaponBase(base) && !isSpecificWeapon) || (txt->kinds[QualityItemTxt::Armor] && isArmorBase(base) && !isSpecificArmor);
        if (fits)
            rows << row;
    }
    return rows;
}

QStringList ItemEditor::lowQualityNames()
{
    QStringList names;
    const QStringList *all = ItemDataBase::NonMagicItemQualities();
    if (!all)
        return names;
    // MXLOT's list ends with the superior name; the saved type has 3 bits
    for (int i = 0; i + 1 < all->size() && i < (1 << kLowOrSuperiorTypeLength); ++i)
    {
        QString name = all->at(i);
        ItemDataBase::removeColorCodesFromString(name);
        names << name.trimmed();
    }
    return names;
}

QString ItemEditor::propertiesSummary(const QList<TxtPropertyRoll> &properties, const ItemBase *base)
{
    StatRanges ranges = rangesFromProperties(properties, base);
    QStringList parts;
    foreach (const ItemStat &stat, statsFromProperties(properties, base))
    {
        if (stat.id == kIsPrefixStat || stat.id == kIsSuffixStat) // Sigma's affix counters
            continue;
        QString text = statDescription(stat);
        StatRange range;
        if (statRange(ranges, stat, 0, &range) && !range.isFixed())
            text += QString(" [%1]").arg(rangeText(range));
        parts << text;
    }
    return parts.join(QLatin1String(", "));
}

int ItemEditor::statCategory(int statId)
{
    ItemPropertyTxt *txt = ItemDataBase::Properties()->value(statId);
    if (!txt || !txt->descFunc) // stats with a skill or class in the text have no description string, but are shown
        return HiddenCategory;
    QString name = QString::fromLatin1(txt->stat).toLower();
    struct Rule { const char *part; int category; };
    static const Rule rules[] = {
        { "skill", SkillsCategory }, { "aura", SkillsCategory }, { "charged", SkillsCategory },
        { "resist", ResistancesCategory }, { "absorb", ResistancesCategory },
        { "lifedrain", LifeManaCategory }, { "manadrain", LifeManaCategory }, { "maxhp", LifeManaCategory }, { "maxmana", LifeManaCategory },
        { "hp", LifeManaCategory }, { "mana", LifeManaCategory }, { "life", LifeManaCategory }, { "stamina", LifeManaCategory }, { "regen", LifeManaCategory },
        { "faster", SpeedCategory }, { "velocity", SpeedCategory }, { "attackrate", SpeedCategory },
        { "magicbonus", FindCategory }, { "goldbonus", FindCategory }, { "find", FindCategory },
        { "strength", AttributesCategory }, { "dexterity", AttributesCategory }, { "vitality", AttributesCategory }, { "energy", AttributesCategory },
        { "allstats", AttributesCategory },
        { "armor", DefenseCategory }, { "block", DefenseCategory }, { "defense", DefenseCategory }, { "armorclass", DefenseCategory }, { "thorns", DefenseCategory },
        { "attackertakes", DefenseCategory },
        { "dam", DamageCategory }, { "tohit", DamageCategory }, { "crush", DamageCategory }, { "deadly", DamageCategory }, { "wounds", DamageCategory },
        { "pierce", DamageCategory }, { "knock", DamageCategory }
    };
    for (size_t i = 0; i < sizeof(rules) / sizeof(rules[0]); ++i)
        if (name.contains(QLatin1String(rules[i].part)))
            return rules[i].category;
    return OtherCategory;
}

QString ItemEditor::statCategoryName(int category)
{
    switch (category)
    {
    case AttributesCategory:  return tr("Attributes");
    case LifeManaCategory:    return tr("Life and mana");
    case ResistancesCategory: return tr("Resistances");
    case DamageCategory:      return tr("Damage");
    case DefenseCategory:     return tr("Defense");
    case SkillsCategory:      return tr("Skills");
    case SpeedCategory:       return tr("Speed");
    case FindCategory:        return tr("Gold and magic find");
    case HiddenCategory:      return tr("Not displayed");
    default:                  return tr("Other");
    }
}
