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
};

#endif // ITEMEDITOR_H
