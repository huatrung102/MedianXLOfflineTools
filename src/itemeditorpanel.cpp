#include "itemeditorpanel.h"
#include "itemeditorui.h"
#include "skillpickerdialog.h"
#include "itemdatabase.h"
#include "itemparser.h"
#include "propertiesviewerwidget.h"
#include "characterinfo.hpp"
#include "colorsmanager.h"
#include "helpers.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSet>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardItemModel>
#include <QTabBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <climits>

using namespace ItemEditorUi;


namespace
{
const int kValueFields = 3;
const int kThrowMinDamage = 159, kThrowMaxDamage = 160;
const int kDefaultCharges = 5;

void setError(QString *error, const QString &message)
{
    if (error && error->isEmpty())
        *error = message;
}

int clampToInt(qint64 value)
{
    return static_cast<int>(qBound(static_cast<qint64>(INT_MIN), value, static_cast<qint64>(INT_MAX)));
}

bool isRareLike(int quality)
{
    return quality == Enums::ItemQuality::Rare || quality == Enums::ItemQuality::Crafted || quality == Enums::ItemQuality::Honorific;
}

QString qualityName(int quality)
{
    using namespace Enums;
    switch (quality)
    {
    case ItemQuality::LowQuality:  return ItemEditorPanel::tr("Low quality");
    case ItemQuality::Normal:      return ItemEditorPanel::tr("Normal");
    case ItemQuality::HighQuality: return ItemEditorPanel::tr("Superior");
    case ItemQuality::Magic:       return ItemEditorPanel::tr("Magic");
    case ItemQuality::Set:         return ItemEditorPanel::tr("Set");
    case ItemQuality::Rare:        return ItemEditorPanel::tr("Rare");
    case ItemQuality::Unique:      return ItemEditorPanel::tr("Unique");
    case ItemQuality::Crafted:     return ItemEditorPanel::tr("Crafted");
    case ItemQuality::Honorific:   return ItemEditorPanel::tr("Honorific");
    default:                       return QString::number(quality);
    }
}

void setComboItemEnabled(QComboBox *comboBox, int index, bool isEnabled)
{
    if (QStandardItemModel *model = qobject_cast<QStandardItemModel *>(comboBox->model()))
        if (QStandardItem *item = model->item(index))
            item->setEnabled(isEnabled);
}

bool isOutsideRanges(const ItemStat &stat, const StatRanges &ranges)
{
    for (int i = 0; i < stat.values.size(); ++i)
    {
        StatRange range;
        if (ItemEditor::statRange(ranges, stat, i, &range) && (stat.values.at(i) < qMin(range.worst, range.best) || stat.values.at(i) > qMax(range.worst, range.best)))
            return true;
    }
    return false;
}

QString statValuesText(const ItemStat &stat)
{
    if (stat.id == Enums::ItemProperties::ChargedSkill)
        return ItemEditorPanel::tr("%n charge(s)", 0, (stat.values.value(0) >> 8) & 255);
    return valuesText(stat);
}

QString characterName()
{
    QString name = CharacterInfo::instance().basicInfo.originalName;
    for (int i = 0; i < ColorsManager::colorCodes().size(); ++i)
        name.remove(ColorsManager::unicodeColorHeader() + ColorsManager::colorCodes().at(i));
    return name.left(15);
}
} // namespace


// StatValuesEditor

StatValuesEditor::StatValuesEditor(QWidget *parent) : QWidget(parent), _statId(-1), _paramKind(NoParam), _hasCharges(false), _isSetting(false)
{
    _titleLabel = new QLabel(this);
    QFont boldFont = _titleLabel->font();
    boldFont.setBold(true);
    _titleLabel->setFont(boldFont);

    QGridLayout *grid = new QGridLayout;
    _paramLabel = new QLabel(tr("Parameter:"), this);
    _paramSpinBox = new QSpinBox(this);
    _skillLabel = new QLabel(tr("Skill ID:"), this);
    _skillSpinBox = new QSpinBox(this);
    _skillPickButton = new QPushButton(tr("Choose..."), this);
    _skillPickButton->setAutoDefault(false);
    _skillPickButton->setToolTip(tr("Find the skill by class, kind, damage or name, with pictures"));
    _skillNameLabel = new QLabel(this);
    _levelLabel = new QLabel(tr("Skill level:"), this);
    _levelSpinBox = new QSpinBox(this);
    _levelSpinBox->setRange(1, 63);
    _classLabel = new QLabel(tr("Class:"), this);
    _classComboBox = new QComboBox(this);
    _classComboBox->addItems(Enums::ClassName::classes());
    _chargesLabel = new QLabel(tr("Charges:"), this);
    _chargesSpinBox = new QSpinBox(this);
    _chargesSpinBox->setRange(1, 255);
    _chargesMaxButton = new QPushButton(tr("Max"), this);
    _chargesMaxButton->setAutoDefault(false);

    grid->addWidget(_paramLabel, 0, 0);
    grid->addWidget(_paramSpinBox, 0, 1);
    grid->addWidget(_skillLabel, 1, 0);
    grid->addWidget(_skillSpinBox, 1, 1);
    grid->addWidget(_skillPickButton, 1, 2);
    grid->addWidget(_skillNameLabel, 1, 3);
    grid->addWidget(_levelLabel, 2, 0);
    grid->addWidget(_levelSpinBox, 2, 1);
    grid->addWidget(_classLabel, 3, 0);
    grid->addWidget(_classComboBox, 3, 1);
    grid->addWidget(_chargesLabel, 4, 0);
    grid->addWidget(_chargesSpinBox, 4, 1);
    grid->addWidget(_chargesMaxButton, 4, 2);
    for (int i = 0; i < kValueFields; ++i)
    {
        QLabel *label = new QLabel(this), *rangeLabel = new QLabel(this);
        QSpinBox *spinBox = new QSpinBox(this);
        QPushButton *maxButton = new QPushButton(tr("Max"), this);
        maxButton->setAutoDefault(false); // Enter still means OK
        grid->addWidget(label, 5 + i, 0);
        grid->addWidget(spinBox, 5 + i, 1);
        grid->addWidget(maxButton, 5 + i, 2);
        grid->addWidget(rangeLabel, 5 + i, 3);
        _valueLabels << label;
        _valueSpinBoxes << spinBox;
        _rangeLabels << rangeLabel;
        _maxButtons << maxButton;
        connect(spinBox, SIGNAL(valueChanged(int)), SLOT(valuesChanged()));
        connect(maxButton, SIGNAL(clicked()), SLOT(maxButtonClicked()));
    }
    grid->setColumnStretch(3, 1);
    _outsideRangeCheckBox = new QCheckBox(tr("Allow values outside the range"), this);
    _outsideRangeCheckBox->setToolTip(tr("Without it the values stay in the range the property can roll on this item"));
    _descriptionLabel = new QLabel(this);
    _descriptionLabel->setWordWrap(true);

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(_titleLabel);
    layout->addLayout(grid);
    layout->addWidget(_outsideRangeCheckBox);
    layout->addWidget(_descriptionLabel);
    layout->addStretch();

    connect(_paramSpinBox, SIGNAL(valueChanged(int)), SLOT(valuesChanged()));
    connect(_skillSpinBox, SIGNAL(valueChanged(int)), SLOT(valuesChanged()));
    connect(_levelSpinBox, SIGNAL(valueChanged(int)), SLOT(valuesChanged()));
    connect(_chargesSpinBox, SIGNAL(valueChanged(int)), SLOT(valuesChanged()));
    connect(_classComboBox, SIGNAL(currentIndexChanged(int)), SLOT(valuesChanged()));
    connect(_chargesMaxButton, SIGNAL(clicked()), SLOT(maxButtonClicked()));
    connect(_skillPickButton, SIGNAL(clicked()), SLOT(chooseSkill()));
    connect(_outsideRangeCheckBox, SIGNAL(toggled(bool)), SLOT(outsideRangeToggled()));

    clearStat();
}

void StatValuesEditor::setStat(const ItemStat &stat, const StatRanges &ranges, bool canChangeParam, bool allowsOutsideRange)
{
    _isSetting = true;
    _ranges = ranges;
    _originalStat = stat;
    setupForStat(stat.id, stat.param, !canChangeParam);
    _outsideRangeCheckBox->setChecked(allowsOutsideRange);
    setValues(stat);
    applyLimits();
    _paramSpinBox->setEnabled(canChangeParam);
    _skillSpinBox->setEnabled(canChangeParam);
    _skillPickButton->setEnabled(canChangeParam && !ItemDataBase::SkillsTxt()->isEmpty());
    _levelSpinBox->setEnabled(canChangeParam);
    _classComboBox->setEnabled(canChangeParam);
    _isSetting = false;
    updateTexts();
    if (this->stat() != stat) // limited to the range
        emit statChanged();
}

void StatValuesEditor::clearStat()
{
    _isSetting = true;
    _originalStat = ItemStat();
    setupForStat(-1);
    _isSetting = false;
    updateTexts();
}

