#include "skillpickerdialog.h"
#include "itemeditorui.h"
#include "itemdatabase.h"
#include "resourcepathmanager.hpp"
#include "enums.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFile>
#include <QGridLayout>
#include <QGroupBox>
#include <QHash>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPixmap>
#include <QPushButton>
#include <QSet>
#include <QSplitter>
#include <QTreeWidget>
#include <QVBoxLayout>

using namespace ItemEditorUi;


namespace
{
const int kClassesCount = 7;
const char *const kKinds[] = { "spell", "attack", "projectile", "melee spell", "buff", "debuff", "curse", "aura", "summon", "passive", "upgrade", "proficiency",
                               "warp", "trap", "totem", "stance", "morph", "other" };
const char *const kElements[] = { "physical", "fire", "cold", "lightning", "poison", "magic" };

// a row of the skill list; its picture is loaded when the row is first painted
class SkillTreeItem : public NumericTreeItem
{
public:
    SkillTreeItem(const SkillTxt *skill, const QStringList &texts) : NumericTreeItem(texts), _skill(skill) {}

    const SkillTxt *skill() const { return _skill; }

    virtual QVariant data(int column, int role) const
    {
        if (column == 0 && role == Qt::DecorationRole)
        {
            QString path = SkillPickerDialog::skillImagePath(_skill);
            if (path.isEmpty())
                return QVariant();
            static QHash<QString, QIcon> icons; // kept for the next dialogs
            QHash<QString, QIcon>::const_iterator it = icons.constFind(path);
            if (it == icons.constEnd())
                it = icons.insert(path, QIcon(QPixmap(path)));
            return it.value();
        }
        return NumericTreeItem::data(column, role);
    }

private:
    const SkillTxt *_skill;
};

QString joinedNames(const QList<QByteArray> &values, QString (*name)(const QByteArray &))
{
    QStringList names;
    foreach (const QByteArray &value, values)
        names << name(value);
    return names.join(QLatin1String(", "));
}

QString damageText(const SkillTxt *skill)
{
    QString text = joinedNames(skill->elements, SkillPickerDialog::elementName);
    if (skill->isAreaDamage)
        text = SkillPickerDialog::tr("%1 (area)", "damage types of an area damage skill").arg(text.isEmpty() ? SkillPickerDialog::tr("damage") : text);
    return text;
}
} // namespace


