#ifndef ITEMEDITORPANEL_H
#define ITEMEDITORPANEL_H

#include "itemeditor.h"

#include <QDialog>
#include <QWidget>


class PropertiesViewerWidget;

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTabBar;
class QTreeWidget;
class QTreeWidgetItem;

// Edits the param and the values of one property in place: param fields by kind (skill, skill and level, class), values with Max buttons
// and the range on the item. Values stay in the range unless "Allow values outside the range" is checked.
class StatValuesEditor : public QWidget
{
    Q_OBJECT

public:
    explicit StatValuesEditor(QWidget *parent = 0);

    void setStat(const ItemStat &stat, const StatRanges &ranges, bool canChangeParam, bool allowsOutsideRange);
    void clearStat();
    bool hasStat() const { return _statId >= 0; }
    ItemStat stat() const;
    bool allowsOutsideRange() const;
    bool isValid(QString *error = 0) const;
    void setMaximum(); // every value (or the charges) to its maximum

signals:
    void statChanged();

public slots:
    void chooseSkill(); // opens SkillPickerDialog for the skill ID

private slots:
    void valuesChanged();
    void maxButtonClicked();
    void outsideRangeToggled();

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
    bool _hasCharges, _isSetting;
    ItemStat _originalStat; // the stat given to setStat(); its current charges stay while the maximum charges don't change
    StatRanges _ranges;
    QLabel *_titleLabel, *_paramLabel, *_skillLabel, *_skillNameLabel, *_levelLabel, *_classLabel, *_chargesLabel, *_descriptionLabel;
    QSpinBox *_paramSpinBox, *_skillSpinBox, *_levelSpinBox, *_chargesSpinBox;
    QComboBox *_classComboBox;
    QCheckBox *_outsideRangeCheckBox;
    QList<QLabel *> _valueLabels, _rangeLabels;
    QList<QSpinBox *> _valueSpinBoxes;
    QList<QPushButton *> _maxButtons;
    QPushButton *_chargesMaxButton, *_skillPickButton;

    void setupForStat(int statId, quint32 param = 0, bool keepsParam = false);
    void setValues(const ItemStat &stat);
    void applyLimits(); // the save format limits, and the ranges unless the values may leave them
    void updateTexts();
    int maximumValue(int field, bool *isItemRange) const;
    int maximumCharges(bool *isItemRange) const;
};


// Everything about an item in one place, without popups: base tier, quality and its choices (low quality kind, superior bonus, magic prefix and
// suffix, rare name words, unique), ethereal, personalized name, item level, sockets, and the properties: a list of the ones it can get (filter by
// group and text) and the list of its properties with a delete button each; the selected one is edited below the list.
// Used for an existing item (setItem) and for a new one (setNewBase).
class ItemEditorPanel : public QWidget
{
    Q_OBJECT

public:
    enum RowSource // where a property comes from; properties of a choice are replaced when the choice changes
    {
        AddedSource,
        ItemSource,
        AutoPrefixSource,
        PrefixSource,
        SuffixSource,
        SuperiorSource,
        UniqueSource
    };

    explicit ItemEditorPanel(QWidget *parent = 0);

    bool setItem(ItemInfo *item, QString *error = 0); // false if the item can't be edited here
    void setNewBase(const QByteArray &code);          // keeps the quality, the item level and the added properties if they fit
    void clear();

    bool isEditing() const { return _item != 0; }
    QByteArray baseCode() const { return _code; }
    ItemFields fields(QString *error = 0) const;    // the item as it is now; if error is set the fields can't be saved
    ItemInfo *createItem(QString *error = 0) const; // the caller owns it (a new item, or a preview of the edited one)
    bool hasChanges() const;