void StatValuesEditor::setupForStat(int statId, quint32 param, bool keepsParam)
{
    using namespace Enums;
    _statId = ItemEditor::isSavableStat(statId) ? statId : -1;
    ItemPropertyTxt *txt = _statId >= 0 ? ItemDataBase::Properties()->value(_statId) : 0;
    _paramKind = NoParam;
    _hasCharges = _statId == ItemProperties::ChargedSkill;
    if (txt && txt->paramBits)
    {
        if (_statId == ItemProperties::ChargedSkill || ItemDataBase::isCtcProperty(_statId))
            _paramKind = SkillLevelParam;
        else if (_statId == ItemProperties::Oskill || _statId == ItemProperties::ClassOnlySkill || txt->stat == "item_aura" || txt->descFunc == 33 || txt->descFunc == 37)
            _paramKind = SkillParam;
        else if (_statId == ItemProperties::ClassSkills)
            _paramKind = ClassParam;
        else
            _paramKind = PlainParam;
    }
    _titleLabel->setText(txt ? QString("%1 %2").arg(_statId).arg(ItemEditor::statName(_statId)) : tr("Select a property in the list to change its values."));

    quint32 maxParam = _statId >= 0 ? ItemEditor::maxStatParam(_statId) : 0;
    int maxSkill = _paramKind == SkillLevelParam ? static_cast<int>(maxParam >> 6) : static_cast<int>(qMin(maxParam, static_cast<quint32>(INT_MAX)));
    maxSkill = qMax(0, qMin(ItemDataBase::Skills()->size() - 1, maxSkill));
    // a fixed param that the skill or class fields can't show stays a plain number, so it comes back unchanged
    quint32 skill = _paramKind == SkillLevelParam ? param >> 6 : param;
    if (keepsParam && (((_paramKind == SkillParam || _paramKind == SkillLevelParam) && skill > static_cast<quint32>(maxSkill))
                       || (_paramKind == SkillLevelParam && (param & 63) < 1)
                       || (_paramKind == ClassParam && param >= static_cast<quint32>(_classComboBox->count()))))
        _paramKind = PlainParam;
    _paramSpinBox->setRange(0, static_cast<int>(qMin(maxParam, static_cast<quint32>(INT_MAX))));
    _skillSpinBox->setRange(0, maxSkill);

    _paramLabel->setVisible(_paramKind == PlainParam);
    _paramSpinBox->setVisible(_paramKind == PlainParam);
    bool hasSkill = _paramKind == SkillParam || _paramKind == SkillLevelParam;
    _skillLabel->setVisible(hasSkill);
    _skillSpinBox->setVisible(hasSkill);
    _skillPickButton->setVisible(hasSkill);
    _skillNameLabel->setVisible(hasSkill);
    _levelLabel->setVisible(_paramKind == SkillLevelParam);
    _levelSpinBox->setVisible(_paramKind == SkillLevelParam);
    _classLabel->setVisible(_paramKind == ClassParam);
    _classComboBox->setVisible(_paramKind == ClassParam);
    _chargesLabel->setVisible(_hasCharges);
    _chargesSpinBox->setVisible(_hasCharges);
    _chargesMaxButton->setVisible(_hasCharges);
    _outsideRangeCheckBox->setVisible(_statId >= 0);
    _descriptionLabel->setVisible(_statId >= 0);

    QList<int> group = txt ? ItemEditor::statGroup(_statId) : QList<int>();
    for (int i = 0; i < kValueFields; ++i)
    {
        bool isVisible = i < group.size() && !_hasCharges;
        _valueLabels.at(i)->setVisible(isVisible);
        _valueSpinBoxes.at(i)->setVisible(isVisible);
        _maxButtons.at(i)->setVisible(isVisible);
        _rangeLabels.at(i)->setVisible(isVisible);
        if (isVisible)
        {
            int memberId = group.at(i);
            _valueLabels.at(i)->setText(group.size() > 1 ? ItemEditor::statName(memberId) + ':' : tr("Value:"));
            _valueSpinBoxes.at(i)->setRange(clampToInt(ItemEditor::minStatValue(memberId)), clampToInt(ItemEditor::maxStatValue(memberId)));
        }
    }
}

void StatValuesEditor::setValues(const ItemStat &stat)
{
    switch (_paramKind)
    {
    case PlainParam:
        _paramSpinBox->setValue(static_cast<int>(stat.param));
        break;
    case SkillParam:
        _skillSpinBox->setValue(static_cast<int>(stat.param));
        break;
    case SkillLevelParam:
        _skillSpinBox->setValue(static_cast<int>(stat.param >> 6));
        _levelSpinBox->setValue(static_cast<int>(stat.param & 63));
        break;
    case ClassParam:
        _classComboBox->setCurrentIndex(static_cast<int>(stat.param));
        break;
    default:
        break;
    }
    if (_hasCharges)
        _chargesSpinBox->setValue((stat.values.value(0) >> 8) & 255);
    else
        for (int i = 0; i < kValueFields && i < stat.values.size(); ++i)
            _valueSpinBoxes.at(i)->setValue(stat.values.at(i));
}

ItemStat StatValuesEditor::stat() const
{
    ItemStat result;
    result.id = _statId;
    switch (_paramKind)
    {
    case PlainParam:
        result.param = static_cast<quint32>(_paramSpinBox->value());
        break;
    case SkillParam:
        result.param = static_cast<quint32>(_skillSpinBox->value());
        break;
    case SkillLevelParam:
        result.param = (static_cast<quint32>(_skillSpinBox->value()) << 6) | static_cast<quint32>(_levelSpinBox->value());
        break;
    case ClassParam:
        result.param = static_cast<quint32>(_classComboBox->currentIndex());
        break;
    default:
        break;
    }
    if (_statId < 0)
        return result;
    if (_hasCharges)
    {
        int originalValue = _originalStat.values.value(0), charges = _chargesSpinBox->value();
        bool isOriginalMaximum = _originalStat.id == _statId && _originalStat.param == result.param && ((originalValue >> 8) & 255) == charges;
        result.values << (isOriginalMaximum ? originalValue : (charges << 8) | charges); // max charges << 8 + current charges, full after a change
    }
    else
        for (int i = 0; i < kValueFields && i < ItemEditor::statGroup(_statId).size(); ++i)
            result.values << _valueSpinBoxes.at(i)->value();
    return result;
}

bool StatValuesEditor::allowsOutsideRange() const
{
    return _outsideRangeCheckBox->isChecked();
}

bool StatValuesEditor::isValid(QString *error) const
{
    if (_statId < 0)
    {
        setError(error, tr("No property is selected."));
        return false;
    }
    return ItemEditor::isStatValid(stat(), error);
}

void StatValuesEditor::applyLimits()
{
    if (_statId < 0)
        return;
    bool wasSetting = _isSetting;
    _isSetting = true;
    ItemStat current = stat();
    bool isRestricted = !_outsideRangeCheckBox->isChecked();
    QList<int> group = ItemEditor::statGroup(_statId);
    for (int i = 0; i < group.size() && i < kValueFields && !_hasCharges; ++i)
    {
        int minValue = clampToInt(ItemEditor::minStatValue(group.at(i))), maxValue = clampToInt(ItemEditor::maxStatValue(group.at(i)));
        StatRange range;
        if (isRestricted && ItemEditor::statRange(_ranges, current, i, &range))
        {
            minValue = qMax(minValue, clampToInt(qMin(range.worst, range.best)));
            maxValue = qMin(maxValue, clampToInt(qMax(range.worst, range.best)));
        }
        _valueSpinBoxes.at(i)->setRange(minValue, maxValue);
        _valueSpinBoxes.at(i)->setValue(qBound(minValue, current.values.value(i), maxValue));
    }
    if (_hasCharges)
    {
        bool isItemRange;
        int maximum = maximumCharges(&isItemRange);
        _chargesSpinBox->setRange(1, isRestricted && isItemRange ? maximum : 255);
    }
    _isSetting = wasSetting;
}

void StatValuesEditor::valuesChanged()
{
    if (_isSetting)
        return;
    applyLimits(); // the param may have changed, and with it the range
    updateTexts();
    emit statChanged();
}

void StatValuesEditor::outsideRangeToggled()
{
    if (_isSetting)
        return;
    applyLimits();
    updateTexts();
    emit statChanged();
}

void StatValuesEditor::maxButtonClicked()
{
    bool isItemRange;
    if (sender() == _chargesMaxButton)
    {
        _chargesSpinBox->setValue(maximumCharges(&isItemRange));
        return;
    }
    int field = _maxButtons.indexOf(qobject_cast<QPushButton *>(sender()));
    if (field >= 0)
        _valueSpinBoxes.at(field)->setValue(maximumValue(field, &isItemRange));
}

void StatValuesEditor::chooseSkill()
{
    if (!_skillSpinBox->isEnabled())
        return;
    SkillPickerDialog dialog(_skillSpinBox->value(), _skillSpinBox->maximum(), this);
    if (dialog.exec() == QDialog::Accepted && dialog.selectedSkillId() >= 0)
        _skillSpinBox->setValue(dialog.selectedSkillId()); // valuesChanged() updates the row
}

void StatValuesEditor::setMaximum()
{
    if (_statId < 0)
        return;
    _isSetting = true;
    bool isItemRange;
    if (_hasCharges)
        _chargesSpinBox->setValue(maximumCharges(&isItemRange));
    else
        for (int i = 0; i < kValueFields && i < ItemEditor::statGroup(_statId).size(); ++i)
            _valueSpinBoxes.at(i)->setValue(maximumValue(i, &isItemRange));
    _isSetting = false;
    updateTexts();
    emit statChanged();
}

int StatValuesEditor::maximumValue(int field, bool *isItemRange) const
{
    QSpinBox *spinBox = _valueSpinBoxes.at(field);
    StatRange range;
    *isItemRange = _statId >= 0 && ItemEditor::statRange(_ranges, stat(), field, &range);
    if (!*isItemRange)
        return clampToInt(ItemEditor::maxStatValue(ItemEditor::statGroup(_statId).value(field, _statId)));
    return static_cast<int>(qBound(static_cast<qint64>(spinBox->minimum()), range.best, static_cast<qint64>(spinBox->maximum())));
}

int StatValuesEditor::maximumCharges(bool *isItemRange) const
{
    StatRange range;
    *isItemRange = _hasCharges && ItemEditor::statRange(_ranges, stat(), 0, &range) && ((range.best >> 8) & 255) > 0; // value is max charges << 8 + charges
    return *isItemRange ? static_cast<int>((range.best >> 8) & 255) : 255;
}