SkillPickerDialog::SkillPickerDialog(int currentSkillId, int maxSkillId, QWidget *parent) : QDialog(parent), _isUpdatingClasses(false)
{
    setWindowTitle(tr("Choose skill"));
    const QList<SkillTxt *> &skills = *ItemDataBase::SkillsTxt();

    // filters
    _searchLineEdit = new QLineEdit(this);
    _searchLineEdit->setPlaceholderText(tr("Search by name, ID or description"));

    QGroupBox *classBox = new QGroupBox(tr("Class"), this);
    QGridLayout *classLayout = new QGridLayout(classBox);
    _allClassesCheckBox = new QCheckBox(tr("All classes"), classBox);
    _allClassesCheckBox->setChecked(true);
    classLayout->addWidget(_allClassesCheckBox, 0, 0, 1, 2);
    for (int i = 0; i <= kClassesCount; ++i)
    {
        int classCode = i < kClassesCount ? i : -1;
        QCheckBox *checkBox = new QCheckBox(className(classCode), classBox);
        checkBox->setProperty("classCode", classCode);
        checkBox->setChecked(true);
        if (classCode < 0)
            checkBox->setToolTip(tr("Skills without a class: the item skills (chance to cast and charges on items) and monster skills"));
        classLayout->addWidget(checkBox, 1 + i / 2, i % 2);
        _classCheckBoxes << checkBox;
        connect(checkBox, SIGNAL(toggled(bool)), SLOT(classToggled()));
    }
    connect(_allClassesCheckBox, SIGNAL(toggled(bool)), SLOT(allClassesToggled(bool)));

    QHash<QByteArray, int> kindCounts, elementCounts;
    int areaCount = 0, itemSkillCount = 0, usedCount = 0;
    foreach (const SkillTxt *skill, skills)
    {
        if (skill->id > maxSkillId)
            continue;
        foreach (const QByteArray &kind, skill->kinds)
            ++kindCounts[kind];
        foreach (const QByteArray &element, skill->elements)
            ++elementCounts[element];
        areaCount += skill->isAreaDamage;
        itemSkillCount += skill->isItemSkill;
        usedCount += skill->itemCount > 0;
    }

    QGroupBox *kindBox = new QGroupBox(tr("Kind"), this);
    kindBox->setToolTip(tr("The word the game puts before the skill's description (spell, attack, buff...), plus auras, curses and summons from the game data"));
    QGridLayout *kindLayout = new QGridLayout(kindBox);
    for (size_t i = 0; i < sizeof(kKinds) / sizeof(kKinds[0]); ++i)
    {
        QByteArray kind(kKinds[i]);
        if (!kindCounts.value(kind))
            continue;
        QCheckBox *checkBox = new QCheckBox(QString("%1 (%2)").arg(kindName(kind)).arg(kindCounts.value(kind)), kindBox);
        checkBox->setProperty("kind", kind);
        kindLayout->addWidget(checkBox, _kindCheckBoxes.size() / 2, _kindCheckBoxes.size() % 2);
        _kindCheckBoxes << checkBox;
        connect(checkBox, SIGNAL(toggled(bool)), SLOT(applyFilter()));
    }

    QGroupBox *damageBox = new QGroupBox(tr("Damage"), this);
    QGridLayout *damageLayout = new QGridLayout(damageBox);
    for (size_t i = 0; i < sizeof(kElements) / sizeof(kElements[0]); ++i)
    {
        QByteArray element(kElements[i]);
        QCheckBox *checkBox = new QCheckBox(QString("%1 (%2)").arg(elementName(element)).arg(elementCounts.value(element)), damageBox);
        checkBox->setProperty("element", element);
        damageLayout->addWidget(checkBox, _elementCheckBoxes.size() / 2, _elementCheckBoxes.size() % 2);
        _elementCheckBoxes << checkBox;
        connect(checkBox, SIGNAL(toggled(bool)), SLOT(applyFilter()));
    }
    _areaCheckBox = new QCheckBox(tr("Area damage, AoE (%1)").arg(areaCount), damageBox);
    _areaCheckBox->setToolTip(tr("Skills that do damage and hit an area: a Radius line in the tooltip, an exploding missile, or a description like "
                                 "\"nova\", \"all nearby enemies\", \"explodes\". A radius alone isn't enough, buffs and curses have one too."));
    damageLayout->addWidget(_areaCheckBox, 3, 0, 1, 2);
    connect(_areaCheckBox, SIGNAL(toggled(bool)), SLOT(applyFilter()));

    QGroupBox *otherBox = new QGroupBox(tr("Other"), this);
    QVBoxLayout *otherLayout = new QVBoxLayout(otherBox);
    _itemSkillCheckBox = new QCheckBox(tr("Item skills (%1)").arg(itemSkillCount), otherBox);
    _itemSkillCheckBox->setToolTip(tr("Skills whose tooltip says \"item granted skill\""));
    _usedOnItemsCheckBox = new QCheckBox(tr("Used on game items (%1)").arg(usedCount), otherBox);
    _usedOnItemsCheckBox->setToolTip(tr("Skills that uniques, set items, runewords or affixes of the game cast or give charges of"));
    otherLayout->addWidget(_itemSkillCheckBox);
    otherLayout->addWidget(_usedOnItemsCheckBox);
    connect(_itemSkillCheckBox, SIGNAL(toggled(bool)), SLOT(applyFilter()));
    connect(_usedOnItemsCheckBox, SIGNAL(toggled(bool)), SLOT(applyFilter()));

    QWidget *filterWidget = new QWidget(this);
    QVBoxLayout *filterLayout = new QVBoxLayout(filterWidget);
    filterLayout->setContentsMargins(0, 0, 0, 0);
    filterLayout->addWidget(_searchLineEdit);
    filterLayout->addWidget(classBox);
    filterLayout->addWidget(kindBox);
    filterLayout->addWidget(damageBox);
    filterLayout->addWidget(otherBox);
    filterLayout->addStretch();

    // skills
    _tree = createTree(QStringList() << tr("Skill") << tr("ID") << tr("Class") << tr("Kind") << tr("Damage") << tr("On items"), this);
    _tree->setIconSize(QSize(32, 32));
    _tree->setSortingEnabled(false);
    int hiddenByLimit = 0;
    foreach (const SkillTxt *skill, skills)
    {
        if (skill->id > maxSkillId)
        {
            ++hiddenByLimit;
            continue;
        }
        SkillTreeItem *treeItem = new SkillTreeItem(skill, QStringList() << skill->name << QString::number(skill->id) << className(skill->classCode)
                                                                         << joinedNames(skill->kinds, kindName) << damageText(skill)
                                                                         << (skill->itemCount ? QString::number(skill->itemCount) : QString()));
        treeItem->setData(0, Qt::UserRole, skill->id);
        _tree->addTopLevelItem(treeItem);
    }
    _tree->setSortingEnabled(true);
    _tree->sortByColumn(0, Qt::AscendingOrder);
    fitColumns(_tree);
    _countLabel = new QLabel(this);
    _limitLabel = new QLabel(this);
    _limitLabel->setWordWrap(true);
    if (hiddenByLimit)
        _limitLabel->setText(tr("%n skill(s) with an ID above %1 are not listed: this property can't save them.", 0, hiddenByLimit).arg(maxSkillId));
    _limitLabel->setVisible(hiddenByLimit > 0);

    QWidget *listWidget = new QWidget(this);
    QVBoxLayout *listLayout = new QVBoxLayout(listWidget);
    listLayout->setContentsMargins(0, 0, 0, 0);
    listLayout->addWidget(_tree, 1);
    listLayout->addWidget(_countLabel);
    listLayout->addWidget(_limitLabel);

    // the selected skill
    _imageLabel = new QLabel(this);
    _imageLabel->setAlignment(Qt::AlignCenter);
    _imageLabel->setFixedSize(2 * 48 + 8, 2 * 48 + 8);
    _imageLabel->setStyleSheet("background-color: black");
    _nameLabel = new QLabel(this);
    QFont nameFont = _nameLabel->font();
    nameFont.setBold(true);
    nameFont.setPointSize(nameFont.pointSize() + 2);
    _nameLabel->setFont(nameFont);
    _nameLabel->setWordWrap(true);
    _infoLabel = new QLabel(this);
    _infoLabel->setWordWrap(true);
    _descriptionLabel = new QLabel(this);
    _descriptionLabel->setWordWrap(true);
    _itemsLabel = new QLabel(this);
    _itemsLabel->setWordWrap(true);
    QWidget *detailsWidget = new QWidget(this);
    QVBoxLayout *detailsLayout = new QVBoxLayout(detailsWidget);
    detailsLayout->setContentsMargins(0, 0, 0, 0);
    detailsLayout->addWidget(_imageLabel, 0, Qt::AlignHCenter);
    detailsLayout->addWidget(_nameLabel);
    detailsLayout->addWidget(_infoLabel);
    detailsLayout->addWidget(_descriptionLabel);
    detailsLayout->addWidget(_itemsLabel);
    detailsLayout->addStretch();

    QSplitter *splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setChildrenCollapsible(false);
    splitter->addWidget(filterWidget);
    splitter->addWidget(listWidget);
    splitter->addWidget(detailsWidget);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 3);
    splitter->setStretchFactor(2, 1);

    _buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, Qt::Horizontal, this);
    connect(_buttonBox, SIGNAL(accepted()), SLOT(accept()));
    connect(_buttonBox, SIGNAL(rejected()), SLOT(reject()));

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addWidget(splitter, 1);
    layout->addWidget(_buttonBox);

    connect(_searchLineEdit, SIGNAL(textChanged(const QString &)), SLOT(applyFilter()));
    connect(_tree, SIGNAL(currentItemChanged(QTreeWidgetItem *, QTreeWidgetItem *)), SLOT(currentSkillChanged()));
    connect(_tree, SIGNAL(itemDoubleClicked(QTreeWidgetItem *, int)), SLOT(accept()));

    resizeToScreen(this, 1250, 760);
    applyFilter();
    if (!selectSkill(currentSkillId) && _tree->topLevelItemCount())
        _tree->setCurrentItem(_tree->topLevelItem(0));
    currentSkillChanged();
    _searchLineEdit->setFocus();
}

