#ifndef STRUCTS_H
#define STRUCTS_H

#include "enums.h"
#include "reversebitwriter.h"


// internal

struct ItemProperty
{
    int bitStringOffset, value;
    quint32 param; // param == 0 if it doesn't exist
    QString displayString; // not empty only for 'custom' descriptions

    ItemProperty() : bitStringOffset(0), value(0), param(0) {}
    ItemProperty(int v, quint32 p = 0) : bitStringOffset(0), value(v), param(p) {}
    ItemProperty(const QString &text) : bitStringOffset(0), value(0), param(0), displayString(text) {}
};

typedef QMultiMap<int, ItemProperty *> PropertiesMultiMap;
typedef QMap<int, ItemProperty *> PropertiesMap;


class ItemInfo;
typedef QList<ItemInfo *> ItemsList;

class ItemInfo
{
public:
    bool isQuest, isIdentified, isSocketed, isEar, isStarter, isExtended, isEthereal, isPersonalized, isRW;
    int location, whereEquipped, row, column, storage;
    struct
    {
        quint8 classCode, level;
        QByteArray name;
    } earInfo; // isEar == true
    QByteArray itemType; // key to get ItemBase
    // fields below exist if isExtended == true
    quint32 guid;
    quint8 socketablesNumber, ilvl, quality, variableGraphicIndex;
    int nonMagicType;                     // quality == 1 || quality == 3 (low quality or superior)
    int setOrUniqueId;                    // key to get SetItemInfo or UniqueItemInfo
    QByteArray inscribedName;             // isPersonalized == true
    int defense;                          // itemBase.genericType == Enums::ItemType::Armor
    int currentDurability, maxDurability; // itemBase.genericType != Enums::ItemTypeGeneric::Misc
    int quantity;                         // itemBase.isStackable == true
    qint8 socketsNumber;                  // isSocketed == true
    PropertiesMultiMap props, rwProps;//, setProps;
    ItemsList socketablesInfo;            // 0 <= size <= 6
    QString rwName;                       // isRW == true

    quint32 plugyPage;
    bool hasChanged;
    QString bitString;

    enum ParsingStatus
    {
        Failed,
        Corrupted,
        Ok
    } status;

    bool shouldDeleteEverything; // is set to false in DupeCheckDialog to prevent crash
    quint16 inscribedNameOffset;

    // bit offsets without 'JM', -1 if absent; set by ItemParser::parseItem() for extended items and used by ItemEditor
    int socketsNumberOffset;             // where the 4-bit sockets field is (isSocketed == true) or would be inserted
    int propsOffset, propsEndOffset;     // main property list, end is after the 511 terminator
    int rwPropsOffset, rwPropsEndOffset; // runeword property list (empty if !isRW); rwPropsEndOffset is the end of the item data

    // affixes (row + 1 in automagic.txt, magicprefix.txt and magicsuffix.txt, 0 if absent); set by ItemParser::parseItem() and used by ItemEditor
    int autoPrefix;
    int magicPrefixes[3], magicSuffixes[3]; // magic items use the first ones, rare and crafted items up to 3 of each
    int rareNames[2];                       // rare, crafted and honorific (tempered) items: ids of the first and second word (RareNameTxt), 0 if absent

    ItemInfo() { init(); }
    ItemInfo(const QString &bits) : bitString(bits) { init(); }
    ~ItemInfo() { if (shouldDeleteEverything) { qDeleteAll(props); qDeleteAll(rwProps); qDeleteAll(socketablesInfo); } }

    void move(int newRow, int newCol, quint32 newPage, bool shouldChangeBits = true)
    {
        row = newRow;
        column = newCol;
        plugyPage = newPage;

        if (shouldChangeBits)
        {
            hasChanged = true;
            ReverseBitWriter::updateItemRow(this);
            ReverseBitWriter::updateItemColumn(this);
        }
    }

private:
    void init() { plugyPage = 0; hasChanged = false; ilvl = 1; variableGraphicIndex = 0; location = row = column = storage = -1; whereEquipped = 0; shouldDeleteEverything = true;
                  socketsNumberOffset = propsOffset = propsEndOffset = rwPropsOffset = rwPropsEndOffset = -1;
                  autoPrefix = 0; for (int i = 0; i < 3; ++i) magicPrefixes[i] = magicSuffixes[i] = 0; rareNames[0] = rareNames[1] = 0; }
};


