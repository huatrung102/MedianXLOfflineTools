#ifndef ITEMEDITORDIALOGS_H
#define ITEMEDITORDIALOGS_H

#include "itemeditor.h"

#include <QDialog>
#include <QVector>


class ItemEditorPanel;
class PropertiesViewerWidget;

class QComboBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QTabWidget;
class QTreeWidget;
class QTreeWidgetItem;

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

private slots:
    void filterSetItems(const QString &text);
    void filterRunewords(const QString &text);
    void runewordSelected();
    void updatePreview();
    void tabChanged(int tab);

    void filterCustomBases() { applyCustomBaseFilter(); }
    void customBaseSelected();
    void customBaseChangedInPanel(const QByteArray &code); // tier changed in the panel

private:
    QTabWidget *_tabWidget;
    QTreeWidget *_setItemsTree, *_runewordsTree;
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