void StatValuesEditor::updateTexts()
{
    if (_statId < 0)
        return;
    if (_paramKind == SkillParam || _paramKind == SkillLevelParam)
    {
        SkillInfo *skill = ItemDataBase::Skills()->value(_skillSpinBox->value());
        _skillNameLabel->setText(skill && !skill->name.isEmpty() ? cleanText(skill->name) : tr("(no name)"));
    }
    QString error;
    ItemStat current = stat();
    bool isValid = ItemEditor::isStatValid(current, &error);
    _descriptionLabel->setText(isValid ? tr("In the game: %1").arg(ItemEditor::statDescription(current)) : error);
    setErrorStyle(_descriptionLabel, !isValid);

    bool isRestricted = !_outsideRangeCheckBox->isChecked();
    QList<int> group = ItemEditor::statGroup(_statId);
    for (int i = 0; i < kValueFields; ++i)
    {
        QLabel *label = _rangeLabels.at(i);
        if (i >= group.size() || _hasCharges)
        {
            label->clear();
            continue;
        }
        bool isItemRange;
        int maximum = maximumValue(i, &isItemRange);
        _maxButtons.at(i)->setToolTip(isItemRange ? tr("Sets %1, the maximum on this item").arg(maximum) : tr("Sets %1, the highest value the editor allows").arg(maximum));
        StatRange range;
        if (ItemEditor::statRange(_ranges, current, i, &range))
        {
            label->setText(tr("On this item: %1, maximum %2").arg(ItemEditor::rangeText(range)).arg(range.best)
                           + (isRestricted ? QString() : tr(" (the editor allows %1 to %2)").arg(ItemEditor::minStatValue(group.at(i))).arg(ItemEditor::maxStatValue(group.at(i)))));
            label->setStyleSheet(QString("color: %1").arg(rangeStateColor(range.isAtBest(current.values.value(i)) ? AtMaximum : BelowMaximum).name()));
        }
        else
        {
            label->setText(tr("The editor allows %1 to %2").arg(ItemEditor::minStatValue(group.at(i))).arg(ItemEditor::maxStatValue(group.at(i))));
            label->setStyleSheet(QString());
        }
    }
    if (_hasCharges)
    {
        bool isItemRange;
        int maximum = maximumCharges(&isItemRange);
        _chargesMaxButton->setToolTip(isItemRange ? tr("Sets %1 charges, the maximum on this item").arg(maximum) : tr("Sets %1 charges, the highest number the editor allows").arg(maximum));
    }
}


// ItemEditorPanel

ItemEditorPanel::ItemEditorPanel(QWidget *parent) : QWidget(parent), _item(0), _base(0), _quality(Enums::ItemQuality::Normal), _lowType(0), _superiorType(0),
    _magicPrefix(0), _magicSuffix(0), _uniqueId(0), _isEthereal(false), _isPersonalized(false), _ilvl(99), _sockets(0), _list(0), _isUpdating(false)
{
    _rareNames[0] = _rareNames[1] = 0;

    // the item
    _tierComboBox = new QComboBox(this);
    _tierComboBox->setToolTip(tr("Tiers (1) to (4) and Sacred of the base item; not for set and unique items and runewords"));
    _qualityComboBox = new QComboBox(this);
    _etherealCheckBox = new QCheckBox(tr("Ethereal"), this);
    _etherealCheckBox->setToolTip(tr("Like the game: only weapons and armor with durability, not low quality or set items. "
                                     "Armor gets 50% more defense, the durability is halved, weapons do 50% more damage."));
    _personalizedCheckBox = new QCheckBox(tr("Personalized:"), this);
    _nameLineEdit = new QLineEdit(this);
    _nameLineEdit->setMaxLength(15);
    _nameLineEdit->setPlaceholderText(tr("name"));
    for (int i = 0; i < 2; ++i)
    {
        _choiceLabels[i] = new QLabel(this);
        _choiceComboBoxes[i] = new QComboBox(this);
        _choiceComboBoxes[i]->setMaxVisibleItems(20);
        _choiceComboBoxes[i]->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        _choiceComboBoxes[i]->setMinimumContentsLength(28);
        connect(_choiceComboBoxes[i], SIGNAL(currentIndexChanged(int)), SLOT(choiceChanged()));
    }
    _ilvlSpinBox = new QSpinBox(this);
    _ilvlSpinBox->setRange(1, ItemEditor::MaxItemLevel);
    _socketsSpinBox = new QSpinBox(this);
    _socketsHintLabel = new QLabel(this);

    QGridLayout *itemGrid = new QGridLayout;
    itemGrid->addWidget(new QLabel(tr("Base:"), this), 0, 0);
    itemGrid->addWidget(_tierComboBox, 0, 1);
    itemGrid->addWidget(new QLabel(tr("Quality:"), this), 0, 2);
    itemGrid->addWidget(_qualityComboBox, 0, 3);
    QHBoxLayout *flagsLayout = new QHBoxLayout;
    flagsLayout->addWidget(_etherealCheckBox);
    flagsLayout->addSpacing(12);
    flagsLayout->addWidget(_personalizedCheckBox);
    flagsLayout->addWidget(_nameLineEdit);
    itemGrid->addLayout(flagsLayout, 0, 4);
    itemGrid->addWidget(_choiceLabels[0], 1, 0);
    itemGrid->addWidget(_choiceComboBoxes[0], 1, 1);
    itemGrid->addWidget(_choiceLabels[1], 1, 2);
    itemGrid->addWidget(_choiceComboBoxes[1], 1, 3, 1, 2);
    itemGrid->addWidget(new QLabel(tr("Item level:"), this), 2, 0);
    QHBoxLayout *levelLayout = new QHBoxLayout;
    levelLayout->addWidget(_ilvlSpinBox);
    levelLayout->addSpacing(12);
    levelLayout->addWidget(new QLabel(tr("Sockets:"), this));
    levelLayout->addWidget(_socketsSpinBox);
    levelLayout->addWidget(_socketsHintLabel);
    levelLayout->addStretch();
    itemGrid->addLayout(levelLayout, 2, 1, 1, 4);
    itemGrid->setColumnStretch(1, 1);
    itemGrid->setColumnStretch(3, 1);

    // properties it can get
    QGroupBox *availableBox = new QGroupBox(tr("Properties it can get"), this);
    _groupComboBox = new QComboBox(availableBox);
    _groupComboBox->addItem(tr("All groups"), -1);
    for (int category = 0; category < ItemEditor::StatCategoriesCount; ++category)
        _groupComboBox->addItem(ItemEditor::statCategoryName(category), category);
    _searchLineEdit = new QLineEdit(availableBox);
    _searchLineEdit->setPlaceholderText(tr("Search by name, text or ID"));
    _onlyPossibleCheckBox = new QCheckBox(tr("Only the ones that roll on this base"), availableBox);
    _onlyPossibleCheckBox->setToolTip(tr("Properties of the magic prefixes and suffixes the game can roll on this base at this item level, with their range"));
    _onlyPossibleCheckBox->setChecked(true);
    _availableTree = createTree(QStringList() << tr("Property") << tr("Range") << tr("Group"), availableBox);
    _availableTree->setSortingEnabled(true);
    _addButton = new QPushButton(tr("Add >"), availableBox);
    _addButton->setAutoDefault(false);
    _availableLabel = new QLabel(availableBox);
    QHBoxLayout *filterLayout = new QHBoxLayout;
    filterLayout->addWidget(_groupComboBox);
    filterLayout->addWidget(_searchLineEdit, 1);
    QHBoxLayout *addLayout = new QHBoxLayout;
    addLayout->addWidget(_availableLabel, 1);
    addLayout->addWidget(_addButton);
    QVBoxLayout *availableLayout = new QVBoxLayout(availableBox);
    availableLayout->addLayout(filterLayout);
    availableLayout->addWidget(_onlyPossibleCheckBox);
    availableLayout->addWidget(_availableTree, 1);
    availableLayout->addLayout(addLayout);

    // its properties
    QGroupBox *chosenBox = new QGroupBox(tr("Its properties"), this);
    _listTabBar = new QTabBar(chosenBox);
    _listTabBar->addTab(tr("Item properties"));
    _listTabBar->addTab(tr("Runeword properties"));
    _chosenTree = createTree(QStringList() << tr("Property") << tr("Value") << tr("Range") << tr("From") << QString(), chosenBox);
    // the delete buttons stay at the right edge: the property column takes the free width (long texts are cut, the tooltip has them) instead of pushing them out
    QHeaderView *chosenHeader = _chosenTree->header();
    chosenHeader->setStretchLastSection(false);
#if IS_QT5
    chosenHeader->setSectionResizeMode(0, QHeaderView::Stretch);
    chosenHeader->setSectionResizeMode(4, QHeaderView::Fixed);
#else
    chosenHeader->setResizeMode(0, QHeaderView::Stretch);
    chosenHeader->setResizeMode(4, QHeaderView::Fixed);
#endif
    chosenHeader->resizeSection(4, 28);
    QAction *removeAction = new QAction(tr("Remove property"), _chosenTree);
    removeAction->setShortcut(QKeySequence::Delete);
    removeAction->setShortcutContext(Qt::WidgetShortcut);
    _chosenTree->addAction(removeAction);
    _chosenTree->setContextMenuPolicy(Qt::ActionsContextMenu);
    connect(removeAction, SIGNAL(triggered()), SLOT(removeSelectedProperty()));
    _valuesEditor = new StatValuesEditor(chosenBox);
    QVBoxLayout *chosenLayout = new QVBoxLayout(chosenBox);
    chosenLayout->addWidget(_listTabBar);
    chosenLayout->addWidget(_chosenTree, 1);
    chosenLayout->addWidget(_valuesEditor);

    QSplitter *propertiesSplitter = new QSplitter(Qt::Horizontal, this);
    propertiesSplitter->setChildrenCollapsible(false);
    propertiesSplitter->addWidget(availableBox);
    propertiesSplitter->addWidget(chosenBox);
    propertiesSplitter->setStretchFactor(0, 1);
    propertiesSplitter->setStretchFactor(1, 1);

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addLayout(itemGrid);
    layout->addWidget(propertiesSplitter, 1);

    connect(_tierComboBox, SIGNAL(currentIndexChanged(int)), SLOT(tierChanged(int)));
    connect(_qualityComboBox, SIGNAL(currentIndexChanged(int)), SLOT(qualityChanged(int)));
    connect(_etherealCheckBox, SIGNAL(toggled(bool)), SLOT(etherealToggled(bool)));
    connect(_personalizedCheckBox, SIGNAL(toggled(bool)), SLOT(personalizedToggled(bool)));
    connect(_nameLineEdit, SIGNAL(textEdited(const QString &)), SLOT(nameEdited()));
    connect(_ilvlSpinBox, SIGNAL(valueChanged(int)), SLOT(itemLevelChanged(int)));
    connect(_socketsSpinBox, SIGNAL(valueChanged(int)), SLOT(socketsChanged(int)));
    connect(_groupComboBox, SIGNAL(currentIndexChanged(int)), SLOT(availableFilterChanged()));
    connect(_searchLineEdit, SIGNAL(textChanged(const QString &)), SLOT(availableFilterChanged()));
    connect(_onlyPossibleCheckBox, SIGNAL(toggled(bool)), SLOT(availableFilterChanged()));
    connect(_availableTree, SIGNAL(itemDoubleClicked(QTreeWidgetItem *, int)), SLOT(addSelectedProperty()));
    connect(_addButton, SIGNAL(clicked()), SLOT(addSelectedProperty()));
    connect(_chosenTree, SIGNAL(currentItemChanged(QTreeWidgetItem *, QTreeWidgetItem *)), SLOT(chosenSelectionChanged()));
    connect(_valuesEditor, SIGNAL(statChanged()), SLOT(valuesEdited()));
    connect(_listTabBar, SIGNAL(currentChanged(int)), SLOT(listChanged(int)));

    clear();
}

