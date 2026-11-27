#ifndef ITEMSPROPERTIESSPLITTER_H
#define ITEMSPROPERTIESSPLITTER_H

#include "structs.h"

#include <QSplitter>

#ifndef QT_NO_DEBUG
#define DUMP_INFO_ACTION
#endif


class ItemStorageTableView;
class ItemStorageTableModel;
class PropertiesViewerWidget;

class QModelIndex;
class QMenu;

typedef QMultiMap<quint8, ItemInfo *> UpgradableItemsMultiMap;

class ItemsPropertiesSplitter : public QSplitter
{
    Q_OBJECT

public:
    explicit ItemsPropertiesSplitter(ItemStorageTableView *itemsView, QWidget *parent = 0);
    virtual ~ItemsPropertiesSplitter() {}

    void setModel(ItemStorageTableModel *model);

    PropertiesViewerWidget *propertiesWidget() const { return _propertiesWidget; }
    ItemStorageTableView   *itemsView()        const { return _itemsView; }
    ItemStorageTableModel  *itemsModel()       const { return _itemsModel; }

    virtual void setItems(const ItemsList &newItems);
    virtual void showItem(ItemInfo *item);
    void showFirstItem();
    virtual ItemsList *getItems() { return &_allItems; }
    virtual bool storeItemInStorage(ItemInfo *item, int storage, bool emitSignal = false);
    // stores the item with its top left corner at the cell of the shown storage (PlugY: of the shown page); false if it doesn't fit there
    virtual bool storeItemAtCell(ItemInfo *item, int storage, int row, int column, bool emitSignal = false);
    virtual void addItemToList(ItemInfo *item, bool emitSignal = true);
    void setCellSpanForItem(ItemInfo *item);
    virtual bool canAddItems() const { return true; } // items can be added to empty cells (not on the gear tab)

    static ItemInfo *copiedItem(); // the item copied with "Copy item" (0 if none), kept until the app quits; paste a duplicate of it

    virtual void clearItemsInCurrentStorage() { setItems(ItemsList()); }
    void setCurrentStorageHasChanged();

    virtual QPair<bool, bool> updateDisenchantButtonsState(bool includeUniques, bool includeSets, bool toCrystals, ItemsList *pItems = 0);
    virtual QPair<bool, bool> updateUpgradeButtonsState(int reserveRunes, ItemsList *pItems = 0);

    virtual ItemsList disenchantAllItems(bool toShards, bool upgradeToCrystals, bool eatSignets, ItemsList *pItems = 0);
    virtual void upgradeGems(ItemsList *pItems = 0);
    virtual void upgradeRunes(int reserveRunes, ItemsList *pItems = 0);

    int itemCount() const { return _allItems.size(); }

signals:
    void itemCountChanged(int itemCount);
    void itemDeleted();
    void cubeDeleted(bool = true);  // connect directly to QAction's setEnabled() slot
    void itemsChanged(bool = true); // connect directly to main window's setModified() slot
    void signetsOfLearningEaten(int signets);
    void itemMovingBetweenStashes(ItemInfo *);
    void addItemRequested(int row, int column);   // "Add item..." on an empty cell
    void pasteItemRequested(int row, int column); // "Paste item" on an empty cell

protected slots:
    void itemSelected(const QModelIndex &index, bool display = true);
    void moveItem(const QModelIndex &newIndex, const QModelIndex &oldIndex);

    void showContextMenu(const QPoint &pos);
    virtual bool moveBetweenStashes();
    void exportText();
    void copyAllItemsBBCode(QAction *action);
    void copyItemBBCode(QAction *action);
    void disenchantSelectedItem();
//    void unsocketItem();
    void downgradeSelectedRune();
    void eatSelectedSignet();
    void collectShrinesToVessel();
    void extractShrinesFromVessel();
    void depersonalize();
    void personalize();
    void editItem();
    void makeRuneword();
    void copyItem();
    void addItemTriggered() { emit addItemRequested(_menuCellRow, _menuCellColumn); }
    void pasteItemTriggered() { emit pasteItemRequested(_menuCellRow, _menuCellColumn); }
    void deleteItemTriggered();
#ifdef DUMP_INFO_ACTION
    void dumpInfo(ItemInfo *item = 0, bool shouldShowMsgBox = true);
#endif // DUMP_INFO_ACTION


protected:
    enum ItemAction
    {
        //ExportBbCode,
        //ExportHtml,
        CopyItemBBCode,
        DisenchantShards,
        DisenchantSignet,
        //Unsocket,
        RemoveMO,
        EatSignetOfLearning,
        Delete
    };

    ItemStorageTableView *_itemsView;
    PropertiesViewerWidget *_propertiesWidget;

    QHash<ItemAction, QAction *> _itemActions;
    ItemStorageTableModel *_itemsModel;
    ItemsList _allItems;
    int _menuCellRow, _menuCellColumn; // empty cell of the last context menu

    void updateItems(const ItemsList &newItems);
    void showEmptyCellMenu(const QModelIndex &cell, const QPoint &pos);
    virtual ItemsList itemsInView() const { return _allItems; } // items of the shown storage (PlugY: of the shown page)
    virtual quint32 pageInView() const { return 0; }
    void itemEdited(ItemInfo *item);
    void deleteItem(ItemInfo *item);
    void performDeleteItem(ItemInfo *item, bool emitSignal = true);
    ItemInfo *selectedItem(bool showError = true);

    virtual void removeItemFromList(ItemInfo *item, bool emitSignal = true);
    virtual void removeItemFromModel(ItemInfo *item);
    ItemInfo *disenchantItemIntoItem(ItemInfo *oldItem, ItemInfo *newItem, bool emitSignal = true);
    virtual bool isItemInCurrentStorage(ItemInfo *item) const { Q_UNUSED(item); return true; }
    bool upgradeItemsInMap(UpgradableItemsMultiMap &itemsMap, quint8 maxKey, const QString &itemNameFormat);

    bool canSocketableMapBeUpgraded(const UpgradableItemsMultiMap &socketableMap);
    QHash<QByteArray, UpgradableItemsMultiMap> gemsMapsFromItems(const ItemsList &items);
    UpgradableItemsMultiMap runesMapFromItems(const ItemsList &items, int reserveRunes);

    QString itemBBCode(const QString &name, const QString &codeType);
    QString itemNameBBCode(ItemInfo *item);
    QMenu *createCopyBBCodeMenu(bool addShortcut);
    void createItemActions();
    QAction *separatorAction();
    void createActionsForMysticOrbs(QMenu *parentMenu, bool isItemMO, ItemInfo *item);

    virtual bool shouldAddMoveItemAction() const;
    virtual QString moveItemActionText() const;
};

#endif // ITEMSPROPERTIESSPLITTER_H