// no longer PlugY format, Sigma v2 instead
struct PlugyStashInfo
{ //-V802
    QString path;
    bool exists;
    quint32 version;
    quint32 activePage;
};


struct ItemPropertyDisplay
{
    QString displayString;
    int priority, propertyId;
    quint32 param; // of the property the line was made from (used to show its roll range)

    ItemPropertyDisplay() : priority(0), propertyId(0), param(0) {}
    ItemPropertyDisplay(const QString &displayString_, int priority_, int propertyId_, quint32 param_ = 0) : displayString(displayString_), priority(priority_), propertyId(propertyId_), param(param_) {}
};


// character

struct BaseStats
{
    struct StatsAtStart
    {
        qint32 strength, dexterity, vitality, energy;
        qint32 stamina;
        // life == vitality + 50
        // mana == energy

        StatsAtStart() {}
        StatsAtStart(qint32 str, qint32 d, qint32 v, qint32 e, qint32 sta) : strength(str), dexterity(d), vitality(v), energy(e), stamina(sta) {}

        qint32 statFromCode(Enums::CharacterStats::StatisticEnum statCode)
        {
            switch (statCode)
            {
            case Enums::CharacterStats::Strength:
                return strength;
            case Enums::CharacterStats::Dexterity:
                return dexterity;
            case Enums::CharacterStats::Vitality:
                return vitality;
            case Enums::CharacterStats::Energy:
                return energy;
            default:
                return 0;
            }
        }
    } statsAtStart;

    typedef struct StatsStep
    {
        qint32 life, stamina, mana; // divide by 4 and floor

        StatsStep() {}
        StatsStep(qint32 l, qint32 s, qint32 m) : life(l), stamina(s), mana(m) {}
    } StatsPerLevel, StatsPerPoint;

    StatsPerLevel statsPerLevel;
    StatsPerPoint statsPerPoint;

    BaseStats() {}
    BaseStats(StatsAtStart s, StatsStep l, StatsStep p) : statsAtStart(s), statsPerLevel(l), statsPerPoint(p) {}
};


// txt

struct ItemBase
{ //-V802
    QString name, spelldesc;
    quint8 width, height;
    Enums::ItemTypeGeneric::ItemTypeGenericEnum genericType;
    bool isStackable;
    quint16 rlvl, rstr, rdex;
    bool is1h2h, is2h;
    quint16 min1hDmg, max1hDmg;
    quint16 min2hDmg, max2hDmg;
    quint16 minThrowDmg, maxThrowDmg;
    QByteArray imageName;
    quint8 questId; // non-zero value means that it's a quest item
    quint8 strBonus, dexBonus;
    QList<QByteArray> types;
    qint8 socketableType, classCode;

    // item editor data from itembases.dat, valid if hasEditorData == true
    bool hasEditorData;
    quint8 gemSockets, maxSockets1, maxSockets25, maxSockets40; // maxSockets* come from the first item type, by item level 1-25, 26-40, 41+
    int minDefense, maxDefense;
    quint8 durability;
    bool hasNoDurability;
    quint16 maxStack;
    quint8 level, levelReq, varInvGfx; // varInvGfx comes from the first item type
    bool isThrowable;                  // from the first item type
    quint16 autoPrefixGroup;           // automagic.txt group
    bool isCompactSave;                // saved as a simple item without properties (gems, runes, potions...)
    quint8 questFlag;                  // the game's quest column: quest id, 255 for Sigma's special items

