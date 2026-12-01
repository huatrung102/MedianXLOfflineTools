#ifndef ITEMDATABASE_H
#define ITEMDATABASE_H

#include "structs.h"
#include "languagemanager.hpp"

#include <QSet>


struct FullSetInfo
{
    QList<QString> itemNames;
    QList<SetFixedProperty> partialSetProperties;
    QList<SetFixedProperty> fullSetProperties;
};

class QFile;

class ItemDataBase
{
    Q_DECLARE_TR_FUNCTIONS(ItemDataBase)

public:
    static const double EtherealMultiplier;
    static const char *const kJewelType;
    static QByteArray decompressedFileData(const QString &compressedFilePath, const QString &errorMessage);

    static QHash<QByteArray, ItemBase *> *Items();
    static QHash<QByteArray, ItemType> *ItemTypes();
    static QHash<uint, ItemPropertyTxt *> *Properties();
    static QHash<uint, SetItemInfo *> *Sets();
    static QList<SkillInfo *> *Skills();
    static QHash<uint, UniqueItemInfo *> *Uniques();
    static QHash<uint, MysticOrb *> *MysticOrbs();
    static QHash<uint, QString> *Monsters();
    static RunewordHash *RW();
    static QHash<QByteArray, SocketableItemInfo *> *Socketables();
    static QStringList *NonMagicItemQualities();

    static QHash<QString, quint32> tblIndexLookup;
    static QHash<quint32, QString> *StringTable();
    static QString stringFromTblKey(const QString &key);

    static FullSetInfo fullSetInfoForKey(const QByteArray &setKey) { return _sets.value(setKey); }
    static QString completeItemName(ItemInfo *item, bool shouldUseColor, bool showQualityText = true);
    static QHash<int, ColorsManager::ColorIndex> *itemQualityColorsHash();
    static ColorsManager::ColorIndex colorOfItem(ItemInfo *item);
    static QString &removeColorCodesFromString(QString &s);

    static ItemInfo *loadItemFromFile(const QString &fileName);
    static ItemsList extractItemsFromPage(const ItemsList &items, quint32 page) { return extractItemsFromPageRange(items, page, page); }
    static ItemsList extractItemsFromPageRange(const ItemsList &items, quint32 firstPage, quint32 lastPage);
    static ItemsList itemsStoredIn(int storage, int location = Enums::ItemLocation::Stored, quint32 *pPlugyPage = 0, ItemsList *allItems = 0);
    static bool storeItemIn(ItemInfo *item, Enums::ItemStorage::ItemStorageEnum storage, quint8 rowsTotal, quint8 colsTotal, quint32 plugyPage = 0, bool shouldChangeCoordinatesBits = true);
    static bool storeItemIn(ItemInfo *item, Enums::ItemStorage::ItemStorageEnum storage, quint8 rowsTotal, quint8 colsTotal, Enums::ItemLocation::ItemLocationEnum location, ItemsList *pItems = 0, quint32 plugyPage = 0, bool shouldChangeCoordinatesBits = true);
    static bool canStoreItemAt(quint8 row, quint8 col, const QByteArray &storeItemType, const ItemsList &items, int rowsTotal, int colsTotal);
    // stores the item with its top left corner at the cell if it fits among the items (location becomes stored, body position 0)
    static bool storeItemAt(ItemInfo *item, Enums::ItemStorage::ItemStorageEnum storage, quint8 row, quint8 col, quint8 rowsTotal, quint8 colsTotal, const ItemsList &items, quint32 plugyPage = 0);

    static bool isClassCharm(const QByteArray &itemType);
    static bool isClassCharm(ItemInfo *item);
    static bool isUberCharm(const QList<QByteArray> &itemBaseTypes);
    static bool isUberCharm(const QByteArray &itemBaseType);
    static bool isUberCharm(ItemInfo *item);
    static bool isGenericSocketable(ItemInfo *item); // checks if an item is a gem or a rune
    static bool isCube(ItemInfo *item);
    static bool isTomeWithScrolls(ItemInfo *item);

    static bool doesItemGrantBonus(ItemInfo *item);
    static bool isCtcProperty(int propId) { return propId != Enums::ItemProperties::SkillCapIncrease && propId != Enums::ItemProperties::CooldownReduction && Properties()->value(propId)->descPositive.startsWith('%'); }

    static bool canDisenchantIntoArcaneShards(ItemInfo *item);
    static bool canDisenchantIntoSignetOfLearning(ItemInfo *item);

    // item editor data (utils/sigma_data); the containers are empty if the files are missing
    static QList<TxtPropertyFunctions> *TxtProperties(); // index is the properties.txt row
    static QHash<uint, SetItemTxt *> *SetItemsTxt();     // key is the set item id
    static QList<RunewordTxt *> *RunewordsTxt();
    static QList<AutoMagicTxt *> *AutoMagic();           // index is the automagic.txt row
    static bool hasItemEditorData();
    // used only to show roll ranges
    static QList<AutoMagicTxt *> *MagicPrefixes();       // index is the magicprefix.txt row
    static QList<AutoMagicTxt *> *MagicSuffixes();       // index is the magicsuffix.txt row
    static QHash<uint, UniqueItemTxt *> *UniqueItemsTxt(); // key is the unique item id
    static QList<QualityItemTxt *> *QualityItemsTxt();   // index is the qualityitems.txt row
    static QList<RareNameTxt *> *RareNames();            // index is id - 1
    static QList<SkillTxt *> *SkillsTxt();               // skills with a name, by id
    static QString rareItemName(ItemInfo *item);         // rare, crafted and honorific items: "First Second", empty if unknown
    static QString rareNameWord(const RareNameTxt *rareName);

private:
    static QHash<QByteArray, FullSetInfo> _sets;

    static QByteArray itemEditorFileData(const QString &fileName);
    static void loadItemEditorBaseData(QHash<QByteArray, ItemBase *> *items);
    static void loadMagicAffixes(const QString &fileName, QList<AutoMagicTxt *> *affixes);

    static QList<QByteArray> stringArrayOfCurrentLineInFile(QIODevice &d);
    static void expandMultilineString(QString *stringToExpand);

    static bool canDisenchant(ItemInfo *item);
};
#endif // ITEMDATABASE_H