QString ItemEditorPanel::sourceName(int source)
{
    switch (source)
    {
    case ItemSource:       return tr("item");
    case AutoPrefixSource: return tr("automatic");
    case PrefixSource:     return tr("prefix");
    case SuffixSource:     return tr("suffix");
    case SuperiorSource:   return tr("superior bonus");
    case UniqueSource:     return tr("unique");
    default:               return tr("added");
    }
}

bool ItemEditorPanel::setItem(ItemInfo *item, QString *error)
{
    using namespace Enums;
    ItemFields fields;
    if (!ItemEditor::readFields(item, &fields, error))
        return false;

    _item = item;
    _original = fields;
    _code = fields.code;
    _base = ItemDataBase::Items()->value(_code);
    _quality = fields.quality;
    _lowType = fields.quality == ItemQuality::LowQuality ? fields.qualityType : 0;
    QList<int> superiorTypes = ItemEditor::superiorTypesForBase(_base);
    _superiorType = fields.quality == ItemQuality::HighQuality ? fields.qualityType : superiorTypes.value(0);
    _magicPrefix = fields.quality == ItemQuality::Magic ? fields.magicPrefix : 0;
    _magicSuffix = fields.quality == ItemQuality::Magic ? fields.magicSuffix : 0;
    _uniqueId = fields.quality == ItemQuality::Unique ? fields.setOrUniqueId : 0;
    for (int i = 0; i < 2; ++i)
        _rareNames[i] = isRareLike(fields.quality) ? fields.rareNames[i] : 0;
    _isEthereal = fields.hasFlag(ItemFields::EtherealFlag);
    _isPersonalized = fields.hasFlag(ItemFields::PersonalizedFlag);
    _personalizedName = QString::fromLatin1(fields.personalizedName);
    _ilvl = fields.ilvl;
    _sockets = fields.sockets;
    _possibleRanges = ItemEditor::possibleStatRanges(_base, _ilvl);

    // which choice each property comes from (the first one that has it)
    StatRanges itemRanges[2];
    ItemEditor::statRanges(item, &itemRanges[0], &itemRanges[1]);
    QList<QPair<int, StatRanges> > sources;
    if (fields.hasAutoPrefix)
        if (const AutoMagicTxt *row = ItemDataBase::AutoMagic()->value(fields.autoPrefix - 1))
            sources << qMakePair(static_cast<int>(AutoPrefixSource), ItemEditor::rangesFromProperties(row->properties, _base));
    for (int source = PrefixSource; source <= UniqueSource; ++source)
        if (isValidChoice(source) || (source == UniqueSource && _quality == ItemQuality::Unique))
        {
            QList<TxtPropertyRoll> properties = choiceProperties(source);
            if (!properties.isEmpty())
                sources << qMakePair(source, ItemEditor::rangesFromProperties(properties, _base));
        }
    for (int list = 0; list < 2; ++list)
    {
        _rows[list].clear();
        foreach (const ItemStat &stat, list ? fields.runewordStats : fields.mainStats)
        {
            StatRow row;
            row.stat = stat;
            row.source = ItemSource;
            for (int i = 0; list == 0 && i < sources.size() && row.source == ItemSource; ++i)
                if (sources.at(i).second.contains(qMakePair(stat.id, stat.param)))
                    row.source = sources.at(i).first;
            row.ranges = itemRanges[list];
            row.allowsOutsideRange = isOutsideRanges(stat, row.ranges);
            _rows[list] << row;
        }
    }
    _list = 0;
    setEnabled(true);
    fillWidgets();
    return true;
}

void ItemEditorPanel::setNewBase(const QByteArray &code)
{
    if (_item) // coming from an edited item: start fresh
    {
        _quality = Enums::ItemQuality::Normal;
        _lowType = _superiorType = _magicPrefix = _magicSuffix = _uniqueId = 0;
        _rareNames[0] = _rareNames[1] = 0;
        _isEthereal = _isPersonalized = false;
        _personalizedName.clear();
        _sockets = 0;
        _rows[0].clear();
        _rows[1].clear();
        _ilvl = 99;
    }
    _item = 0;
    _list = 0;
    setEnabled(true);
    changeBase(code, true);
}

void ItemEditorPanel::clear()
{
    _item = 0;
    _base = 0;
    _code.clear();
    _possibleRanges.clear();
    setEnabled(false);
    fillWidgets();
}

void ItemEditorPanel::changeBase(const QByteArray &code, bool isNewItem)
{
    _code = code;
    _base = ItemDataBase::Items()->value(code);
    _possibleRanges = ItemEditor::possibleStatRanges(_base, _ilvl);
    if (isNewItem)
    {
        using namespace Enums;
        _original = ItemEditor::newItemFields(code, _ilvl);
        removeChoiceRows();
        if (ItemEditor::isAlwaysMagic(_base) && (_quality == ItemQuality::LowQuality || _quality == ItemQuality::Normal || _quality == ItemQuality::HighQuality))
            _quality = ItemQuality::Magic; // like the game
        resetInvalidChoices();
        // the base's automatic property, then the choices of the quality
        setSourceRows(AutoPrefixSource, 0);
        updateAutoPrefixRows();
        addChoiceRows();
        // added properties get the ranges of the new base
        for (int i = 0; i < _rows[0].size(); ++i)
        {
            StatRow &row = _rows[0][i];
            if (row.source != AddedSource)
                continue;
            row.ranges = _possibleRanges;
            if (!row.allowsOutsideRange)
                for (int j = 0; j < row.stat.values.size(); ++j)
                {
                    StatRange range;
                    if (ItemEditor::statRange(row.ranges, row.stat, j, &range))
                        row.stat.values[j] = static_cast<int>(qBound(qMin(range.worst, range.best), static_cast<qint64>(row.stat.values.at(j)), qMax(range.worst, range.best)));
                }
        }
        if (!ItemEditor::canBeEthereal(_base, _quality))
            _isEthereal = false;
        _sockets = qMin(_sockets, ItemEditor::maxSockets(_base, _ilvl));
    }
    else
        resetInvalidChoices();
    fillWidgets();
}

void ItemEditorPanel::resetInvalidChoices()
{
    using namespace Enums;
    if (!_base)
        return;
    for (int source = PrefixSource; source <= SuffixSource; ++source)
    {
        int &affix = source == PrefixSource ? _magicPrefix : _magicSuffix;
        bool isFound = affix == 0;
        foreach (const AutoMagicTxt *row, ItemEditor::magicAffixesForBase(_base, _ilvl, source == PrefixSource))
            isFound = isFound || row->index + 1 == affix;
        if (!isFound)
            affix = 0;
    }
    QList<int> superiorTypes = ItemEditor::superiorTypesForBase(_base);
    if (!superiorTypes.contains(_superiorType))
        _superiorType = superiorTypes.value(0);
    if (_quality == ItemQuality::HighQuality && superiorTypes.isEmpty())
        _quality = ItemQuality::Normal;
    QList<int> uniques = ItemEditor::uniquesForBase(_code);
    if (!uniques.contains(_uniqueId))
        _uniqueId = uniques.value(0);
    if (_quality == ItemQuality::Unique && uniques.isEmpty())
        _quality = ItemQuality::Normal;
    for (int i = 0; i < 2; ++i)
    {
        QList<const RareNameTxt *> names = ItemEditor::rareNamesForBase(_base, i == 0);
        bool isFound = false;
        foreach (const RareNameTxt *name, names)
            isFound = isFound || name->id == _rareNames[i];
        if (!isFound)
            _rareNames[i] = names.isEmpty() ? 0 : names.first()->id;
    }
}