    ItemBase() : width(0), height(0), genericType(Enums::ItemTypeGeneric::Unknown), isStackable(false), rlvl(0), rstr(0), rdex(0), is1h2h(false), is2h(false),
        min1hDmg(0), max1hDmg(0), min2hDmg(0), max2hDmg(0), minThrowDmg(0), maxThrowDmg(0), questId(0), strBonus(0), dexBonus(0), socketableType(-1), classCode(-1),
        hasEditorData(false), gemSockets(0), maxSockets1(0), maxSockets25(0), maxSockets40(0), minDefense(0), maxDefense(0), durability(0), hasNoDurability(false),
        maxStack(0), level(0), levelReq(0), varInvGfx(0), isThrowable(false), autoPrefixGroup(0), isCompactSave(false), questFlag(0) {}
};

struct ItemType
{
    QList<QByteArray> baseItemTypes, variableImageNames;
    QString name; // the game's name of the type ("Gloves", "Amazon Bow"), empty if the data file has none
};

struct ItemPropertyTxt
{
    quint16 add;
    quint8 bits, paramBits;
    quint8 bitsSave, paramBitsSave; // saveBits != 0 only for properties from Enums::CharacterStats::StatisticEnum
    QList<quint16> groupIDs;
    QString descGroupNegative, descGroupPositive, descGroupStringAdd;
    QString descNegative, descPositive, descStringAdd;
    quint8 descFunc, descPriority, descVal;
    quint8 descGroupFunc, descGroupPriority, descGroupVal;
    QByteArray stat;
};

struct SetOrUniqueItemInfo
{
    quint16 rlvl, ilvl;
    QByteArray imageName;
};

struct SetFixedProperty
{
    QList<quint16> ids;
    int param, minValue, maxValue;

    SetFixedProperty() : param(0), minValue(0), maxValue(0) {}
};

struct SetItemInfo : public SetOrUniqueItemInfo
{
    QString itemName, setName;
    QByteArray key;
    QList<SetFixedProperty> fixedProperties;
};

struct UniqueItemInfo : public SetOrUniqueItemInfo
{
    QString name;
};

struct SkillInfo
{
    QString name;
    qint8 classCode, tab, row, col;
    quint16 imageId;
};

typedef QList<quint8> SkillList;

struct MysticOrb
{
    QByteArray itemCode;
    QList<quint16> statIds;
    qint16 value;
    quint32 param;
    quint8 rlvl;

    MysticOrb() : param(0) {}
};

struct RunewordInfo
{
    QList<QByteArray> allowedItemTypes;
    QString name;
};
typedef QMultiHash<QByteArray, RunewordInfo *> RunewordHash;


// item editor data (see utils/sigma_data)

// one function of a properties.txt row: turns a property into an item stat
struct TxtPropertyFunction
{
    quint8 func, set;
    qint16 stat, val;

    TxtPropertyFunction() : func(0), set(0), stat(-1), val(0) {}
};
typedef QList<TxtPropertyFunction> TxtPropertyFunctions;

// property slot of setitems.txt, runes.txt or automagic.txt; property is a properties.txt row, -1 if the slot is empty
struct TxtPropertyRoll
{
    int property, param, min, max;

    TxtPropertyRoll() : property(-1), param(0), min(0), max(0) {}
};

struct SetItemTxt
{
    QByteArray itemCode;
    quint16 lvl, lvlReq;
    quint8 addFunc;                                  // 0: partial bonuses are item properties, else bonus i goes to set list i / 2
    QList<TxtPropertyRoll> properties, partialBonuses; // 9 and 10 slots

    SetItemTxt() : lvl(0), lvlReq(0), addFunc(0) {}
};

struct RunewordTxt
{
    int index;
    QByteArray nameKey;
    quint16 stringId; // saved in runeword items
    bool isComplete;
    QList<QByteArray> allowedTypes, excludedTypes, runes;
    QList<TxtPropertyRoll> properties;

    RunewordTxt() : index(-1), stringId(0), isComplete(false) {}
};

// row of automagic.txt, magicprefix.txt or magicsuffix.txt
struct AutoMagicTxt
{
    int index; // saved items store index + 1
    quint16 group;
    int level, maxLevel, frequency;
    bool isSpawnable;
    QList<QByteArray> allowedTypes, excludedTypes;
    QList<TxtPropertyRoll> properties;

