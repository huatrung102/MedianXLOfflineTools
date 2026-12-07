#ifndef ITEMEDITOR_H
#define ITEMEDITOR_H

#include "structs.h"

#include <QCoreApplication>
#include <QStringList>


// One entry of a saved property list: stat id, its param and one value per stat of the group (see ItemEditor::statGroup()).
struct ItemStat
{
    int id;
    quint32 param;
    QList<int> values;

    ItemStat() : id(0), param(0) {}
    ItemStat(int statId, quint32 statParam, const QList<int> &statValues) : id(statId), param(statParam), values(statValues) {}

    bool operator==(const ItemStat &other) const { return id == other.id && param == other.param && values == other.values; }
    bool operator!=(const ItemStat &other) const { return !(*this == other); }
};
typedef QList<ItemStat> ItemStatList;


// Every saved field of an extended item, read with ItemEditor::readFields() and written with ItemEditor::fieldsBits().
// readFields() accepts an item only if writing its fields back gives its bits unchanged, so unknown layouts are never changed.
struct ItemFields
{
    enum Flag { IdentifiedFlag = 4, SocketedFlag = 11, CompactFlag = 21, EtherealFlag = 22, JustSavedFlag = 23, PersonalizedFlag = 24, RunewordFlag = 26 };

    quint32 flags;                 // bits 0-31
    quint32 version;               // 10 bits
    quint32 locationBits;          // 18 bits: location 3, body position 4, column 4, row 4, storage 3 (lowest bits first)
    QByteArray code;               // base item code
    int insertedItems;             // number of socketed items, 3 bits
    quint32 seed;
    int ilvl, quality;
    int variableGraphics;          // -1 if absent, else the 3-bit index
    bool hasAutoPrefix;
    int autoPrefix;                // automagic row + 1, 11 bits
    int qualityType;               // low quality and superior items: lowqualityitems / qualityitems row, 3 bits
    int magicPrefix, magicSuffix;  // magic items: magicprefix / magicsuffix row + 1, 11 bits each, 0 = none
    int setOrUniqueId;             // set and unique items, 15 bits
    int rareNames[2];              // rare, crafted and honorific items: RareNameTxt ids, 8 bits each
    int rareAffixes[6];            // rare and crafted items: prefix 1, suffix 1, prefix 2... (11 bits each, 0 = absent)
    int runewordId;                // runewords, 16 bits
    QByteArray personalizedName;   // personalized items, up to 16 characters of 7 bits
    int realmBit;
    int tomeBits;                  // tomes: 5 bits, -1 for other items
    int defense;                   // armor
    int maxDurability, durability; // armor and weapons; durability is saved only if maxDurability != 0
    int quantity;                  // stackable items, 9 bits
    int sockets;                   // socketed items, 4 bits
    int setListsMask;              // set items: which of the 5 set bonus lists follow the main list
    ItemStatList mainStats, setLists[5], runewordStats;
    QStringList childrenBits;      // socketed items, unchanged

    ItemFields();

    bool hasFlag(int flag) const { return (flags & (1u << flag)) != 0; }
    void setFlag(int flag, bool isSet) { if (isSet) flags |= 1u << flag; else flags &= ~(1u << flag); }
};


// Edits and creates items. Changed bits are always read back with ItemParser before they replace the item's bits.
class ItemEditor
{
    Q_DECLARE_TR_FUNCTIONS(ItemEditor)

public:
    enum
    {
        MaxSockets = 6,
        MaxItemLevel = 127
    };

    // properties
    static QList<int> statGroup(int statId); // stats that are saved together after the first id
    static bool isSavableStat(int statId);
    static qint64 minStatValue(int statId);
    static qint64 maxStatValue(int statId);
    static quint32 maxStatParam(int statId);
    static QString statName(int statId);
    static bool isStatValid(const ItemStat &stat, QString *error = 0);
    static QString statDescription(const ItemStat &stat);