    // what the widgets do, also used by the tests
    bool selectQuality(int quality);
    bool selectChoice(int combo, int index); // combo 0 or 1 of the quality's choices, index in its list
    int choiceCount(int combo) const;
    bool selectTier(const QByteArray &code);
    void setEthereal(bool isEthereal);
    bool canBeEthereal() const;
    void setPersonalized(bool isPersonalized, const QString &name = QString());
    void setItemLevel(int ilvl);
    void setSockets(int sockets);
    void setOnlyPossibleProperties(bool isOnly);
    bool addProperty(int statId, quint32 param = 0);
    bool removeProperty(int row);
    bool selectProperty(int row);
    int propertyCount() const { return _rows[_list].size(); }
    ItemStat propertyAt(int row) const { return _rows[_list].value(row).stat; }
    int sourceAt(int row) const { return _rows[_list].value(row).source; }
    QTreeWidget *availableTree() const { return _availableTree; }
    QTreeWidget *chosenTree() const { return _chosenTree; }
    StatValuesEditor *valuesEditor() const { return _valuesEditor; }

signals:
    void changed();
    void baseChanged(const QByteArray &code); // the tier changed

private slots:
    void tierChanged(int index);
    void qualityChanged(int index);
    void choiceChanged();
    void etherealToggled(bool isOn);
    void personalizedToggled(bool isOn);
    void nameEdited();
    void itemLevelChanged(int ilvl);
    void socketsChanged(int sockets);
    void availableFilterChanged();
    void addSelectedProperty();
    void chosenSelectionChanged();
    void removeButtonClicked();
    void removeSelectedProperty(); // Delete key and the list's context menu
    void valuesEdited();
    void listChanged(int index);

private:
    struct StatRow
    {
        ItemStat stat;
        int source;
        bool expandsDamage;      // the minimum or maximum damage of all damage kinds the base has (like the game's damage properties)
        bool allowsOutsideRange;
        StatRanges ranges;

        StatRow() : source(AddedSource), expandsDamage(false), allowsOutsideRange(false) {}
    };

    ItemInfo *_item;          // edited item, 0 for a new one
    ItemFields _original;     // fields of the edited item, or of the new base
    const ItemBase *_base;
    QByteArray _code;
    int _quality, _lowType, _superiorType, _magicPrefix, _magicSuffix, _uniqueId;
    int _rareNames[2];
    bool _isEthereal, _isPersonalized;
    QString _personalizedName;
    int _ilvl, _sockets;
    QList<StatRow> _rows[2];  // main and runeword lists
    int _list;
    StatRanges _possibleRanges;
    bool _isUpdating;

    QComboBox *_tierComboBox, *_qualityComboBox, *_choiceComboBoxes[2], *_groupComboBox;
    QLabel *_choiceLabels[2], *_socketsHintLabel, *_availableLabel;
    QCheckBox *_etherealCheckBox, *_personalizedCheckBox, *_onlyPossibleCheckBox;
    QLineEdit *_nameLineEdit, *_searchLineEdit;
    QSpinBox *_ilvlSpinBox, *_socketsSpinBox;
    QTreeWidget *_availableTree, *_chosenTree;
    QPushButton *_addButton;
    QTabBar *_listTabBar;
    StatValuesEditor *_valuesEditor;

    void changeBase(const QByteArray &code, bool isNewItem);
    void fillWidgets();
    void fillTiers();
    void fillQualities();
    void fillChoices();
    void fillAvailable();
    void fillChosen(int rowToSelect = -1);
    void updateChosenItem(int row);
    void updateItemWidgets(); // enabled states and limits

    void setSourceRows(int source, const QList<TxtPropertyRoll> *properties); // replaces the rows of a source in place (0: removes them)
    void updateAutoPrefixRows(); // new items: the base's automatic property, except for unique items
    void addChoiceRows();      // rows of the current quality's choices
    void removeChoiceRows();   // rows of every quality choice
    QList<TxtPropertyRoll> choiceProperties(int source) const;
    bool isValidChoice(int source) const;
    void resetInvalidChoices(); // for the base and item level
    StatRanges rangesForStat(const ItemStat &stat) const;
    static QString sourceName(int source);
};


// Edits an existing item with ItemEditorPanel and shows the result. The caller applies resultFields() after exec().
class EditItemDialog : public QDialog
{
    Q_OBJECT

public:
    explicit EditItemDialog(ItemInfo *item, QWidget *parent = 0);
    virtual ~EditItemDialog();

    bool isValid(QString *error = 0) const;
    ItemEditorPanel *panel() const { return _panel; }
    ItemFields resultFields() const { return _result; }
    bool hasChanges() const { return _panel->hasChanges(); }

public slots:
    virtual void accept();

private slots:
    void updatePreview();

private:
    ItemInfo *_item, *_previewItem;
    ItemEditorPanel *_panel;
    PropertiesViewerWidget *_previewWidget;
    QLabel *_imageLabel, *_messageLabel;
    QDialogButtonBox *_buttonBox;
    bool _isValid;
    QString _error;
    ItemFields _result;
};

#endif // ITEMEDITORPANEL_H
