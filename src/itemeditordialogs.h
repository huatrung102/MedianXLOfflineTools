#ifndef ITEMEDITORDIALOGS_H
#define ITEMEDITORDIALOGS_H

#include "itemeditor.h"

#include <QDialog>
#include <QVector>


class ItemEditorPanel;
class PropertiesViewerWidget;

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QTabWidget;
class QTreeWidget;
class QTreeWidgetItem;

// The filters of the runeword list and of the set item list: classes (checkboxes like the skill picker's; Other is for items of no class), the highest
// required level and an item type. A box needs one of its checked classes, no checked class shows nothing. The text search stays in the dialog.
class ItemFilterWidget : public QWidget
{
    Q_OBJECT

public:
    enum Kind // what the list holds; only the tooltips differ
    {
        RunewordsKind,
        SetItemsKind
    };

    ItemFilterWidget(Kind kind, QWidget *parent = 0);

    void setItemTypes(const QList<QByteArray> &codes); // the choices after "All item types"; keeps the current choice if it is still there
    void setCountText(const QString &text);            // shown right of the filters

    int classMask() const;        // the checked classes as bits of ItemEditor::runewordClassMask()
    int maxRequiredLevel() const; // 0: any
    QByteArray itemType() const;  // empty: all

    // what the widgets do, also used by the tests
    void setClassChecked(int classCode, bool isChecked); // -1: Other
    void setAllClassesChecked(bool isChecked);
    void setMaxRequiredLevel(int level);
    bool setItemType(const QByteArray &code); // empty: all; false if the type isn't listed

    static QString itemTypeText(const QByteArray &code); // "Name (code)"
    // The type the set item list offers for a base item: its first type. Sigma's "(Sacred)" tiers (Boots (Sacred)) are replaced by the normal type (Boots),
    // all set items are of these tiers. Empty if the base has no type.
    static QByteArray itemTypeOfBase(const ItemBase *base);

signals:
    void changed();

private slots:
    void allClassesToggled(bool isChecked);
    void classToggled();

private:
    QCheckBox *_allClassesCheckBox;
    QList<QCheckBox *> _classCheckBoxes;
    QSpinBox *_levelSpinBox;
    QComboBox *_typeComboBox;
    QLabel *_countLabel;
    bool _isUpdatingClasses;
};

// Creates a set item or a runeword (on a new base item) with the best values, or a custom item: any base item edited with ItemEditorPanel.
// isPlacedAtCell: the item will go to a chosen cell (only changes the hint text).
class CreateItemDialog : public QDialog
{
    Q_OBJECT

public:
    enum Tab
    {
        SetItemTab = 0,
        RunewordTab,
        CustomItemTab
    };

    enum BaseGroup // groups of the custom item base list; a base can be in several
    {
        AllGroup = 0,
        WeaponsGroup, OneHandedGroup, TwoHandedGroup,
        ArmorGroup, HelmsGroup, BodyArmorGroup, ShieldsGroup, GlovesGroup, BootsGroup, BeltsGroup, OtherArmorGroup,
        RingsGroup, AmuletsGroup, CharmsGroup, JewelsGroup,
        QuestGroup, OtherGroup,
        BaseGroupsCount
    };
    static int baseGroups(const ItemBase *base); // bit mask of BaseGroup

    explicit CreateItemDialog(QWidget *parent = 0, bool isPlacedAtCell = false);
    virtual ~CreateItemDialog();

    ItemInfo *takeItem(); // the caller owns the item

    // custom item tab
    bool selectCustomBase(const QByteArray &itemCode);
    bool selectCustomGroup(int group);
    ItemEditorPanel *customPanel() const { return _customPanel; }

    // set item and runeword tabs
    ItemFilterWidget *setItemFilter() const { return _setItemFilter; }
    QTreeWidget *setItemsTree() const { return _setItemsTree; }
    void setSetItemSearchText(const QString &text);
    int visibleSetItemCount() const;
    ItemFilterWidget *runewordFilter() const { return _runewordFilter; }
    QTreeWidget *runewordsTree() const { return _runewordsTree; }
    void setRunewordSearchText(const QString &text);
    int visibleRunewordCount() const;
    QString messageText() const; // the preview's message: why the item can't be created, or the warnings of a new item

private slots:
    void applySetItemFilter();  // search text and the filters of the set item tab
    void applyRunewordFilter(); // search text and the filters of the runeword tab
    void runewordSelected();
    void updatePreview();
    void tabChanged(int tab);

    void filterCustomBases() { applyCustomBaseFilter(); }
    void customBaseSelected();
    void customBaseChangedInPanel(const QByteArray &code); // tier changed in the panel

private:
    QTabWidget *_tabWidget;
    QTreeWidget *_setItemsTree, *_runewordsTree;
    QLineEdit *_setItemsSearch, *_runewordsSearch;
    ItemFilterWidget *_setItemFilter, *_runewordFilter;
    QComboBox *_baseComboBox;
    QWidget *_ilvlWidget; // item level of the set and runeword tabs; the custom item panel has its own
    QSpinBox *_ilvlSpinBox;
    PropertiesViewerWidget *_previewWidget;
    QLabel *_imageLabel, *_hintLabel, *_messageLabel;
    QDialogButtonBox *_buttonBox;
    ItemInfo *_item;
    QString _setAndRunewordHint, _customItemHint;

    QTreeWidget *_customGroupsTree, *_customBasesTree;
    QLineEdit *_customBasesFilter;
    ItemEditorPanel *_customPanel;
    QByteArray _customBaseCode;
    bool _isSyncingCustomBase;

    QWidget *createCustomItemTab();
    void createCustomGroups(const QVector<int> &groupCounts);
    void applyCustomBaseFilter(); // group and search text
    void updateItemImage();
};


// Turns an existing item into a runeword: sets the sockets, inserts the runes and adds the runeword properties.
class MakeRunewordDialog : public QDialog
{
    Q_OBJECT

public:
    explicit MakeRunewordDialog(ItemInfo *item, QWidget *parent = 0);
    virtual ~MakeRunewordDialog();

    RunewordTxt *selectedRuneword() const;

private slots:
    void filterRunewords(const QString &text);
    void updatePreview();

private:
    ItemInfo *_item, *_previewItem;
    QTreeWidget *_runewordsTree;
    PropertiesViewerWidget *_previewWidget;
    QLabel *_messageLabel;
    QDialogButtonBox *_buttonBox;
};

#endif // ITEMEDITORDIALOGS_H