const SkillTxt *SkillPickerDialog::currentSkill() const
{
    QTreeWidgetItem *item = visibleCurrentItem(_tree);
    return item ? static_cast<SkillTreeItem *>(item)->skill() : 0;
}

int SkillPickerDialog::selectedSkillId() const
{
    const SkillTxt *skill = currentSkill();
    return skill ? skill->id : -1;
}

bool SkillPickerDialog::selectSkill(int skillId)
{
    for (int i = 0; i < _tree->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem *item = _tree->topLevelItem(i);
        if (item->data(0, Qt::UserRole).toInt() == skillId && !item->isHidden())
        {
            _tree->setCurrentItem(item);
            _tree->scrollToItem(item);
            return true;
        }
    }
    return false;
}

void SkillPickerDialog::setClassChecked(int classCode, bool isChecked)
{
    foreach (QCheckBox *checkBox, _classCheckBoxes)
        if (checkBox->property("classCode").toInt() == classCode)
            checkBox->setChecked(isChecked);
}

void SkillPickerDialog::setAllClassesChecked(bool isChecked)
{
    _allClassesCheckBox->setChecked(isChecked);
    allClassesToggled(isChecked); // also when it was already in that state
}

bool SkillPickerDialog::setKindChecked(const QByteArray &kind, bool isChecked)
{
    foreach (QCheckBox *checkBox, _kindCheckBoxes)
        if (checkBox->property("kind").toByteArray() == kind)
        {
            checkBox->setChecked(isChecked);
            return true;
        }
    return false;
}