    AutoMagicTxt() : index(-1), group(0), level(0), maxLevel(0), frequency(0), isSpawnable(false) {}
};

struct UniqueItemTxt
{
    QByteArray itemCode;
    quint16 lvl, lvlReq;
    QList<TxtPropertyRoll> properties; // 12 slots

    UniqueItemTxt() : lvl(0), lvlReq(0) {}
};

// bonuses of superior items (qualityitems.txt); saved superior items store the row index
struct QualityItemTxt
{
    enum ItemKind { Armor, Weapon, Shield, Scepter, Wand, Staff, Bow, Boots, Gloves, Belt, ItemKindsCount }; // column order
    bool kinds[ItemKindsCount];        // the kinds of items that can get this bonus
    QList<TxtPropertyRoll> properties; // 2 slots

    QualityItemTxt() { for (int i = 0; i < ItemKindsCount; ++i) kinds[i] = false; }
};

// a word of rare item names (rareprefix.txt and raresuffix.txt); rare, crafted and tempered items save the id
struct RareNameTxt
{
    int id;        // index + 1 in the game's joined table: suffixes first, then prefixes
    bool isPrefix; // the first word of the name
    QByteArray nameKey;
    QList<QByteArray> allowedTypes, excludedTypes;

    RareNameTxt() : id(0), isPrefix(false) {}
};

// a skill for the item editor's skill picker (skillinfo.dat, made from the game's skills, skilldesc, states and missiles tables)
struct SkillTxt
{
    int id;
    QString name;
    qint8 classCode;                  // 0-6, -1 for skills without a class
    QList<QByteArray> kinds;          // Sigma's category word (spell, attack, buff, curse...), plus aura, curse and summon from the game's flags; "other" if none
    QList<QByteArray> elements;       // physical, fire, cold, lightning, poison, magic: the damage the skill does
    bool isAreaDamage;                // does damage and hits an area (radius, exploding missile or its description); a radius alone isn't enough
    bool isItemSkill;                 // its tooltip says "item granted skill"
    quint16 icon;                     // frame in the class's icon file, or in icons-shared for skills without a class
    qint16 requiredLevel, maxLevel;
    int itemCount;                    // properties of uniques, set items, runewords and affixes that cast it or give charges of it
    QString itemExamples, description;

    SkillTxt() : id(0), classCode(-1), isAreaDamage(false), isItemSkill(false), icon(0), requiredLevel(0), maxLevel(0), itemCount(0) {}
};

// possible values of one item stat as defined by the game data: worst and best roll (best is lower than worst for negative ranges)
struct StatRange
{
    qint64 worst, best;

    StatRange() : worst(0), best(0) {}
    StatRange(qint64 worst_, qint64 best_) : worst(worst_), best(best_) {}

    bool isFixed() const { return worst == best; }
    bool isAtBest(qint64 value) const { return best >= worst ? value >= best : value <= best; }
};
typedef QMap<QPair<int, quint32>, StatRange> StatRanges; // key is stat id and param

struct SocketableItemInfo
{
    struct Properties
    {
        int code, param, value;

        Properties() : code(-1), param(0), value(0) {}
        Properties(int c, int p, int v) : code(c), param(p), value(v) {}
    };

    enum PropertyType
    {
        Armor = 0,
        Shield,
        Weapon
    };

    QString name, letter;
    QHash<PropertyType, QList<Properties> > properties;
};


// helper

struct StashSortOptions
{
    bool isQualityOrderAscending;
    bool isNewRowTier, isNewRowCotw, isNewRowVisuallyDifferentMisc;
    bool isEachTypeFromNewPage, shouldPlaceSimilarMiscItemsOnOnePage, shouldSeparateSacred, shouldSeparateEth;

    quint32 firstPage, lastPage;
    int diffQualitiesBlankPages, diffTypesBlankPages;
};

#endif // STRUCTS_H