bool ItemEditorPanel::isValidChoice(int source) const
{
    using namespace Enums;
    switch (source)
    {
    case PrefixSource:   return _quality == ItemQuality::Magic && _magicPrefix > 0;
    case SuffixSource:   return _quality == ItemQuality::Magic && _magicSuffix > 0;
    case SuperiorSource: return _quality == ItemQuality::HighQuality;
    case UniqueSource:   return _quality == ItemQuality::Unique && _uniqueId > 0;
    default:             return false;
    }
}

QList<TxtPropertyRoll> ItemEditorPanel::choiceProperties(int source) const
{
    switch (source)
    {
    case PrefixSource:
        if (const AutoMagicTxt *row = ItemDataBase::MagicPrefixes()->value(_magicPrefix - 1))
            return row->properties;
        break;
    case SuffixSource:
        if (const AutoMagicTxt *row = ItemDataBase::MagicSuffixes()->value(_magicSuffix - 1))
            return row->properties;
        break;
    case SuperiorSource:
        if (const QualityItemTxt *row = ItemDataBase::QualityItemsTxt()->value(_superiorType))
            return row->properties;
        break;
    case UniqueSource:
        if (const UniqueItemTxt *unique = ItemDataBase::UniqueItemsTxt()->value(_uniqueId))
            return unique->properties;
        break;
    default:
        break;
    }
    return QList<TxtPropertyRoll>();
}

void ItemEditorPanel::setSourceRows(int source, const QList<TxtPropertyRoll> *properties)
{
    int position = -1;
    for (int i = _rows[0].size() - 1; i >= 0; --i)
        if (_rows[0].at(i).source == source)
        {
            _rows[0].removeAt(i);
            position = i;
        }
    if (!properties || !_base)
        return;
    if (position < 0)
        position = _rows[0].size();
    StatRanges ranges = ItemEditor::rangesFromProperties(*properties, _base);
    foreach (const ItemStat &stat, ItemEditor::statsFromProperties(*properties, _base))
    {
        StatRow row;
        row.stat = stat;
        row.source = source;
        row.ranges = ranges;
        _rows[0].insert(position++, row);
    }
}

void ItemEditorPanel::updateAutoPrefixRows()
{
    if (_item) // an edited item keeps what it has
        return;
    // the game rolls the automatic property for every quality except set and unique items
    const AutoMagicTxt *autoMagic = _original.hasAutoPrefix && _quality != Enums::ItemQuality::Unique ? ItemDataBase::AutoMagic()->value(_original.autoPrefix - 1) : 0;
    bool hasRows = false;
    foreach (const StatRow &row, _rows[0])
        hasRows = hasRows || row.source == AutoPrefixSource;
    if (!autoMagic)
        setSourceRows(AutoPrefixSource, 0);
    else if (!hasRows) // first in the list, like the game's order
    {
        QList<StatRow> otherRows = _rows[0];
        _rows[0].clear();
        setSourceRows(AutoPrefixSource, &autoMagic->properties);
        _rows[0] += otherRows;
    }
}

void ItemEditorPanel::addChoiceRows()
{
    for (int source = PrefixSource; source <= UniqueSource; ++source)
    {
        if (!isValidChoice(source))
            continue;
        QList<TxtPropertyRoll> properties = choiceProperties(source);
        setSourceRows(source, &properties);
    }
}

void ItemEditorPanel::removeChoiceRows()
{
    for (int source = PrefixSource; source <= UniqueSource; ++source)
        setSourceRows(source, 0);
}

StatRanges ItemEditorPanel::rangesForStat(const ItemStat &stat) const
{
    Q_UNUSED(stat);
    return _possibleRanges; // ItemEditor::statRange() finds the stat's keys
}

void ItemEditorPanel::fillWidgets()
{
    using namespace Enums;
    bool wasUpdating = _isUpdating;
    _isUpdating = true;
    fillTiers();
    fillQualities();
    fillChoices();
    _etherealCheckBox->setChecked(_isEthereal);
    _personalizedCheckBox->setChecked(_isPersonalized);
    _nameLineEdit->setText(_personalizedName);
    _ilvlSpinBox->setValue(_ilvl);
    bool isRunewordItem = _item && _original.hasFlag(ItemFields::RunewordFlag);
    _listTabBar->setVisible(isRunewordItem);
    _listTabBar->setCurrentIndex(_list);
    updateItemWidgets();
    _isUpdating = wasUpdating;
    fillAvailable();
    fillChosen(0);
}

void ItemEditorPanel::fillTiers()
{
    _tierComboBox->clear();
    if (!_base)
        return;
    QList<QByteArray> tiers = ItemEditor::tiersOfBase(_code);
    if (tiers.isEmpty())
        tiers << _code;
    const ItemBase *originalBase = _item ? ItemDataBase::Items()->value(_original.code) : 0;
    foreach (const QByteArray &tier, tiers)
        if (const ItemBase *base = ItemDataBase::Items()->value(tier))
            if (tier == _code || !originalBase || (base->width == originalBase->width && base->height == originalBase->height)) // an edited item keeps its place
                _tierComboBox->addItem(cleanText(base->name), QString::fromLatin1(tier));
    _tierComboBox->setCurrentIndex(qMax(0, _tierComboBox->findData(QString::fromLatin1(_code))));
}

void ItemEditorPanel::fillQualities()
{
    using namespace Enums;
    _qualityComboBox->clear();
    if (!_base)
        return;
    bool isRunewordItem = _item && _original.hasFlag(ItemFields::RunewordFlag);
    QList<int> qualities;
    if (isRunewordItem) // runewords are made in low quality, normal and superior items
        qualities << ItemQuality::LowQuality << ItemQuality::Normal << ItemQuality::HighQuality;
    else
        qualities << ItemQuality::LowQuality << ItemQuality::Normal << ItemQuality::HighQuality << ItemQuality::Magic << ItemQuality::Rare << ItemQuality::Unique << ItemQuality::Crafted;
    if (_item && _original.quality == ItemQuality::Set)
        qualities << ItemQuality::Set;
    if (_item && _original.quality == ItemQuality::Honorific)
        qualities << ItemQuality::Honorific;
    foreach (int quality, qualities)
        _qualityComboBox->addItem(qualityName(quality), quality);
    bool hasSuperior = !ItemEditor::superiorTypesForBase(_base).isEmpty(), hasUnique = !ItemEditor::uniquesForBase(_code).isEmpty() || _quality == ItemQuality::Unique;
    setComboItemEnabled(_qualityComboBox, _qualityComboBox->findData(static_cast<int>(ItemQuality::HighQuality)), hasSuperior || _quality == ItemQuality::HighQuality);
    setComboItemEnabled(_qualityComboBox, _qualityComboBox->findData(static_cast<int>(ItemQuality::Unique)), hasUnique);
    if (!_item && ItemEditor::isAlwaysMagic(_base)) // the game makes rings, amulets, charms and jewels only as magic or better
    {
        static const int plainQualities[] = { ItemQuality::LowQuality, ItemQuality::Normal, ItemQuality::HighQuality };
        for (int i = 0; i < 3; ++i)
            setComboItemEnabled(_qualityComboBox, _qualityComboBox->findData(plainQualities[i]), false);
    }
    _qualityComboBox->setCurrentIndex(qMax(0, _qualityComboBox->findData(_quality)));
}

void ItemEditorPanel::fillChoices()
{
    using namespace Enums;
    bool wasUpdating = _isUpdating;
    _isUpdating = true;
    for (int i = 0; i < 2; ++i)
    {
        _choiceComboBoxes[i]->clear();
        _choiceComboBoxes[i]->setEnabled(true);
        _choiceLabels[i]->clear();
    }
    int current[2] = { -1, -1 };
    if (_base)
    {
        switch (_quality)
        {
        case ItemQuality::LowQuality:
        {
            _choiceLabels[0]->setText(tr("Kind:"));
            QStringList names = ItemEditor::lowQualityNames();
            for (int i = 0; i < names.size(); ++i)
                _choiceComboBoxes[0]->addItem(names.at(i), i);
            current[0] = _lowType;
            break;
        }
        case ItemQuality::HighQuality:
            _choiceLabels[0]->setText(tr("Bonus:"));
            foreach (int row, ItemEditor::superiorTypesForBase(_base))
                _choiceComboBoxes[0]->addItem(ItemEditor::propertiesSummary(ItemDataBase::QualityItemsTxt()->value(row)->properties, _base), row);
            current[0] = _superiorType;
            break;
        case ItemQuality::Magic:
            for (int i = 0; i < 2; ++i)
            {
                _choiceLabels[i]->setText(i == 0 ? tr("Prefix:") : tr("Suffix:"));
                _choiceComboBoxes[i]->addItem(tr("(none)"), 0);
                foreach (const AutoMagicTxt *row, ItemEditor::magicAffixesForBase(_base, _ilvl, i == 0))
                {
                    QString summary = ItemEditor::propertiesSummary(row->properties, _base);
                    _choiceComboBoxes[i]->addItem(tr("%1 (level %2)").arg(summary.isEmpty() ? tr("(no properties)") : summary).arg(row->level), row->index + 1);
                }
                current[i] = i == 0 ? _magicPrefix : _magicSuffix;
            }
            break;
        case ItemQuality::Rare: case ItemQuality::Crafted: case ItemQuality::Honorific:
            for (int i = 0; i < 2; ++i)
            {
                _choiceLabels[i]->setText(i == 0 ? tr("First word:") : tr("Second word:"));
                QList<QPair<QString, int> > words;
                foreach (const RareNameTxt *name, ItemEditor::rareNamesForBase(_base, i == 0))
                    words << qMakePair(ItemDataBase::rareNameWord(name), name->id);
                std::sort(words.begin(), words.end());
                for (int j = 0; j < words.size(); ++j)
                    _choiceComboBoxes[i]->addItem(words.at(j).first, words.at(j).second);
                current[i] = _rareNames[i];
            }
            break;
        case ItemQuality::Unique:
            _choiceLabels[0]->setText(tr("Unique:"));
            foreach (int id, ItemEditor::uniquesForBase(_code))
            {
                const UniqueItemInfo *unique = ItemDataBase::Uniques()->value(id);
                _choiceComboBoxes[0]->addItem(tr("%1 (required level %2)").arg(cleanText(unique->name)).arg(unique->rlvl), id);
            }
            current[0] = _uniqueId;
            break;
        case ItemQuality::Set:
            _choiceLabels[0]->setText(tr("Set item:"));
            if (const SetItemInfo *setItem = ItemDataBase::Sets()->value(_original.setOrUniqueId))
                _choiceComboBoxes[0]->addItem(cleanText(setItem->itemName) + QString(" (%1)").arg(cleanText(setItem->setName)), _original.setOrUniqueId);
            _choiceComboBoxes[0]->setEnabled(false);
            current[0] = _original.setOrUniqueId;
            break;
        default:
            break;
        }
    }
    for (int i = 0; i < 2; ++i)
    {
        QComboBox *comboBox = _choiceComboBoxes[i];
        bool isUsed = !_choiceLabels[i]->text().isEmpty();
        _choiceLabels[i]->setVisible(isUsed);
        comboBox->setVisible(isUsed);
        if (!isUsed)
            continue;
        int index = comboBox->findData(current[i]);
        if (index < 0 && current[i] > 0) // an existing item's choice that the lists don't have (e.g. for another item level): keep it
        {
            comboBox->addItem(tr("current (%1)").arg(current[i]), current[i]);
            index = comboBox->count() - 1;
        }
        comboBox->setCurrentIndex(qMax(0, index));
    }
    _isUpdating = wasUpdating;
}

