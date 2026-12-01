#ifndef SKILLPICKERDIALOG_H
#define SKILLPICKERDIALOG_H

#include <QDialog>
#include <QList>

struct SkillTxt;

class QCheckBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QTreeWidget;

// Finds the skill of a skill property (chance to cast, charges, skill bonuses): filters by class, kind (Sigma's category words plus aura, curse and summon),
// damage type, area damage, item skills and text, and shows each skill's picture and information. Within a box a skill needs one of the checked entries,
// a box without checked entries doesn't filter. Skills above maxSkillId don't fit in the property and aren't listed.
class SkillPickerDialog : public QDialog
{
    Q_OBJECT

public:
    SkillPickerDialog(int currentSkillId, int maxSkillId, QWidget *parent = 0);

    int selectedSkillId() const; // -1 if none

    // what the widgets do, also used by the tests
    bool selectSkill(int skillId); // false if the skill isn't listed or is hidden by the filters
    void setClassChecked(int classCode, bool isChecked); // -1: skills without a class
    void setAllClassesChecked(bool isChecked);
    bool setKindChecked(const QByteArray &kind, bool isChecked);
    bool setElementChecked(const QByteArray &element, bool isChecked);
    void setAreaDamageOnly(bool isOnly);
    void setItemSkillsOnly(bool isOnly);
    void setUsedOnItemsOnly(bool isOnly);
    void setSearchText(const QString &text);
    QTreeWidget *skillsTree() const { return _tree; }
    int visibleCount() const;

    static QString skillImagePath(const SkillTxt *skill); // empty if the picture is missing
    static QString kindName(const QByteArray &kind);
    static QString elementName(const QByteArray &element);
    static QString className(int classCode);

private slots:
    void applyFilter();
    void allClassesToggled(bool isChecked);
    void classToggled();
    void currentSkillChanged();

private:
    QLineEdit *_searchLineEdit;
    QCheckBox *_allClassesCheckBox, *_areaCheckBox, *_itemSkillCheckBox, *_usedOnItemsCheckBox;
    QList<QCheckBox *> _classCheckBoxes, _kindCheckBoxes, _elementCheckBoxes;
    QTreeWidget *_tree;
    QLabel *_imageLabel, *_nameLabel, *_infoLabel, *_descriptionLabel, *_itemsLabel, *_countLabel, *_limitLabel;
    QDialogButtonBox *_buttonBox;
    bool _isUpdatingClasses;

    const SkillTxt *currentSkill() const;
};

#endif // SKILLPICKERDIALOG_H