    // editing
    static bool canEdit(ItemInfo *item, QString *reason = 0);
    static bool readStats(ItemInfo *item, ItemStatList *mainStats, ItemStatList *runewordStats, QString *error = 0);
    static int socketsCount(ItemInfo *item) { return item->isSocketed ? item->socketsNumber : 0; }
    static int maxSockets(ItemInfo *item); // limit of the base item and its type at the item's level
    static int maxSockets(const ItemBase *base, int ilvl);
    static bool applyEdits(ItemInfo *item, int sockets, const ItemStatList &mainStats, const ItemStatList &runewordStats, QString *error = 0);

    // runewords
    static QString runewordName(const RunewordTxt *runeword);
    static bool canMakeRuneword(ItemInfo *item, const RunewordTxt *runeword, QString *reason = 0);
    static QList<RunewordTxt *> runewordsForItem(ItemInfo *item);
    static bool makeRuneword(ItemInfo *item, const RunewordTxt *runeword, QString *error = 0, QStringList *warnings = 0);

    // runeword search (the Runeword tab of the Create item dialog)
    enum
    {
        ClassesCount = 7,                  // Enums::ClassName::classes()
        OtherClassBit = 1 << ClassesCount  // runewords for items of no class
    };
    // the class of a base item (ItemBase::classCode) as a bit: class c is bit c, items without a class are OtherClassBit
    static int itemClassMask(const ItemBase *base);
    // The classes of a runeword: bit c is class c. The class of an allowed item type is the class of its base items, if they all have the same one;
    // types of items of several classes or of none (weapons, helms, shields...) count as OtherClassBit, and types without base items are ignored.
    static int runewordClassMask(const RunewordTxt *runeword);
    // the highest required level of the runes, plus the runeword's own level modifier; the base item can raise it
    static int runewordRequiredLevel(const RunewordTxt *runeword);
    // true if the runeword can be made in some item of the type or of a type below it (Bow: the runewords for bows, Amazon bows and any weapon)
    static bool runewordFitsItemType(const RunewordTxt *runeword, const QByteArray &itemType);

    // new items have row and column -1, store them with ItemDataBase::storeItemIn()
    static ItemInfo *cloneItem(ItemInfo *item, QString *error = 0);
    static ItemInfo *duplicateItem(ItemInfo *item, QString *error = 0); // a copy with new random seeds (like a new item), also for its socketed items
    static ItemInfo *createSetItem(int setItemId, int ilvl, QString *error = 0, QStringList *warnings = 0);
    static ItemInfo *createBaseItem(const QByteArray &itemCode, int ilvl, QString *error = 0, QStringList *warnings = 0); // normal quality with the base's auto prefix

    // converts setitems.txt/runes.txt/automagic.txt properties into item stats, using the best value of each range
    static ItemStatList statsFromProperties(const QList<TxtPropertyRoll> &properties, const ItemBase *base, QStringList *warnings = 0);
    static int bestRoll(int min, int max) { return qAbs(max) >= qAbs(min) ? max : min; }
    static const AutoMagicTxt *autoMagicForBase(const ItemBase *base, int ilvl);

    // roll ranges of the item's own property lists from its auto prefix, quality (set, unique, magic and rare affixes, superior bonuses) and runeword;
    // stats that don't come from these (e.g. added ones) have no range. Returns false if a source is unknown; the main ranges are then left empty
    // (crafted and honorific items get bonuses that aren't saved in the item), the runeword ranges are filled anyway.
    static bool statRanges(ItemInfo *item, StatRanges *mainRanges, StatRanges *runewordRanges);
    static StatRanges rangesFromProperties(const QList<TxtPropertyRoll> &properties, const ItemBase *base);
    static bool statRange(const StatRanges &ranges, const ItemStat &stat, int groupIndex, StatRange *range); // range of one value of the stat
    static const RunewordTxt *runewordOfItem(ItemInfo *item);
    static QString rangeText(const StatRange &range);