void ItemEditorPanel::updateItemWidgets()
{
    using namespace Enums;
    bool wasUpdating = _isUpdating;
    _isUpdating = true;
    bool hasBase = _base != 0;
    bool isRunewordItem = _item && _original.hasFlag(ItemFields::RunewordFlag);
    bool isCustomQuality = _quality != ItemQuality::Set && _quality != ItemQuality::Unique && _quality != ItemQuality::Honorific;
    _tierComboBox->setEnabled(hasBase && _tierComboBox->count() > 1 && isCustomQuality && !isRunewordItem);
    QString etherealReason;
    bool canBeEthereal_ = ItemEditor::canBeEthereal(_base, _quality, &etherealReason);
    _etherealCheckBox->setEnabled(hasBase && (canBeEthereal_ || _isEthereal));
    _etherealCheckBox->setToolTip(canBeEthereal_ ? tr("Armor gets 50% more defense, the durability is halved, weapons do 50% more damage.") : etherealReason);
    _nameLineEdit->setEnabled(_isPersonalized);

    int inserted = _item ? _original.insertedItems : 0, maxSockets = hasBase ? ItemEditor::maxSockets(_base, _ilvl) : 0;
    if (isRunewordItem)
        _socketsSpinBox->setRange(_sockets, _sockets);
    else
        _socketsSpinBox->setRange(inserted, qMax(maxSockets, _sockets));
    _socketsSpinBox->setValue(_sockets);
    _socketsSpinBox->setEnabled(hasBase && _socketsSpinBox->minimum() < _socketsSpinBox->maximum());
    _socketsHintLabel->setText(!hasBase ? QString() : isRunewordItem ? tr("(a runeword needs as many sockets as it has runes)")
                                                                     : tr("(up to %1 for this base at item level %2; %3 inserted)").arg(maxSockets).arg(_ilvl).arg(inserted));
    _isUpdating = wasUpdating;
}

void ItemEditorPanel::fillAvailable()
{
    using namespace Enums;
    _availableTree->setSortingEnabled(false);
    _availableTree->clear();
    if (!_base)
    {
        _availableLabel->clear();
        return;
    }

    QSet<QPair<int, quint32> > chosenKeys;
    QSet<int> chosenIds;
    foreach (const StatRow &row, _rows[_list])
    {
        chosenKeys << qMakePair(row.stat.id, row.stat.param);
        chosenIds << row.stat.id;
    }
    int group = _groupComboBox->itemData(_groupComboBox->currentIndex()).toInt();
    if (_onlyPossibleCheckBox->isChecked())
    {
        for (StatRanges::const_iterator it = _possibleRanges.constBegin(); it != _possibleRanges.constEnd(); ++it)
        {
            int statId = it.key().first, firstId = ItemEditor::statGroupFirst(statId);
            if (firstId != statId && _possibleRanges.contains(qMakePair(firstId, 0u)))
                continue; // a value of the first stat's row
            bool isMinimum, isDamageRow = ItemEditor::isDamageStat(statId, &isMinimum);
            if (isDamageRow) // one row for each end of the damage, standing for all damage kinds of the base
            {
                static const int minimumIds[] = { ItemProperties::MinimumDamage, ItemProperties::MinimumDamageSecondary, kThrowMinDamage };
                static const int maximumIds[] = { ItemProperties::MaximumDamage, ItemProperties::MaximumDamageSecondary, kThrowMaxDamage };
                const int *ids = isMinimum ? minimumIds : maximumIds;
                int rowId = statId;
                for (int i = 2; i >= 0; --i)
                    if (_possibleRanges.contains(qMakePair(ids[i], 0u)))
                        rowId = ids[i];
                bool isChosen = false;
                for (int i = 0; i < 3; ++i)
                    isChosen = isChosen || chosenIds.contains(ids[i]);
                if (rowId != statId || isChosen)
                    continue;
            }
            else if (chosenKeys.contains(it.key()))
                continue;
            int category = ItemEditor::statCategory(statId);
            if (group >= 0 && category != group)
                continue;

            ItemStat stat(statId, it.key().second, QList<int>());
            QList<int> members = ItemEditor::statGroup(statId);
            for (int i = 0; i < members.size(); ++i)
            {
                StatRange range;
                stat.values << (ItemEditor::statRange(_possibleRanges, stat, i, &range) ? static_cast<int>(range.best) : 0);
            }
            RangeState state;
            NumericTreeItem *treeItem = new NumericTreeItem(QStringList() << ItemEditor::statDescription(stat) << rangesText(_possibleRanges, stat, &state)
                                                                          << ItemEditor::statCategoryName(category));
            treeItem->setData(0, Qt::UserRole, statId);
            treeItem->setData(0, Qt::UserRole + 1, it.key().second);
            treeItem->setData(0, Qt::UserRole + 2, isDamageRow);
            _availableTree->addTopLevelItem(treeItem);
        }
    }
    else
    {
        for (int statId = 0; statId < ItemProperties::End; ++statId)
        {
            if (!ItemEditor::isSavableStat(statId) || ItemEditor::statGroupFirst(statId) != statId)
                continue;
            if (!ItemEditor::maxStatParam(statId) && chosenIds.contains(statId)) // properties with a param can be added again with another one
                continue;
            int category = ItemEditor::statCategory(statId);
            if (group >= 0 && category != group)
                continue;
            ItemPropertyTxt *txt = ItemDataBase::Properties()->value(statId);
            QString description = cleanText(txt->descPositive);
            if (description.isEmpty())
                description = txt->descFunc ? tr("(text with the skill or class it names)") : tr("(not displayed)");
            NumericTreeItem *treeItem = new NumericTreeItem(QStringList() << QString("%1 [%2 %3]").arg(description).arg(statId).arg(ItemEditor::statName(statId))
                                                                          << QString() << ItemEditor::statCategoryName(category));
            treeItem->setData(0, Qt::UserRole, statId);
            treeItem->setData(0, Qt::UserRole + 1, 0);
            treeItem->setData(0, Qt::UserRole + 2, false);
            _availableTree->addTopLevelItem(treeItem);
        }
    }
    filterTree(_availableTree, _searchLineEdit->text());
    _availableTree->setSortingEnabled(true);
    _availableTree->sortByColumn(0, Qt::AscendingOrder);
    fitColumns(_availableTree);
    int visible = 0;
    for (int i = 0; i < _availableTree->topLevelItemCount(); ++i)
        visible += !_availableTree->topLevelItem(i)->isHidden();
    _availableLabel->setText(tr("%n property(ies); double-click or Add to add one", 0, visible));
}

void ItemEditorPanel::fillChosen(int rowToSelect)
{
    bool wasUpdating = _isUpdating;
    _isUpdating = true;
    _chosenTree->clear();
    if (!_base) // kept for the next base, but not shown without one
    {
        _isUpdating = wasUpdating;
        _valuesEditor->clearStat();
        return;
    }
    const QList<StatRow> &rows = _rows[_list];
    for (int i = 0; i < rows.size(); ++i)
    {
        QTreeWidgetItem *treeItem = new QTreeWidgetItem(_chosenTree);
        treeItem->setData(0, Qt::UserRole, i);
        QToolButton *removeButton = new QToolButton(_chosenTree);
        removeButton->setText(QString::fromUtf8("\xC3\x97")); // multiplication sign
        removeButton->setToolTip(tr("Remove this property"));
        removeButton->setAutoRaise(true);
        removeButton->setProperty("row", i);
        connect(removeButton, SIGNAL(clicked()), SLOT(removeButtonClicked()));
        _chosenTree->setItemWidget(treeItem, 4, removeButton);
        updateChosenItem(i);
    }
    fitColumns(_chosenTree);
    _isUpdating = wasUpdating;
    if (!rows.isEmpty())
        _chosenTree->setCurrentItem(_chosenTree->topLevelItem(qBound(0, rowToSelect, rows.size() - 1)));
    chosenSelectionChanged();
}