bool SkillPickerDialog::setElementChecked(const QByteArray &element, bool isChecked)
{
    foreach (QCheckBox *checkBox, _elementCheckBoxes)
        if (checkBox->property("element").toByteArray() == element)
        {
            checkBox->setChecked(isChecked);
            return true;
        }
    return false;
}

void SkillPickerDialog::setAreaDamageOnly(bool isOnly)
{
    _areaCheckBox->setChecked(isOnly);
}

void SkillPickerDialog::setItemSkillsOnly(bool isOnly)
{
    _itemSkillCheckBox->setChecked(isOnly);
}

void SkillPickerDialog::setUsedOnItemsOnly(bool isOnly)
{
    _usedOnItemsCheckBox->setChecked(isOnly);
}

void SkillPickerDialog::setSearchText(const QString &text)
{
    _searchLineEdit->setText(text);
}

int SkillPickerDialog::visibleCount() const
{
    int count = 0;
    for (int i = 0; i < _tree->topLevelItemCount(); ++i)
        count += !_tree->topLevelItem(i)->isHidden();
    return count;
}

void SkillPickerDialog::allClassesToggled(bool isChecked)
{
    if (_isUpdatingClasses)
        return;
    _isUpdatingClasses = true;
    foreach (QCheckBox *checkBox, _classCheckBoxes)
        checkBox->setChecked(isChecked);
    _isUpdatingClasses = false;
    applyFilter();
}

void SkillPickerDialog::classToggled()
{
    if (_isUpdatingClasses)
        return;
    bool isAll = true;
    foreach (QCheckBox *checkBox, _classCheckBoxes)
        isAll = isAll && checkBox->isChecked();
    _isUpdatingClasses = true;
    _allClassesCheckBox->setChecked(isAll);
    _isUpdatingClasses = false;
    applyFilter();
}

void SkillPickerDialog::applyFilter()
{
    QSet<int> classes;
    foreach (QCheckBox *checkBox, _classCheckBoxes)
        if (checkBox->isChecked())
            classes << checkBox->property("classCode").toInt();
    QList<QByteArray> kinds, elements;
    foreach (QCheckBox *checkBox, _kindCheckBoxes)
        if (checkBox->isChecked())
            kinds << checkBox->property("kind").toByteArray();
    foreach (QCheckBox *checkBox, _elementCheckBoxes)
        if (checkBox->isChecked())
            elements << checkBox->property("element").toByteArray();
    QString pattern = _searchLineEdit->text().trimmed();
    bool isNumber;
    int patternId = pattern.toInt(&isNumber);

    int visible = 0;
    for (int i = 0; i < _tree->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem *item = _tree->topLevelItem(i);
        const SkillTxt *skill = static_cast<SkillTreeItem *>(item)->skill();
        bool isShown = classes.contains(skill->classCode >= 0 && skill->classCode < kClassesCount ? skill->classCode : -1);
        if (isShown && !kinds.isEmpty())
        {
            isShown = false;
            foreach (const QByteArray &kind, kinds)
                isShown = isShown || skill->kinds.contains(kind);
        }
        if (isShown && !elements.isEmpty())
        {
            isShown = false;
            foreach (const QByteArray &element, elements)
                isShown = isShown || skill->elements.contains(element);
        }
        isShown = isShown && (!_areaCheckBox->isChecked() || skill->isAreaDamage);
        isShown = isShown && (!_itemSkillCheckBox->isChecked() || skill->isItemSkill);
        isShown = isShown && (!_usedOnItemsCheckBox->isChecked() || skill->itemCount > 0);
        if (isShown && !pattern.isEmpty())
            isShown = skill->name.contains(pattern, Qt::CaseInsensitive) || skill->description.contains(pattern, Qt::CaseInsensitive) || (isNumber && skill->id == patternId);
        item->setHidden(!isShown);
        visible += isShown;
    }
    _countLabel->setText(tr("%1 of %2 skills").arg(visible).arg(_tree->topLevelItemCount()));
    if (!visibleCurrentItem(_tree))
        for (int i = 0; i < _tree->topLevelItemCount(); ++i)
            if (!_tree->topLevelItem(i)->isHidden())
            {
                _tree->setCurrentItem(_tree->topLevelItem(i));
                break;
            }
    currentSkillChanged();
}

