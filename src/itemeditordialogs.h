#ifndef ITEMEDITORDIALOGS_H
#define ITEMEDITORDIALOGS_H

#include "itemeditor.h"

#include <QDialog>
#include <QVector>


class PropertiesViewerWidget;

class QComboBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTabWidget;
class QTreeWidget;
class QTreeWidgetItem;

// Edits the number of sockets and the property lists of an item. The caller applies the result with ItemEditor::applyEdits().
class ItemEditorDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ItemEditorDialog(ItemInfo *item, QWidget *parent = 0);
    virtual ~ItemEditorDialog() {}

    int sockets() const;
    ItemStatList mainStats() const { return _stats[0]; }
    ItemStatList runewordStats() const { return _stats[1]; }
    bool hasChanges() const;

private slots:
    void addStat();
    void editStat();
    void removeStat();
    void updateButtons();

private:
    ItemInfo *_item;
    ItemStatList _stats[2], _originalStats[2]; // main and runeword lists
    StatRanges _ranges[2];                     // roll ranges of the original item
    QSpinBox *_socketsSpinBox;
    QTabWidget *_listsTabWidget;
    QTreeWidget *_statsTrees[2];
    QPushButton *_editButton, *_removeButton;

    int currentList() const;
    void fillTree(int list);
};


// Chooses a property and its values. With a stat, only the values of that stat can be changed.
// ranges: roll ranges of the item's list, shown next to the values.
// isRestrictedToRanges: the param can't be changed and values that have a range must stay in it.
class PropertyDialog : public QDialog
{
    Q_OBJECT

public:
    explicit PropertyDialog(QWidget *parent = 0, const StatRanges *ranges = 0);
    explicit PropertyDialog(const ItemStat &stat, QWidget *parent = 0, const StatRanges *ranges = 0, bool isRestrictedToRanges = false);
    virtual ~PropertyDialog() {}

    ItemStat stat() const;

private slots:
    void filterProperties(const QString &text);
    void propertySelected();
    void updatePreview();
    void setMaximumValue(); // Max button of a value or of the charges

private:
    enum ParamKind
    {
        NoParam,
        PlainParam,
        SkillParam,      // param is a skill id
        SkillLevelParam, // param is skill id << 6 + skill level
        ClassParam
    };

    int _statId;
    ParamKind _paramKind;
    bool _hasCharges, _isRestrictedToRanges;
    StatRanges _ranges;
    QLineEdit *_filterLineEdit;
    QTreeWidget *_propertiesTree;
    QLabel *_propertyLabel, *_paramLabel, *_skillLabel, *_skillNameLabel, *_levelLabel, *_classLabel, *_chargesLabel, *_previewLabel;
    QSpinBox *_paramSpinBox, *_skillSpinBox, *_levelSpinBox, *_chargesSpinBox;
    QComboBox *_classComboBox;
    QList<QLabel *> _valueLabels, _rangeLabels;
    QList<QSpinBox *> _valueSpinBoxes;
    QList<QPushButton *> _maxButtons;
    QPushButton *_chargesMaxButton;
    QDialogButtonBox *_buttonBox;

    void init(bool canChooseProperty);
    void setupForStat(int statId);
    void setStatValues(const ItemStat &stat);
    void updateRangeLabels();
    void restrictToRanges(); // limits the param and the values (isRestrictedToRanges)
    // what the Max buttons set: the best roll on this item if the property is one of its rolls, else the highest value the editor allows
    int maximumValue(int field, bool *isItemRange) const;
    int maximumCharges(bool *isItemRange) const;
};


// Creates a set item or a runeword (on a new base item) with the best values, or a custom item: any base with the properties chosen by the user.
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

    explicit CreateItemDialog(QWidget *parent = 0, bool isPlacedAtCell = false);
    virtual ~CreateItemDialog();

    ItemInfo *takeItem(); // the caller owns the item

    // custom item tab
    enum BaseGroup // groups of the base item list; a base can be in several
    {
        AllGroup = 0,
        WeaponsGroup, OneHandedGroup, TwoHandedGroup,
        ArmorGroup, HelmsGroup, BodyArmorGroup, ShieldsGroup, GlovesGroup, BootsGroup, BeltsGroup, OtherArmorGroup,
        RingsGroup, AmuletsGroup, CharmsGroup, JewelsGroup,
        QuestGroup, OtherGroup,
        BaseGroupsCount
    };
    static int baseGroups(const ItemBase *base); // bit mask of BaseGroup

    bool selectCustomBase(const QByteArray &itemCode);
    bool selectCustomGroup(int group);
    ItemStatList checkedCustomStats() const;

private slots:
    void filterSetItems(const QString &text);
    void filterRunewords(const QString &text);
    void runewordSelected();
    void updatePreview();
    void tabChanged(int tab);

    void filterCustomBases() { applyCustomBaseFilter(); }
    void filterCustomStats(const QString &text);
    void customBaseSelected();
    void customStatChanged(QTreeWidgetItem *treeItem, int column);
    void changeCustomStat();
    void setCheckedCustomStatsToMaximum();
    void addOtherCustomStat();

private:
    struct CustomStatRow
    {
        ItemStat stat;
        bool isChecked, isExtra; // extra: added with "Add other property...", has no range

        CustomStatRow() : isChecked(false), isExtra(false) {}
    };

    QTabWidget *_tabWidget;
    QTreeWidget *_setItemsTree, *_runewordsTree;
    QComboBox *_baseComboBox;
    QSpinBox *_ilvlSpinBox;
    PropertiesViewerWidget *_previewWidget;
    QLabel *_hintLabel, *_messageLabel;
    QDialogButtonBox *_buttonBox;
    ItemInfo *_item;
    QString _setAndRunewordHint, _customItemHint;

    QLabel *_imageLabel; // picture of the item being created (or of the chosen custom base)
    QTreeWidget *_customGroupsTree, *_customBasesTree, *_customStatsTree;
    QLineEdit *_customBasesFilter, *_customStatsFilter;
    QLabel *_customStatsLabel;
    QByteArray _customBaseCode;
    StatRanges _customRanges;
    QList<CustomStatRow> _customRows; // index is the Qt::UserRole data of the tree items
    bool _isFillingCustomStats;

    QWidget *createCustomItemTab();
    void createCustomGroups(const QVector<int> &groupCounts);
    void applyCustomBaseFilter(); // group and search text
    void updateItemImage();
    void fillCustomStats();
    QTreeWidgetItem *addCustomStatTreeItem(int row);
    void updateCustomStatRow(int row);
    int currentCustomRow() const;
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