void ItemEditorPanel::updateChosenItem(int row)
{
    QTreeWidgetItem *treeItem = _chosenTree->topLevelItem(row);
    if (!treeItem || row >= _rows[_list].size())
        return;
    const StatRow &statRow = _rows[_list].at(row);
    RangeState state;
    QString ranges = rangesText(statRow.ranges, statRow.stat, &state);
    QString description = ItemEditor::statDescription(statRow.stat);
    if (statRow.expandsDamage)
        description += tr(" (all damage kinds of the base)");
    treeItem->setText(0, description);
    treeItem->setToolTip(0, description);
    treeItem->setText(1, statValuesText(statRow.stat));
    treeItem->setText(2, ranges);
    treeItem->setText(3, sourceName(statRow.source));
    for (int column = 1; column <= 2; ++column)
    {
        if (state == NoRange)
            treeItem->setData(column, Qt::ForegroundRole, QVariant());
        else
            treeItem->setForeground(column, rangeStateColor(state));
    }
}

void ItemEditorPanel::chosenSelectionChanged()
{
    if (_isUpdating)
        return;
    QTreeWidgetItem *treeItem = _chosenTree->currentItem();
    int row = treeItem ? treeItem->data(0, Qt::UserRole).toInt() : -1;
    if (row < 0 || row >= _rows[_list].size())
    {
        _valuesEditor->clearStat();
        return;
    }
    const StatRow &statRow = _rows[_list].at(row);
    _valuesEditor->setStat(statRow.stat, statRow.ranges, statRow.source == AddedSource, statRow.allowsOutsideRange);
}

void ItemEditorPanel::valuesEdited()
{
    if (_isUpdating)
        return;
    QTreeWidgetItem *treeItem = _chosenTree->currentItem();
    int row = treeItem ? treeItem->data(0, Qt::UserRole).toInt() : -1;
    if (row < 0 || row >= _rows[_list].size() || !_valuesEditor->hasStat())
        return;
    StatRow &statRow = _rows[_list][row];
    bool isParamChanged = statRow.stat.param != _valuesEditor->stat().param;
    statRow.stat = _valuesEditor->stat();
    statRow.allowsOutsideRange = _valuesEditor->allowsOutsideRange();
    if (isParamChanged)
        fillAvailable();
    updateChosenItem(row);
    emit changed();
}

void ItemEditorPanel::addSelectedProperty()
{
    QTreeWidgetItem *treeItem = visibleCurrentItem(_availableTree);
    if (!treeItem)
        return;
    int statId = treeItem->data(0, Qt::UserRole).toInt();
    quint32 param = treeItem->data(0, Qt::UserRole + 1).toUInt();
    bool isDamageRow = treeItem->data(0, Qt::UserRole + 2).toBool();
    int nextIndex = _availableTree->indexOfTopLevelItem(treeItem);

    StatRow row;
    row.stat = ItemStat(statId, param, QList<int>());
    row.source = AddedSource;
    row.expandsDamage = isDamageRow;
    row.ranges = rangesForStat(row.stat);
    QList<int> members = ItemEditor::statGroup(statId);
    for (int i = 0; i < members.size(); ++i)
    {
        StatRange range;
        if (ItemEditor::statRange(row.ranges, row.stat, i, &range))
            row.stat.values << static_cast<int>(range.best); // new properties start at the maximum
        else if (statId == Enums::ItemProperties::ChargedSkill)
            row.stat.values << ((kDefaultCharges << 8) | kDefaultCharges);
        else
            row.stat.values << clampToInt(qBound(ItemEditor::minStatValue(members.at(i)), static_cast<qint64>(1), ItemEditor::maxStatValue(members.at(i))));
    }
    _rows[_list] << row;
    fillAvailable();
    if (_availableTree->topLevelItemCount())
        _availableTree->setCurrentItem(_availableTree->topLevelItem(qMin(nextIndex, _availableTree->topLevelItemCount() - 1)));
    fillChosen(_rows[_list].size() - 1);
    emit changed();
}

bool ItemEditorPanel::addProperty(int statId, quint32 param)
{
    for (int i = 0; i < _availableTree->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem *treeItem = _availableTree->topLevelItem(i);
        if (treeItem->data(0, Qt::UserRole).toInt() == statId && treeItem->data(0, Qt::UserRole + 1).toUInt() == param && !treeItem->isHidden())
        {
            _availableTree->setCurrentItem(treeItem);
            addSelectedProperty();
            return true;
        }
    }
    return false;
}

void ItemEditorPanel::removeButtonClicked()
{
    QObject *button = sender();
    if (button)
        removeProperty(button->property("row").toInt());
}

void ItemEditorPanel::removeSelectedProperty()
{
    QTreeWidgetItem *treeItem = _chosenTree->currentItem();
    if (treeItem)
        removeProperty(treeItem->data(0, Qt::UserRole).toInt());
}

bool ItemEditorPanel::removeProperty(int row)
{
    if (row < 0 || row >= _rows[_list].size())
        return false;
    _rows[_list].removeAt(row);
    fillAvailable();
    fillChosen(row);
    emit changed();
    return true;
}

bool ItemEditorPanel::selectProperty(int row)
{
    QTreeWidgetItem *treeItem = _chosenTree->topLevelItem(row);
    if (!treeItem)
        return false;
    _chosenTree->setCurrentItem(treeItem);
    return true;
}

void ItemEditorPanel::listChanged(int index)
{
    if (_isUpdating)
        return;
    _list = qBound(0, index, 1);
    fillAvailable();
    fillChosen(0);
}

void ItemEditorPanel::availableFilterChanged()
{
    if (!_isUpdating)
        fillAvailable();
}

void ItemEditorPanel::tierChanged(int index)
{
    if (_isUpdating || index < 0)
        return;
    QByteArray code = _tierComboBox->itemData(index).toString().toLatin1();
    if (code == _code)
        return;
    changeBase(code, !_item);
    emit baseChanged(code);
    emit changed();
}

void ItemEditorPanel::qualityChanged(int index)
{
    using namespace Enums;
    if (_isUpdating || index < 0)
        return;
    int quality = _qualityComboBox->itemData(index).toInt();
    if (quality == _quality)
        return;
    removeChoiceRows();
    _quality = quality;
    resetInvalidChoices();
    updateAutoPrefixRows();
    addChoiceRows();
    if (!ItemEditor::canBeEthereal(_base, _quality))
        _isEthereal = false;
    bool wasUpdating = _isUpdating;
    _isUpdating = true;
    fillTiers();
    fillChoices();
    _etherealCheckBox->setChecked(_isEthereal);
    updateItemWidgets();
    _isUpdating = wasUpdating;
    fillAvailable();
    fillChosen(0);
    emit changed();
}

void ItemEditorPanel::choiceChanged()
{
    using namespace Enums;
    if (_isUpdating || !_base)
        return;
    int values[2];
    for (int i = 0; i < 2; ++i)
        values[i] = _choiceComboBoxes[i]->itemData(_choiceComboBoxes[i]->currentIndex()).toInt();
    QList<int> changedSources; // only their properties are replaced, the others keep their values
    switch (_quality)
    {
    case ItemQuality::LowQuality:
        _lowType = values[0];
        break;
    case ItemQuality::HighQuality:
        if (_superiorType != values[0])
            changedSources << SuperiorSource;
        _superiorType = values[0];
        break;
    case ItemQuality::Magic:
        if (_magicPrefix != values[0])
            changedSources << PrefixSource;
        if (_magicSuffix != values[1])
            changedSources << SuffixSource;
        _magicPrefix = values[0];
        _magicSuffix = values[1];
        break;
    case ItemQuality::Rare: case ItemQuality::Crafted: case ItemQuality::Honorific:
        _rareNames[0] = values[0];
        _rareNames[1] = values[1];
        break;
    case ItemQuality::Unique:
        if (_uniqueId != values[0])
            changedSources << UniqueSource;
        _uniqueId = values[0];
        break;
    default:
        break;
    }
    // the chosen prefix, suffix, bonus or unique brings its properties at their maximum
    foreach (int source, changedSources)
    {
        QList<TxtPropertyRoll> properties = choiceProperties(source);
        setSourceRows(source, isValidChoice(source) ? &properties : 0);
    }
    if (!changedSources.isEmpty())
    {
        fillAvailable();
        fillChosen(0);
    }
    emit changed();
}

void ItemEditorPanel::etherealToggled(bool isOn)
{
    if (_isUpdating)
        return;
    _isEthereal = isOn;
    updateItemWidgets();
    emit changed();
}

void ItemEditorPanel::personalizedToggled(bool isOn)
{
    if (_isUpdating)
        return;
    _isPersonalized = isOn;
    if (isOn && _personalizedName.isEmpty())
    {
        _personalizedName = characterName();
        if (_personalizedName.isEmpty())
            _personalizedName = QLatin1String("Hero");
        _nameLineEdit->setText(_personalizedName);
    }
    updateItemWidgets();
    emit changed();
}

void ItemEditorPanel::nameEdited()
{
    _personalizedName = _nameLineEdit->text();
    emit changed();
}

void ItemEditorPanel::itemLevelChanged(int ilvl)
{
    if (_isUpdating || ilvl == _ilvl)
        return;
    _ilvl = ilvl;
    if (!_item && _base) // a new item: the automatic property and the affixes depend on the item level
        changeBase(_code, true);
    else
    {
        _possibleRanges = ItemEditor::possibleStatRanges(_base, _ilvl);
        bool wasUpdating = _isUpdating;
        _isUpdating = true;
        fillChoices();
        updateItemWidgets();
        _isUpdating = wasUpdating;
        fillAvailable();
    }
    emit changed();
}