    // custom items: magic quality without a prefix and a suffix, with any properties and the base's auto prefix
    static bool canCreateCustomItem(const ItemBase *base, QString *reason = 0); // not quest items, tomes and simple items (gems, runes, potions...)
    static bool isQuestBase(const ItemBase *base) { return base && (base->questId || base->questFlag); } // the game's quest column, 255 for Sigma's special items
    // displayed stats that the game's magic prefixes and suffixes can roll on the base at the item level, from the lowest to the highest roll
    static StatRanges possibleStatRanges(const ItemBase *base, int ilvl);
    static ItemInfo *createCustomItem(const QByteArray &itemCode, int ilvl, const ItemStatList &stats, QString *error = 0, QStringList *warnings = 0);
    static int statGroupFirst(int statId); // the stat whose ItemStat holds this one (e.g. 48 for 49), or the stat itself
    static ItemStatList mergedStats(const ItemStatList &first, const ItemStatList &second); // values of the same stat and param are added
    // minimum or maximum damage like the game's damage properties: the 1-hand, 2-hand and throw damage stats that fit the base (all of them for non-weapons)
    static bool isDamageStat(int statId, bool *isMinimum = 0);
    static ItemStatList damageStats(const ItemBase *base, int value, bool isMinimum);

    // whole items as fields (see ItemFields)
    static bool readFields(ItemInfo *item, ItemFields *fields, QString *error = 0);
    static QString fieldsBits(const ItemFields &fields, QString *error = 0); // padded bits without 'JM', empty if a value doesn't fit
    static ItemInfo *itemFromFields(const ItemFields &fields, QString *error = 0); // a new item with row and column -1
    static bool applyFields(ItemInfo *item, const ItemFields &fields, QString *error = 0); // replaces the item's bits, keeps its place
    static ItemFields newItemFields(const QByteArray &code, int ilvl); // normal quality, base values at the maximum, no properties

    // rules of the game for the item editor panel
    static bool canBeEthereal(const ItemBase *base, int quality, QString *reason = 0); // weapons and armor with durability, not low quality or set items
    static bool isAlwaysMagic(const ItemBase *base); // rings, amulets, charms and jewels: magic or better in the game
    // sets defense, durability and quantity to the base's maximum (defense + 1 with defense properties, like the game), with the ethereal changes
    static void resetBaseValues(ItemFields *fields, const ItemBase *base);
    // turns the ethereal flag on or off like the game: armor defense x3/2, durability max/2 + 1 (and back)
    static void setEthereal(ItemFields *fields, const ItemBase *base, bool isEthereal);
    static bool isValidPersonalizedName(const QString &name, QString *reason = 0);
    static QList<QByteArray> tiersOfBase(const QByteArray &code); // codes of the base's tiers (1) to (4) and (Sacred), empty if it has none

    // choices for the item editor panel
    static QList<const AutoMagicTxt *> magicAffixesForBase(const ItemBase *base, int ilvl, bool isPrefix); // the game can roll them on the base
    static QList<const RareNameTxt *> rareNamesForBase(const ItemBase *base, bool isPrefix); // the ones that fit in a save
    static QList<int> uniquesForBase(const QByteArray &code);
    static QList<int> superiorTypesForBase(const ItemBase *base); // qualityitems rows
    static QStringList lowQualityNames();                          // index is the saved type
    static QString propertiesSummary(const QList<TxtPropertyRoll> &properties, const ItemBase *base); // best values with their ranges

    enum StatCategory
    {
        AttributesCategory, LifeManaCategory, ResistancesCategory, DamageCategory, DefenseCategory, SkillsCategory, SpeedCategory,
        FindCategory, OtherCategory, HiddenCategory, StatCategoriesCount
    };
    static int statCategory(int statId);
    static QString statCategoryName(int category);
};

#endif // ITEMEDITOR_H