void SkillPickerDialog::currentSkillChanged()
{
    const SkillTxt *skill = currentSkill();
    _buttonBox->button(QDialogButtonBox::Ok)->setEnabled(skill != 0);
    if (!skill)
    {
        _imageLabel->clear();
        _nameLabel->setText(tr("No skill matches the filters."));
        _infoLabel->clear();
        _descriptionLabel->clear();
        _itemsLabel->clear();
        return;
    }
    showPicture(_imageLabel, skillImagePath(skill));
    _nameLabel->setText(skill->name);
    QStringList info;
    info << tr("ID %1, %2").arg(skill->id).arg(className(skill->classCode)) + (skill->isItemSkill ? tr(", item skill") : QString());
    info << tr("Kind: %1").arg(joinedNames(skill->kinds, kindName));
    QString damage = damageText(skill);
    info << tr("Damage: %1").arg(damage.isEmpty() ? tr("none found in the game data") : damage);
    info << tr("Required level %1, maximum level %2").arg(skill->requiredLevel).arg(skill->maxLevel);
    _infoLabel->setText(info.join(QLatin1String("\n")));
    _descriptionLabel->setText(skill->description);
    _itemsLabel->setText(skill->itemCount ? tr("On game items: %1 time(s)", 0, skill->itemCount).arg(skill->itemCount)
                                            + (skill->itemExamples.isEmpty() ? QString() : tr(", e.g. %1").arg(QString(skill->itemExamples).replace(QLatin1String("; "), QLatin1String(", "))))
                                          : tr("Not used on game items."));
}

QString SkillPickerDialog::skillImagePath(const SkillTxt *skill)
{
    if (!skill)
        return QString();
    QString path;
    if (skill->classCode >= 0 && skill->classCode < kClassesCount)
    {
        path = ResourcePathManager::pathForSkillImage(skill->classCode, skill->icon);
        if (!QFile::exists(path)) // the class pictures are the first of each pair of frames (even numbers)
            path = ResourcePathManager::pathForSkillImage(skill->classCode, skill->icon - 1);
    }
    else
        path = ResourcePathManager::pathForImagePath(QString("skills/shared/%1.png").arg(skill->icon));
    return QFile::exists(path) ? path : QString();
}

QString SkillPickerDialog::className(int classCode)
{
    QStringList classes = Enums::ClassName::classes();
    return classCode >= 0 && classCode < classes.size() ? classes.at(classCode) : tr("No class");
}

QString SkillPickerDialog::kindName(const QByteArray &kind)
{
    if (kind == "spell")       return tr("Spell");
    if (kind == "attack")      return tr("Attack");
    if (kind == "projectile")  return tr("Projectile");
    if (kind == "melee spell") return tr("Melee spell");
    if (kind == "buff")        return tr("Buff");
    if (kind == "debuff")      return tr("Debuff");
    if (kind == "curse")       return tr("Curse");
    if (kind == "aura")        return tr("Aura");
    if (kind == "summon")      return tr("Summon");
    if (kind == "passive")     return tr("Passive");
    if (kind == "upgrade")     return tr("Upgrade");
    if (kind == "proficiency") return tr("Proficiency");
    if (kind == "warp")        return tr("Warp");
    if (kind == "trap")        return tr("Trap");
    if (kind == "totem")       return tr("Totem");
    if (kind == "stance")      return tr("Stance");
    if (kind == "morph")       return tr("Morph");
    if (kind == "other")       return tr("Other");
    return QString::fromLatin1(kind);
}

QString SkillPickerDialog::elementName(const QByteArray &element)
{
    if (element == "physical")  return tr("Physical");
    if (element == "fire")      return tr("Fire");
    if (element == "cold")      return tr("Cold");
    if (element == "lightning") return tr("Lightning");
    if (element == "poison")    return tr("Poison");
    if (element == "magic")     return tr("Magic");
    return QString::fromLatin1(element);
}