void ItemEditorPanel::socketsChanged(int sockets)
{
    if (_isUpdating)
        return;
    _sockets = sockets;
    emit changed();
}

bool ItemEditorPanel::selectQuality(int quality)
{
    int index = _qualityComboBox->findData(quality);
    if (index < 0)
        return false;
    if (QStandardItemModel *model = qobject_cast<QStandardItemModel *>(_qualityComboBox->model()))
        if (model->item(index) && !model->item(index)->isEnabled())
            return false;
    _qualityComboBox->setCurrentIndex(index);
    return _quality == quality;
}

bool ItemEditorPanel::selectChoice(int combo, int index)
{
    if (combo < 0 || combo > 1 || !_choiceComboBoxes[combo]->isVisibleTo(this) || index < 0 || index >= _choiceComboBoxes[combo]->count())
        return false;
    _choiceComboBoxes[combo]->setCurrentIndex(index);
    return true;
}

int ItemEditorPanel::choiceCount(int combo) const
{
    return combo >= 0 && combo <= 1 && _choiceComboBoxes[combo]->isVisibleTo(this) ? _choiceComboBoxes[combo]->count() : 0;
}

bool ItemEditorPanel::selectTier(const QByteArray &code)
{
    int index = _tierComboBox->findData(QString::fromLatin1(code));
    if (index < 0 || !_tierComboBox->isEnabled())
        return false;
    _tierComboBox->setCurrentIndex(index);
    return _code == code;
}

void ItemEditorPanel::setEthereal(bool isEthereal)
{
    if (_etherealCheckBox->isEnabled())
        _etherealCheckBox->setChecked(isEthereal);
}

bool ItemEditorPanel::canBeEthereal() const
{
    return ItemEditor::canBeEthereal(_base, _quality);
}

void ItemEditorPanel::setPersonalized(bool isPersonalized, const QString &name)
{
    if (!name.isEmpty())
    {
        _nameLineEdit->setText(name);
        _personalizedName = name;
    }
    _personalizedCheckBox->setChecked(isPersonalized);
}

void ItemEditorPanel::setItemLevel(int ilvl)
{
    _ilvlSpinBox->setValue(ilvl);
}

void ItemEditorPanel::setSockets(int sockets)
{
    _socketsSpinBox->setValue(sockets);
}

void ItemEditorPanel::setOnlyPossibleProperties(bool isOnly)
{
    _onlyPossibleCheckBox->setChecked(isOnly);
}

ItemFields ItemEditorPanel::fields(QString *error) const
{
    using namespace Enums;
    ItemFields f = _original;
    if (!_base)
    {
        setError(error, tr("Choose a base item."));
        return f;
    }

    f.code = _code;
    f.ilvl = _ilvl;
    f.quality = _quality;
    if (!_item && _quality == ItemQuality::Unique) // the game gives no automatic property to set and unique items
    {
        f.hasAutoPrefix = false;
        f.autoPrefix = 0;
    }
    f.qualityType = _quality == ItemQuality::LowQuality ? _lowType : (_quality == ItemQuality::HighQuality ? _superiorType : 0);
    f.magicPrefix = _quality == ItemQuality::Magic ? _magicPrefix : 0;
    f.magicSuffix = _quality == ItemQuality::Magic ? _magicSuffix : 0;
    f.setOrUniqueId = _quality == ItemQuality::Set ? _original.setOrUniqueId : (_quality == ItemQuality::Unique ? _uniqueId : 0);
    for (int i = 0; i < 2; ++i)
        f.rareNames[i] = isRareLike(_quality) ? _rareNames[i] : 0;
    bool keepsRareAffixes = (_quality == ItemQuality::Rare || _quality == ItemQuality::Crafted)
                         && (_original.quality == ItemQuality::Rare || _original.quality == ItemQuality::Crafted);
    for (int i = 0; i < 6; ++i)
        f.rareAffixes[i] = keepsRareAffixes ? _original.rareAffixes[i] : 0;
    if (_quality != ItemQuality::Set)
    {
        f.setListsMask = 0;
        for (int i = 0; i < 5; ++i)
            f.setLists[i].clear();
    }
    f.setFlag(ItemFields::PersonalizedFlag, _isPersonalized);
    f.personalizedName = _isPersonalized ? _personalizedName.toLatin1() : QByteArray();
    bool isRunewordItem = f.hasFlag(ItemFields::RunewordFlag);
    if (!isRunewordItem)
    {
        f.sockets = _sockets;
        f.setFlag(ItemFields::SocketedFlag, _sockets > 0);
    }

    for (int list = 0; list < 2; ++list)
    {
        ItemStatList stats;
        foreach (const StatRow &row, _rows[list])
        {
            bool isMinimum;
            if (row.expandsDamage && ItemEditor::isDamageStat(row.stat.id, &isMinimum)) // like the game's damage properties
                stats += ItemEditor::damageStats(_base, row.stat.values.value(0), isMinimum);
            else
                stats << row.stat;
        }
        (list ? f.runewordStats : f.mainStats) = ItemEditor::mergedStats(stats, ItemStatList());
    }

    if (!_item || _code != _original.code) // new base: its maximum, with the ethereal changes
    {
        f.setFlag(ItemFields::EtherealFlag, _isEthereal);
        ItemEditor::resetBaseValues(&f, _base);
        if (_item)
            f.variableGraphics = _base->varInvGfx ? qMax(0, f.variableGraphics) : -1;
    }
    else
        ItemEditor::setEthereal(&f, _base, _isEthereal);

    QString reason;
    if (_isPersonalized && !ItemEditor::isValidPersonalizedName(_personalizedName, &reason))
        setError(error, reason);
    else if (_quality == ItemQuality::Unique && !_uniqueId)
        setError(error, tr("Choose a unique item."));
    else if (isRareLike(_quality) && (!_rareNames[0] || !_rareNames[1]))
        setError(error, tr("Choose both words of the name."));
    else if (!isRunewordItem && _sockets < f.insertedItems)
        setError(error, tr("The item has %1 inserted item(s), so it needs at least as many sockets.").arg(f.insertedItems));
    else
        for (int list = 0; list < 2; ++list)
            foreach (const StatRow &row, _rows[list])
                if (!ItemEditor::isStatValid(row.stat, &reason))
                {
                    setError(error, reason);
                    return f;
                }
    return f;
}

ItemInfo *ItemEditorPanel::createItem(QString *error) const
{
    QString reason;
    ItemFields f = fields(&reason);
    if (!reason.isEmpty())
    {
        setError(error, reason);
        return 0;
    }
    return ItemEditor::itemFromFields(f, error);
}

bool ItemEditorPanel::hasChanges() const
{
    if (!_item)
        return true;
    QString error;
    ItemFields f = fields(&error);
    return !error.isEmpty() || ItemEditor::fieldsBits(f) != _item->bitString;
}


// EditItemDialog

EditItemDialog::EditItemDialog(ItemInfo *item, QWidget *parent) : QDialog(parent), _item(item), _previewItem(0), _isValid(false)
{
    setWindowTitle(tr("Edit item"));
    _panel = new ItemEditorPanel(this);
    _isValid = _panel->setItem(item, &_error);

    _imageLabel = new QLabel(this);
    _imageLabel->setAlignment(Qt::AlignCenter);
    _imageLabel->setMinimumHeight(2 * 4 * 28 + 8);
    _imageLabel->setStyleSheet("background-color: black");
    _previewWidget = new PropertiesViewerWidget(this);
    QVBoxLayout *rightLayout = new QVBoxLayout;
    rightLayout->addWidget(_imageLabel);
    rightLayout->addWidget(_previewWidget, 1);
    QHBoxLayout *mainLayout = new QHBoxLayout;
    mainLayout->addWidget(_panel, 3);
    mainLayout->addLayout(rightLayout, 1);

    _messageLabel = new QLabel(this);
    _messageLabel->setWordWrap(true);
    _buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, Qt::Horizontal, this);
    connect(_buttonBox, SIGNAL(accepted()), SLOT(accept()));
    connect(_buttonBox, SIGNAL(rejected()), SLOT(reject()));

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addLayout(mainLayout, 1);
    layout->addWidget(_messageLabel);
    layout->addWidget(_buttonBox);

    connect(_panel, SIGNAL(changed()), SLOT(updatePreview()));
    resizeToScreen(this, 1400, 780);
    updatePreview();
}

EditItemDialog::~EditItemDialog()
{
    _previewWidget->clear();
    delete _previewItem;
}

bool EditItemDialog::isValid(QString *error) const
{
    if (error)
        *error = _error;
    return _isValid;
}

void EditItemDialog::accept()
{
    QString error;
    ItemFields f = _panel->fields(&error);
    if (!error.isEmpty())
    {
        _messageLabel->setText(error);
        setErrorStyle(_messageLabel, true);
        return;
    }
    _result = f;
    QDialog::accept();
}

void EditItemDialog::updatePreview()
{
    QString error;
    ItemInfo *preview = _isValid ? _panel->createItem(&error) : 0;
    if (!_isValid)
        error = _error;
    ItemInfo *old = _previewItem;
    _previewItem = preview;
    _previewWidget->showItem(_previewItem);
    delete old;

    showPicture(_imageLabel, itemImagePath(_previewItem ? _previewItem : _item));
    _messageLabel->setText(error);
    setErrorStyle(_messageLabel, !error.isEmpty());
    _buttonBox->button(QDialogButtonBox::Ok)->setEnabled(_previewItem != 0);
}
