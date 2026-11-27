#include "itemeditordialogs.h"
#include "itemdatabase.h"
#include "itemparser.h"
#include "propertiesviewerwidget.h"
#include "resourcepathmanager.hpp"
#include "helpers.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFile>
#include <QGridLayout>
#include <QIcon>
#include <QPixmap>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QTabWidget>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

#include <algorithm>
#include <climits>


namespace
{
const int kValueFields = 3;
const int kThrowMinDamage = 159, kThrowMaxDamage = 160;
int lastCreateItemTab = 0; // the create dialog opens with the tab used last time

class NumericTreeItem : public QTreeWidgetItem
{
public:
    explicit NumericTreeItem(const QStringList &texts) : QTreeWidgetItem(texts) {}

    virtual bool operator<(const QTreeWidgetItem &other) const
    {
        int column = treeWidget() ? treeWidget()->sortColumn() : 0;
        bool isNumber, isOtherNumber;
        int value = text(column).toInt(&isNumber), otherValue = other.text(column).toInt(&isOtherNumber);
        if (isNumber && isOtherNumber)
            return value < otherValue;
        return text(column).compare(other.text(column), Qt::CaseInsensitive) < 0;
    }
};

// item pictures: the same choice as the storage view (set and unique pictures, variable graphics, then the base picture)
QString existingImagePath(const QString &imageName)
{
    if (imageName.isEmpty())
        return QString();
    QString path = ResourcePathManager::pathForItemImageName(imageName);
    return QFile::exists(path) ? path : QString();
}

QString baseImagePath(const ItemBase *base)
{
    if (!base)
        return QString();
    if (base->varInvGfx && !base->types.isEmpty()) // new items get the first variant
    {
        const QList<QByteArray> &variants = ItemDataBase::ItemTypes()->value(base->types.first()).variableImageNames;
        if (!variants.isEmpty())
            return existingImagePath(QString::fromLatin1(variants.first()));
    }
    return existingImagePath(QString::fromLatin1(base->imageName));
}

QString itemImagePath(ItemInfo *item)
{
    const ItemBase *base = item ? ItemDataBase::Items()->value(item->itemType) : 0;
    if (!base)
        return QString();
    SetOrUniqueItemInfo *info = 0;
    if (item->quality == Enums::ItemQuality::Set)
        info = ItemDataBase::Sets()->value(item->setOrUniqueId);
    else if (item->quality == Enums::ItemQuality::Unique)
        info = ItemDataBase::Uniques()->value(item->setOrUniqueId);
    QString path = info ? existingImagePath(QString::fromLatin1(info->imageName)) : QString();
    if (path.isEmpty() && item->variableGraphicIndex && !base->types.isEmpty())
    {
        const QList<QByteArray> &variants = ItemDataBase::ItemTypes()->value(base->types.first()).variableImageNames;
        if (!variants.isEmpty())
            path = existingImagePath(QString::fromLatin1(variants.value(item->variableGraphicIndex - 1, variants.last())));
    }
    return path.isEmpty() ? existingImagePath(QString::fromLatin1(base->imageName)) : path;
}

// a row of the custom item base list; its picture is loaded when the row is first painted
class BaseTreeItem : public NumericTreeItem
{
public:
    BaseTreeItem(const QStringList &texts, const QString &imagePath) : NumericTreeItem(texts), _imagePath(imagePath) {}

    virtual QVariant data(int column, int role) const
    {
        if (column == 0 && role == Qt::DecorationRole && !_imagePath.isEmpty())
        {
            static QHash<QString, QIcon> icons; // kept for the next dialogs
            QHash<QString, QIcon>::const_iterator it = icons.constFind(_imagePath);
            if (it == icons.constEnd())
                it = icons.insert(_imagePath, QIcon(QPixmap(_imagePath)));
            return it.value();
        }
        return NumericTreeItem::data(column, role);
    }

private:
    QString _imagePath;
};

QTreeWidgetItem *addGroupItem(QTreeWidget *tree, QTreeWidgetItem *parent, int group, const QString &name, const QVector<int> &counts)
{
    if (!counts.value(group))
        return 0;
    QTreeWidgetItem *item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(tree);
    item->setText(0, QString("%1 (%2)").arg(name).arg(counts.value(group)));
    item->setData(0, Qt::UserRole, group);
    return item;
}

QTreeWidget *createTree(const QStringList &headers, QWidget *parent)
{
    QTreeWidget *tree = new QTreeWidget(parent);
    tree->setHeaderLabels(headers);
    tree->setRootIsDecorated(false);
    tree->setUniformRowHeights(true);
    tree->setAllColumnsShowFocus(true);
    tree->setSelectionMode(QAbstractItemView::SingleSelection);
    return tree;
}

void fitColumns(QTreeWidget *tree)
{
    for (int i = 0; i < tree->columnCount() - 1; ++i)
        tree->resizeColumnToContents(i);
}

void filterTree(QTreeWidget *tree, const QString &text)
{
    QString pattern = text.trimmed();
    for (int i = 0; i < tree->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem *item = tree->topLevelItem(i);
        bool matches = pattern.isEmpty();
        for (int column = 0; !matches && column < tree->columnCount(); ++column)
            matches = item->text(column).contains(pattern, Qt::CaseInsensitive);
        item->setHidden(!matches);
    }
}

QString cleanText(const QString &text)
{
    QString s = text;
    ItemDataBase::removeColorCodesFromString(s);
    return s.replace(QLatin1String("\\n"), QLatin1String(" ")).replace(QLatin1Char('\n'), QLatin1Char(' ')).trimmed();
}

QString plainItemName(ItemInfo *item)
{
    QString name = ItemDataBase::completeItemName(item, false);
    return cleanText(name.replace(kHtmlLineBreak, QLatin1String(" - ")));
}

QString valuesText(const ItemStat &stat)
{
    QStringList values;
    foreach (int value, stat.values)
        values << QString::number(value);
    return values.join(QLatin1String(" / "));
}

enum RangeState
{
    NoRange,
    BelowMaximum,
    AtMaximum
};

// the item's roll ranges of the stat's values, "-" for a value without a range
QString rangesText(const StatRanges &ranges, const ItemStat &stat, RangeState *state)
{
    QStringList texts;
    bool hasRange = false, isAtBest = true;
    for (int i = 0; i < stat.values.size(); ++i)
    {
        StatRange range;
        if (ItemEditor::statRange(ranges, stat, i, &range))
        {
            hasRange = true;
            isAtBest = isAtBest && range.isAtBest(stat.values.at(i));
            texts << ItemEditor::rangeText(range);
        }
        else
            texts << QLatin1String("-");
    }
    *state = hasRange ? (isAtBest ? AtMaximum : BelowMaximum) : NoRange;
    return hasRange ? texts.join(QLatin1String(" / ")) : QString();
}

QColor rangeStateColor(RangeState state)
{
    return state == AtMaximum ? QColor(0, 128, 0) : QColor(200, 100, 0); // dark green, dark orange
}

QString runesText(const RunewordTxt *runeword)
{
    QStringList runes;
    foreach (const QByteArray &code, runeword->runes)
    {
        ItemBase *rune = ItemDataBase::Items()->value(code);
        runes << (rune ? cleanText(rune->name) : QString::fromLatin1(code));
    }
    return runes.join(QLatin1String(" + "));
}

QTreeWidgetItem *visibleCurrentItem(QTreeWidget *tree)
{
    QTreeWidgetItem *item = tree->currentItem();
    return item && !item->isHidden() ? item : 0;
}

void setErrorStyle(QLabel *label, bool isError)
{
    label->setStyleSheet(isError ? QLatin1String("color: red") : QString());
}
} // namespace


// ItemEditorDialog

ItemEditorDialog::ItemEditorDialog(ItemInfo *item, QWidget *parent) : QDialog(parent), _item(item)
{
    setWindowTitle(tr("Edit item"));
    ItemEditor::readStats(item, &_originalStats[0], &_originalStats[1]);
    _stats[0] = _originalStats[0];
    _stats[1] = _originalStats[1];
    ItemEditor::statRanges(item, &_ranges[0], &_ranges[1]);

    QLabel *nameLabel = new QLabel(plainItemName(item), this);
    nameLabel->setWordWrap(true);
    QFont boldFont = nameLabel->font();
    boldFont.setBold(true);
    nameLabel->setFont(boldFont);

    // sockets
    int sockets = ItemEditor::socketsCount(item), maxSockets = ItemEditor::maxSockets(item);
    _socketsSpinBox = new QSpinBox(this);
    if (item->isRW)
        _socketsSpinBox->setRange(sockets, sockets);
    else
        _socketsSpinBox->setRange(item->socketablesNumber, qMax(maxSockets, sockets));
    _socketsSpinBox->setValue(sockets);
    _socketsSpinBox->setEnabled(_socketsSpinBox->minimum() < _socketsSpinBox->maximum());

    QString socketsHint = item->isRW ? tr("A runeword needs exactly as many sockets as it has runes.")
                                     : tr("This base item can have up to %1 socket(s) at item level %2. Inserted items: %3.").arg(maxSockets).arg(item->ilvl).arg(item->socketablesNumber);
    QLabel *socketsHintLabel = new QLabel(socketsHint, this);
    socketsHintLabel->setWordWrap(true);

    QGroupBox *socketsBox = new QGroupBox(tr("Sockets"), this);
    QHBoxLayout *socketsLayout = new QHBoxLayout(socketsBox);
    socketsLayout->addWidget(new QLabel(tr("Number of sockets:"), socketsBox));
    socketsLayout->addWidget(_socketsSpinBox);
    socketsLayout->addWidget(socketsHintLabel, 1);

    // property lists
    _listsTabWidget = new QTabWidget(this);
    QStringList headers = QStringList() << tr("ID") << tr("Stat") << tr("Parameter") << tr("Value") << tr("Range") << tr("Description");
    for (int i = 0; i < 2; ++i)
    {
        _statsTrees[i] = createTree(headers, this);
        connect(_statsTrees[i], SIGNAL(currentItemChanged(QTreeWidgetItem *, QTreeWidgetItem *)), SLOT(updateButtons()));
        connect(_statsTrees[i], SIGNAL(itemDoubleClicked(QTreeWidgetItem *, int)), SLOT(editStat()));
        fillTree(i);
    }
    _listsTabWidget->addTab(_statsTrees[0], tr("Item properties"));
    if (item->isRW)
        _listsTabWidget->addTab(_statsTrees[1], tr("Runeword properties"));
    else
        _statsTrees[1]->hide();
    connect(_listsTabWidget, SIGNAL(currentChanged(int)), SLOT(updateButtons()));

    QPushButton *addButton = new QPushButton(tr("Add..."), this);
    _editButton = new QPushButton(tr("Change..."), this);
    _removeButton = new QPushButton(tr("Remove"), this);
    connect(addButton, SIGNAL(clicked()), SLOT(addStat()));
    connect(_editButton, SIGNAL(clicked()), SLOT(editStat()));
    connect(_removeButton, SIGNAL(clicked()), SLOT(removeStat()));

    QHBoxLayout *buttonsLayout = new QHBoxLayout;
    buttonsLayout->addWidget(addButton);
    buttonsLayout->addWidget(_editButton);
    buttonsLayout->addWidget(_removeButton);
    buttonsLayout->addStretch();

    QLabel *hintLabel = new QLabel(tr("Range: the values the property can roll on this item (empty if it isn't one of the item's rolls). "
                                      "Green: the value is at the maximum, orange: it can be higher.") + QLatin1Char('\n')
                                   + tr("Properties shown as 'name = value' are not displayed in the game, Median XL uses them internally. "
                                        "Set bonus lists of set items are kept unchanged."), this);
    hintLabel->setWordWrap(true);

    QGroupBox *propertiesBox = new QGroupBox(tr("Properties"), this);
    QVBoxLayout *propertiesLayout = new QVBoxLayout(propertiesBox);
    propertiesLayout->addWidget(_listsTabWidget);
    propertiesLayout->addLayout(buttonsLayout);
    propertiesLayout->addWidget(hintLabel);

    QDialogButtonBox *buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, Qt::Horizontal, this);
    connect(buttonBox, SIGNAL(accepted()), SLOT(accept()));
    connect(buttonBox, SIGNAL(rejected()), SLOT(reject()));

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addWidget(nameLabel);
    layout->addWidget(socketsBox);
    layout->addWidget(propertiesBox, 1);
    layout->addWidget(buttonBox);

    resize(860, 540);
    updateButtons();
}

int ItemEditorDialog::sockets() const
{
    return _socketsSpinBox->value();
}

bool ItemEditorDialog::hasChanges() const
{
    return sockets() != ItemEditor::socketsCount(_item) || _stats[0] != _originalStats[0] || _stats[1] != _originalStats[1];
}

int ItemEditorDialog::currentList() const
{
    return _listsTabWidget->currentIndex() == 1 ? 1 : 0;
}

void ItemEditorDialog::fillTree(int list)
{
    QTreeWidget *tree = _statsTrees[list];
    tree->clear();
    for (int i = 0; i < _stats[list].size(); ++i)
    {
        const ItemStat &stat = _stats[list].at(i);
        RangeState state;
        QString ranges = rangesText(_ranges[list], stat, &state);
        QStringList texts;
        texts << QString::number(stat.id) << ItemEditor::statName(stat.id) << (ItemEditor::maxStatParam(stat.id) ? QString::number(stat.param) : QString())
              << valuesText(stat) << ranges << ItemEditor::statDescription(stat);
        QTreeWidgetItem *treeItem = new QTreeWidgetItem(tree, texts);
        treeItem->setData(0, Qt::UserRole, i);
        if (state != NoRange)
            for (int column = 3; column <= 4; ++column) // value and range
                treeItem->setForeground(column, rangeStateColor(state));
    }
    fitColumns(tree);
}

void ItemEditorDialog::addStat()
{
    int list = currentList();
    PropertyDialog dialog(this, &_ranges[list]);
    if (dialog.exec() != QDialog::Accepted)
        return;

    _stats[list] << dialog.stat();
    fillTree(list);
    _statsTrees[list]->setCurrentItem(_statsTrees[list]->topLevelItem(_stats[list].size() - 1));
    updateButtons();
}

void ItemEditorDialog::editStat()
{
    int list = currentList();
    QTreeWidgetItem *treeItem = _statsTrees[list]->currentItem();
    if (!treeItem)
        return;

    int index = treeItem->data(0, Qt::UserRole).toInt();
    PropertyDialog dialog(_stats[list].at(index), this, &_ranges[list]);
    if (dialog.exec() != QDialog::Accepted)
        return;

    _stats[list][index] = dialog.stat();
    fillTree(list);
    _statsTrees[list]->setCurrentItem(_statsTrees[list]->topLevelItem(index));
}

void ItemEditorDialog::removeStat()
{
    int list = currentList();
    QTreeWidgetItem *treeItem = _statsTrees[list]->currentItem();
    if (!treeItem)
        return;

    int index = treeItem->data(0, Qt::UserRole).toInt();
    _stats[list].removeAt(index);
    fillTree(list);
    if (!_stats[list].isEmpty())
        _statsTrees[list]->setCurrentItem(_statsTrees[list]->topLevelItem(qMin(index, _stats[list].size() - 1)));
    updateButtons();
}

void ItemEditorDialog::updateButtons()
{
    bool hasSelection = _statsTrees[currentList()]->currentItem() != 0;
    _editButton->setEnabled(hasSelection);
    _removeButton->setEnabled(hasSelection);
}


// PropertyDialog

PropertyDialog::PropertyDialog(QWidget *parent, const StatRanges *ranges) : QDialog(parent), _isRestrictedToRanges(false)
{
    if (ranges)
        _ranges = *ranges;
    init(true);
}

PropertyDialog::PropertyDialog(const ItemStat &stat, QWidget *parent, const StatRanges *ranges, bool isRestrictedToRanges) : QDialog(parent), _isRestrictedToRanges(isRestrictedToRanges)
{
    if (ranges)
        _ranges = *ranges;
    init(false);
    setupForStat(stat.id);
    setStatValues(stat);
    if (_isRestrictedToRanges)
        restrictToRanges();
}

void PropertyDialog::restrictToRanges()
{
    // the range belongs to this param
    _paramSpinBox->setEnabled(false);
    _skillSpinBox->setEnabled(false);
    _levelSpinBox->setEnabled(false);
    _classComboBox->setEnabled(false);

    ItemStat current = stat();
    for (int i = 0; i < _valueSpinBoxes.size() && i < current.values.size(); ++i)
    {
        StatRange range;
        if (ItemEditor::statRange(_ranges, current, i, &range))
        {
            QSpinBox *spinBox = _valueSpinBoxes.at(i);
            int value = spinBox->value(); // setRange() clamps it
            spinBox->setRange(static_cast<int>(qMax(qMin(range.worst, range.best), static_cast<qint64>(spinBox->minimum()))),
                              static_cast<int>(qMin(qMax(range.worst, range.best), static_cast<qint64>(spinBox->maximum()))));
            spinBox->setValue(value);
        }
    }
    bool isItemRange;
    int maximumCharges_ = maximumCharges(&isItemRange);
    if (_hasCharges && isItemRange)
        _chargesSpinBox->setMaximum(maximumCharges_);
    updatePreview();
}

void PropertyDialog::init(bool canChooseProperty)
{
    _statId = -1;
    _paramKind = NoParam;
    _hasCharges = false;
    setWindowTitle(canChooseProperty ? tr("Add property") : tr("Change property"));

    _filterLineEdit = new QLineEdit(this);
    _filterLineEdit->setPlaceholderText(tr("Search by ID, stat name or description"));
    _propertiesTree = createTree(QStringList() << tr("ID") << tr("Stat") << tr("Description"), this);
    _propertiesTree->setSortingEnabled(true);
    for (int id = 0; id < Enums::ItemProperties::End; ++id)
    {
        if (!ItemEditor::isSavableStat(id))
            continue;
        QString description = cleanText(ItemDataBase::Properties()->value(id)->descPositive);
        NumericTreeItem *treeItem = new NumericTreeItem(QStringList() << QString::number(id) << ItemEditor::statName(id) << (description.isEmpty() ? tr("(not displayed)") : description));
        treeItem->setData(0, Qt::UserRole, id);
        _propertiesTree->addTopLevelItem(treeItem);
    }
    _propertiesTree->sortByColumn(0, Qt::AscendingOrder);
    fitColumns(_propertiesTree);
    _propertyLabel = new QLabel(this);
    QFont boldFont = _propertyLabel->font();
    boldFont.setBold(true);
    _propertyLabel->setFont(boldFont);

    _filterLineEdit->setVisible(canChooseProperty);
    _propertiesTree->setVisible(canChooseProperty);
    _propertyLabel->setVisible(!canChooseProperty);
    connect(_filterLineEdit, SIGNAL(textChanged(const QString &)), SLOT(filterProperties(const QString &)));
    connect(_propertiesTree, SIGNAL(currentItemChanged(QTreeWidgetItem *, QTreeWidgetItem *)), SLOT(propertySelected()));

    // parameter and values
    QGroupBox *valuesBox = new QGroupBox(tr("Values"), this);
    QGridLayout *grid = new QGridLayout(valuesBox);
    _paramLabel = new QLabel(tr("Parameter:"), valuesBox);
    _paramSpinBox = new QSpinBox(valuesBox);
    _skillLabel = new QLabel(tr("Skill ID:"), valuesBox);
    _skillSpinBox = new QSpinBox(valuesBox);
    _skillNameLabel = new QLabel(valuesBox);
    _levelLabel = new QLabel(tr("Skill level:"), valuesBox);
    _levelSpinBox = new QSpinBox(valuesBox);
    _classLabel = new QLabel(tr("Class:"), valuesBox);
    _classComboBox = new QComboBox(valuesBox);
    _classComboBox->addItems(Enums::ClassName::classes());
    _chargesLabel = new QLabel(tr("Charges:"), valuesBox);
    _chargesSpinBox = new QSpinBox(valuesBox);
    _chargesSpinBox->setRange(1, 255);

    grid->addWidget(_paramLabel, 0, 0);
    grid->addWidget(_paramSpinBox, 0, 1);
    grid->addWidget(_skillLabel, 1, 0);
    grid->addWidget(_skillSpinBox, 1, 1);
    grid->addWidget(_skillNameLabel, 1, 2, 1, 2);
    grid->addWidget(_levelLabel, 2, 0);
    grid->addWidget(_levelSpinBox, 2, 1);
    grid->addWidget(_classLabel, 3, 0);
    grid->addWidget(_classComboBox, 3, 1);
    grid->addWidget(_chargesLabel, 4, 0);
    grid->addWidget(_chargesSpinBox, 4, 1);
    // Max buttons: column 2, ranges: column 3
    _chargesMaxButton = new QPushButton(tr("Max"), valuesBox);
    _chargesMaxButton->setAutoDefault(false);
    grid->addWidget(_chargesMaxButton, 4, 2);
    connect(_chargesMaxButton, SIGNAL(clicked()), SLOT(setMaximumValue()));
    for (int i = 0; i < kValueFields; ++i)
    {
        QLabel *label = new QLabel(valuesBox), *rangeLabel = new QLabel(valuesBox);
        QSpinBox *spinBox = new QSpinBox(valuesBox);
        QPushButton *maxButton = new QPushButton(tr("Max"), valuesBox);
        maxButton->setAutoDefault(false); // Enter still means OK
        grid->addWidget(label, 5 + i, 0);
        grid->addWidget(spinBox, 5 + i, 1);
        grid->addWidget(maxButton, 5 + i, 2);
        grid->addWidget(rangeLabel, 5 + i, 3);
        _valueLabels << label;
        _valueSpinBoxes << spinBox;
        _rangeLabels << rangeLabel;
        _maxButtons << maxButton;
        connect(spinBox, SIGNAL(valueChanged(int)), SLOT(updatePreview()));
        connect(maxButton, SIGNAL(clicked()), SLOT(setMaximumValue()));
    }
    grid->setColumnStretch(3, 1);
    connect(_paramSpinBox, SIGNAL(valueChanged(int)), SLOT(updatePreview()));
    connect(_skillSpinBox, SIGNAL(valueChanged(int)), SLOT(updatePreview()));
    connect(_levelSpinBox, SIGNAL(valueChanged(int)), SLOT(updatePreview()));
    connect(_chargesSpinBox, SIGNAL(valueChanged(int)), SLOT(updatePreview()));
    connect(_classComboBox, SIGNAL(currentIndexChanged(int)), SLOT(updatePreview()));

    _previewLabel = new QLabel(this);
    _previewLabel->setWordWrap(true);

    _buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, Qt::Horizontal, this);
    connect(_buttonBox, SIGNAL(accepted()), SLOT(accept()));
    connect(_buttonBox, SIGNAL(rejected()), SLOT(reject()));

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addWidget(_filterLineEdit);
    layout->addWidget(_propertiesTree, 1);
    layout->addWidget(_propertyLabel);
    layout->addWidget(valuesBox);
    layout->addWidget(_previewLabel);
    layout->addWidget(_buttonBox);

    resize(700, canChooseProperty ? 620 : 320);
    setupForStat(-1);
}

void PropertyDialog::setupForStat(int statId)
{
    using namespace Enums;
    _statId = ItemEditor::isSavableStat(statId) ? statId : -1;
    ItemPropertyTxt *txt = _statId >= 0 ? ItemDataBase::Properties()->value(_statId) : 0;
    _paramKind = NoParam;
    _hasCharges = _statId == ItemProperties::ChargedSkill;
    if (txt)
    {
        _propertyLabel->setText(QString("%1 %2").arg(_statId).arg(ItemEditor::statName(_statId)));
        if (txt->paramBits)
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
    }

    quint32 maxParam = _statId >= 0 ? ItemEditor::maxStatParam(_statId) : 0;
    int maxSkill = _paramKind == SkillLevelParam ? static_cast<int>(maxParam >> 6) : static_cast<int>(qMin(maxParam, static_cast<quint32>(INT_MAX)));
    _paramSpinBox->setRange(0, static_cast<int>(qMin(maxParam, static_cast<quint32>(INT_MAX))));
    _skillSpinBox->setRange(0, qMax(0, qMin(ItemDataBase::Skills()->size() - 1, maxSkill)));
    _levelSpinBox->setRange(1, 63);

    _paramLabel->setVisible(_paramKind == PlainParam);
    _paramSpinBox->setVisible(_paramKind == PlainParam);
    bool hasSkill = _paramKind == SkillParam || _paramKind == SkillLevelParam;
    _skillLabel->setVisible(hasSkill);
    _skillSpinBox->setVisible(hasSkill);
    _skillNameLabel->setVisible(hasSkill);
    _levelLabel->setVisible(_paramKind == SkillLevelParam);
    _levelSpinBox->setVisible(_paramKind == SkillLevelParam);
    _classLabel->setVisible(_paramKind == ClassParam);
    _classComboBox->setVisible(_paramKind == ClassParam);
    _chargesLabel->setVisible(_hasCharges);
    _chargesSpinBox->setVisible(_hasCharges);
    _chargesMaxButton->setVisible(_hasCharges);

    QList<int> group = txt ? ItemEditor::statGroup(_statId) : QList<int>();
    for (int i = 0; i < kValueFields; ++i)
    {
        bool isVisible = i < group.size() && !_hasCharges;
        _valueLabels.at(i)->setVisible(isVisible);
        _valueSpinBoxes.at(i)->setVisible(isVisible);
        _maxButtons.at(i)->setVisible(isVisible);
        _rangeLabels.at(i)->setVisible(isVisible);
        if (!isVisible)
            continue;
        int memberId = group.at(i);
        int minValue = static_cast<int>(qMax(ItemEditor::minStatValue(memberId), static_cast<qint64>(INT_MIN)));
        int maxValue = static_cast<int>(qMin(ItemEditor::maxStatValue(memberId), static_cast<qint64>(INT_MAX)));
        _valueLabels.at(i)->setText(group.size() > 1 ? ItemEditor::statName(memberId) + ':' : tr("Value:"));
        _valueSpinBoxes.at(i)->setRange(minValue, maxValue);
        _valueSpinBoxes.at(i)->setValue(qBound(minValue, 1, maxValue));
    }
    updatePreview();
}

void PropertyDialog::setStatValues(const ItemStat &stat)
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
    updatePreview();
}

ItemStat PropertyDialog::stat() const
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
    if (_hasCharges)
        result.values << ((_chargesSpinBox->value() << 8) | _chargesSpinBox->value());
    else
        for (int i = 0; i < kValueFields && i < ItemEditor::statGroup(_statId).size(); ++i)
            result.values << _valueSpinBoxes.at(i)->value();
    return result;
}

void PropertyDialog::filterProperties(const QString &text)
{
    filterTree(_propertiesTree, text);
}

void PropertyDialog::propertySelected()
{
    QTreeWidgetItem *treeItem = _propertiesTree->currentItem();
    setupForStat(treeItem ? treeItem->data(0, Qt::UserRole).toInt() : -1);
}

void PropertyDialog::updatePreview()
{
    bool isValid = false;
    if (_statId < 0)
        _previewLabel->setText(tr("Choose a property in the list."));
    else
    {
        if (_paramKind == SkillParam || _paramKind == SkillLevelParam)
        {
            SkillInfo *skill = ItemDataBase::Skills()->value(_skillSpinBox->value());
            _skillNameLabel->setText(skill && !skill->name.isEmpty() ? cleanText(skill->name) : tr("(no name)"));
        }
        QString error;
        ItemStat current = stat();
        isValid = ItemEditor::isStatValid(current, &error);
        _previewLabel->setText(isValid ? tr("In the game: %1").arg(ItemEditor::statDescription(current)) : error);
    }
    setErrorStyle(_previewLabel, !isValid && _statId >= 0);
    _buttonBox->button(QDialogButtonBox::Ok)->setEnabled(isValid);
    updateRangeLabels();
}

void PropertyDialog::updateRangeLabels()
{
    QList<int> group = _statId >= 0 ? ItemEditor::statGroup(_statId) : QList<int>();
    ItemStat current = _statId >= 0 ? stat() : ItemStat();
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

        QString text = tr("the editor allows %1 to %2").arg(ItemEditor::minStatValue(group.at(i))).arg(ItemEditor::maxStatValue(group.at(i)));
        StatRange range;
        if (ItemEditor::statRange(_ranges, current, i, &range))
        {
            text = _isRestrictedToRanges ? tr("On this item: %1, maximum %2").arg(ItemEditor::rangeText(range)).arg(range.best)
                                         : tr("On this item: %1, maximum %2 (%3)").arg(ItemEditor::rangeText(range)).arg(range.best).arg(text);
            label->setStyleSheet(QString("color: %1").arg(rangeStateColor(range.isAtBest(current.values.value(i)) ? AtMaximum : BelowMaximum).name()));
        }
        else
        {
            text[0] = text.at(0).toUpper();
            label->setStyleSheet(QString());
        }
        label->setText(text);
    }

    if (_hasCharges)
    {
        bool isItemRange;
        int maximum = maximumCharges(&isItemRange);
        _chargesMaxButton->setToolTip(isItemRange ? tr("Sets %1 charges, the maximum on this item").arg(maximum) : tr("Sets %1 charges, the highest number the editor allows").arg(maximum));
    }
}

int PropertyDialog::maximumValue(int field, bool *isItemRange) const
{
    QSpinBox *spinBox = _valueSpinBoxes.at(field);
    StatRange range;
    *isItemRange = _statId >= 0 && ItemEditor::statRange(_ranges, stat(), field, &range);
    if (!*isItemRange)
        return spinBox->maximum();
    return static_cast<int>(qBound(static_cast<qint64>(spinBox->minimum()), range.best, static_cast<qint64>(spinBox->maximum())));
}

int PropertyDialog::maximumCharges(bool *isItemRange) const
{
    StatRange range;
    *isItemRange = _hasCharges && ItemEditor::statRange(_ranges, stat(), 0, &range) && ((range.best >> 8) & 255) > 0; // value is max charges << 8 + charges
    return *isItemRange ? static_cast<int>((range.best >> 8) & 255) : _chargesSpinBox->maximum();
}

void PropertyDialog::setMaximumValue()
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


// CreateItemDialog

CreateItemDialog::CreateItemDialog(QWidget *parent, bool isPlacedAtCell) : QDialog(parent), _item(0), _imageLabel(0), _customGroupsTree(0), _customBasesTree(0), _customStatsTree(0),
    _customBasesFilter(0), _customStatsFilter(0), _customStatsLabel(0), _isFillingCustomStats(false)
{
    setWindowTitle(tr("Create item"));
    _tabWidget = new QTabWidget(this);

    // set items
    QWidget *setItemsTab = new QWidget(_tabWidget);
    QLineEdit *setItemsFilter = new QLineEdit(setItemsTab);
    setItemsFilter->setPlaceholderText(tr("Search by ID, name, set or base item"));
    _setItemsTree = createTree(QStringList() << tr("ID") << tr("Name") << tr("Set") << tr("Base item") << tr("Required level"), setItemsTab);
    _setItemsTree->setSortingEnabled(true);
    for (QHash<uint, SetItemTxt *>::const_iterator it = ItemDataBase::SetItemsTxt()->constBegin(); it != ItemDataBase::SetItemsTxt()->constEnd(); ++it)
    {
        SetItemInfo *setItem = ItemDataBase::Sets()->value(it.key());
        ItemBase *base = ItemDataBase::Items()->value(it.value()->itemCode);
        if (!setItem || !base || !base->hasEditorData)
            continue;
        NumericTreeItem *treeItem = new NumericTreeItem(QStringList() << QString::number(it.key()) << cleanText(setItem->itemName) << cleanText(setItem->setName)
                                                                      << cleanText(base->name) << QString::number(it.value()->lvlReq));
        treeItem->setData(0, Qt::UserRole, it.key());
        _setItemsTree->addTopLevelItem(treeItem);
    }
    _setItemsTree->sortByColumn(0, Qt::AscendingOrder);
    fitColumns(_setItemsTree);
    QVBoxLayout *setItemsLayout = new QVBoxLayout(setItemsTab);
    setItemsLayout->addWidget(setItemsFilter);
    setItemsLayout->addWidget(_setItemsTree);

    // runewords
    QWidget *runewordsTab = new QWidget(_tabWidget);
    QLineEdit *runewordsFilter = new QLineEdit(runewordsTab);
    runewordsFilter->setPlaceholderText(tr("Search by ID, name, rune or item type"));
    _runewordsTree = createTree(QStringList() << tr("ID") << tr("Name") << tr("Runes") << tr("Item types"), runewordsTab);
    _runewordsTree->setSortingEnabled(true);
    const QList<RunewordTxt *> &runewords = *ItemDataBase::RunewordsTxt();
    for (int i = 0; i < runewords.size(); ++i)
    {
        RunewordTxt *runeword = runewords.at(i);
        if (!runeword->isComplete || runeword->runes.isEmpty() || runeword->runes.contains(ItemDataBase::kJewelType))
            continue;
        QStringList types;
        foreach (const QByteArray &type, runeword->allowedTypes)
            types << QString::fromLatin1(type);
        QString typesText = types.join(QLatin1String(", "));
        if (!runeword->excludedTypes.isEmpty())
        {
            QStringList excluded;
            foreach (const QByteArray &type, runeword->excludedTypes)
                excluded << QString::fromLatin1(type);
            typesText += tr(" (not %1)").arg(excluded.join(QLatin1String(", ")));
        }
        NumericTreeItem *treeItem = new NumericTreeItem(QStringList() << QString::number(runeword->index) << ItemEditor::runewordName(runeword) << runesText(runeword) << typesText);
        treeItem->setData(0, Qt::UserRole, i);
        _runewordsTree->addTopLevelItem(treeItem);
    }
    _runewordsTree->sortByColumn(0, Qt::AscendingOrder);
    fitColumns(_runewordsTree);
    _baseComboBox = new QComboBox(runewordsTab);
    QHBoxLayout *baseLayout = new QHBoxLayout;
    baseLayout->addWidget(new QLabel(tr("Base item:"), runewordsTab));
    baseLayout->addWidget(_baseComboBox, 1);
    QVBoxLayout *runewordsLayout = new QVBoxLayout(runewordsTab);
    runewordsLayout->addWidget(runewordsFilter);
    runewordsLayout->addWidget(_runewordsTree);
    runewordsLayout->addLayout(baseLayout);

    _tabWidget->addTab(setItemsTab, tr("Set item"));
    _tabWidget->addTab(runewordsTab, tr("Runeword"));
    _tabWidget->addTab(createCustomItemTab(), tr("Custom item"));

    _ilvlSpinBox = new QSpinBox(this);
    _ilvlSpinBox->setRange(1, ItemEditor::MaxItemLevel);
    _ilvlSpinBox->setValue(99);
    QHBoxLayout *ilvlLayout = new QHBoxLayout;
    ilvlLayout->addWidget(new QLabel(tr("Item level:"), this));
    ilvlLayout->addWidget(_ilvlSpinBox);
    ilvlLayout->addStretch();

    QString placementHint = isPlacedAtCell ? tr("The item is placed at the cell you clicked, or in the first free space of the current storage if it doesn't fit there.")
                                           : tr("The item is placed in the first free space of the current storage.");
    _setAndRunewordHint = tr("Every property gets its best value.") + QLatin1Char(' ') + placementHint;
    _customItemHint = tr("The item is made as a magic (blue) item without prefix and suffix names, with the base's automatic property. "
                         "Checked properties start at the maximum; double-click one to change its value within the range.") + QLatin1Char(' ') + placementHint;
    _hintLabel = new QLabel(_setAndRunewordHint, this);
    _hintLabel->setWordWrap(true);

    QVBoxLayout *leftLayout = new QVBoxLayout;
    leftLayout->addWidget(_tabWidget, 1);
    leftLayout->addLayout(ilvlLayout);
    leftLayout->addWidget(_hintLabel);

    _imageLabel = new QLabel(this);
    _imageLabel->setAlignment(Qt::AlignCenter);
    _imageLabel->setMinimumHeight(2 * 4 * 28 + 8); // the tallest pictures (4 cells) at twice the size
    _imageLabel->setStyleSheet("background-color: black");
    _previewWidget = new PropertiesViewerWidget(this);
    QVBoxLayout *rightLayout = new QVBoxLayout;
    rightLayout->addWidget(_imageLabel);
    rightLayout->addWidget(_previewWidget, 1);
    QHBoxLayout *mainLayout = new QHBoxLayout;
    mainLayout->addLayout(leftLayout, 3);
    mainLayout->addLayout(rightLayout, 2);

    _messageLabel = new QLabel(this);
    _messageLabel->setWordWrap(true);
    _buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, Qt::Horizontal, this);
    _buttonBox->button(QDialogButtonBox::Ok)->setText(tr("Create"));
    connect(_buttonBox, SIGNAL(accepted()), SLOT(accept()));
    connect(_buttonBox, SIGNAL(rejected()), SLOT(reject()));

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addLayout(mainLayout, 1);
    layout->addWidget(_messageLabel);
    layout->addWidget(_buttonBox);

    connect(setItemsFilter, SIGNAL(textChanged(const QString &)), SLOT(filterSetItems(const QString &)));
    connect(runewordsFilter, SIGNAL(textChanged(const QString &)), SLOT(filterRunewords(const QString &)));
    connect(_setItemsTree, SIGNAL(currentItemChanged(QTreeWidgetItem *, QTreeWidgetItem *)), SLOT(updatePreview()));
    connect(_runewordsTree, SIGNAL(currentItemChanged(QTreeWidgetItem *, QTreeWidgetItem *)), SLOT(runewordSelected()));
    connect(_baseComboBox, SIGNAL(currentIndexChanged(int)), SLOT(updatePreview()));
    connect(_ilvlSpinBox, SIGNAL(valueChanged(int)), SLOT(runewordSelected()));
    connect(_ilvlSpinBox, SIGNAL(valueChanged(int)), SLOT(customBaseSelected())); // the possible properties depend on the item level
    connect(_tabWidget, SIGNAL(currentChanged(int)), SLOT(tabChanged(int)));

    resize(1150, 720);
    _tabWidget->setCurrentIndex(lastCreateItemTab);
    tabChanged(_tabWidget->currentIndex());
}

CreateItemDialog::~CreateItemDialog()
{
    _previewWidget->clear();
    delete _item;
}

ItemInfo *CreateItemDialog::takeItem()
{
    ItemInfo *item = _item;
    _item = 0;
    _previewWidget->clear();
    return item;
}

void CreateItemDialog::filterSetItems(const QString &text)
{
    filterTree(_setItemsTree, text);
}

void CreateItemDialog::filterRunewords(const QString &text)
{
    filterTree(_runewordsTree, text);
}

void CreateItemDialog::runewordSelected()
{
    QByteArray previousCode = _baseComboBox->itemData(_baseComboBox->currentIndex()).toByteArray();
    _baseComboBox->blockSignals(true);
    _baseComboBox->clear();
    QTreeWidgetItem *treeItem = visibleCurrentItem(_runewordsTree);
    RunewordTxt *runeword = treeItem ? ItemDataBase::RunewordsTxt()->value(treeItem->data(0, Qt::UserRole).toInt()) : 0;
    if (runeword)
    {
        QList<QPair<QString, QByteArray> > bases;
        for (QHash<QByteArray, ItemBase *>::const_iterator it = ItemDataBase::Items()->constBegin(); it != ItemDataBase::Items()->constEnd(); ++it)
        {
            const ItemBase *base = it.value();
            if (base->hasEditorData && !base->questId && ItemEditor::maxSockets(base, _ilvlSpinBox->value()) >= runeword->runes.size()
                && ItemParser::itemTypesInheritFromTypes(base->types, runeword->allowedTypes)
                && (runeword->excludedTypes.isEmpty() || !ItemParser::itemTypesInheritFromTypes(base->types, runeword->excludedTypes)))
                bases << qMakePair(QString("%1 [%2]").arg(cleanText(base->name), QString::fromLatin1(it.key())), it.key());
        }
        std::sort(bases.begin(), bases.end());
        for (int i = 0; i < bases.size(); ++i)
            _baseComboBox->addItem(bases.at(i).first, bases.at(i).second);
        int previousIndex = _baseComboBox->findData(previousCode);
        if (previousIndex >= 0)
            _baseComboBox->setCurrentIndex(previousIndex);
    }
    _baseComboBox->blockSignals(false);
    updatePreview();
}

void CreateItemDialog::updatePreview()
{
    ItemInfo *newItem = 0;
    QString error;
    QStringList warnings;
    switch (_tabWidget->currentIndex())
    {
    case SetItemTab:
        if (QTreeWidgetItem *treeItem = visibleCurrentItem(_setItemsTree))
            newItem = ItemEditor::createSetItem(treeItem->data(0, Qt::UserRole).toInt(), _ilvlSpinBox->value(), &error, &warnings);
        else
            error = tr("Choose a set item.");
        break;
    case RunewordTab:
    {
        QTreeWidgetItem *treeItem = visibleCurrentItem(_runewordsTree);
        RunewordTxt *runeword = treeItem ? ItemDataBase::RunewordsTxt()->value(treeItem->data(0, Qt::UserRole).toInt()) : 0;
        QByteArray code = _baseComboBox->itemData(_baseComboBox->currentIndex()).toByteArray();
        if (!runeword)
            error = tr("Choose a runeword.");
        else if (code.isEmpty())
            error = tr("No base item can have this runeword at this item level.");
        else if ((newItem = ItemEditor::createBaseItem(code, _ilvlSpinBox->value(), &error, &warnings)) && !ItemEditor::makeRuneword(newItem, runeword, &error, &warnings))
        {
            delete newItem;
            newItem = 0;
        }
        break;
    }
    case CustomItemTab:
        if (_customBaseCode.isEmpty())
            error = tr("Choose a base item.");
        else
            newItem = ItemEditor::createCustomItem(_customBaseCode, _ilvlSpinBox->value(), checkedCustomStats(), &error, &warnings);
        break;
    default:
        break;
    }

    ItemInfo *oldItem = _item;
    _item = newItem;
    _previewWidget->showItem(_item);
    delete oldItem;

    _messageLabel->setText(_item ? warnings.join(QLatin1String("\n")) : error);
    setErrorStyle(_messageLabel, !_item);
    _buttonBox->button(QDialogButtonBox::Ok)->setEnabled(_item != 0);
    updateItemImage();
}

void CreateItemDialog::tabChanged(int tab)
{
    lastCreateItemTab = tab;
    _hintLabel->setText(tab == CustomItemTab ? _customItemHint : _setAndRunewordHint);
    updatePreview();
}

QWidget *CreateItemDialog::createCustomItemTab()
{
    QWidget *tab = new QWidget(_tabWidget);
    QSplitter *splitter = new QSplitter(Qt::Vertical, tab);
    splitter->setChildrenCollapsible(false);

    // base items: groups on the left, bases with pictures on the right; quest and special items are listed but can't be made
    QWidget *basesWidget = new QWidget(splitter);
    _customBasesFilter = new QLineEdit(basesWidget);
    _customBasesFilter->setPlaceholderText(tr("Search base items by name, code or item type"));
    _customBasesTree = createTree(QStringList() << tr("Base item") << tr("Code") << tr("Item type") << tr("Required level") << tr("Note"), basesWidget);
    _customBasesTree->setIconSize(QSize(28, 28));
    _customBasesTree->setSortingEnabled(true);
    QVector<int> groupCounts(BaseGroupsCount, 0);
    QColor questColor(160, 110, 0); // dark gold, quest items have gold names in the game
    for (QHash<QByteArray, ItemBase *>::const_iterator it = ItemDataBase::Items()->constBegin(); it != ItemDataBase::Items()->constEnd(); ++it)
    {
        const ItemBase *base = it.value();
        QString reason;
        bool canCreate = ItemEditor::canCreateCustomItem(base, &reason), isQuest = ItemEditor::isQuestBase(base);
        if (!canCreate && !(isQuest && base->hasEditorData && !base->isCompactSave))
            continue;

        int groups = baseGroups(base);
        for (int group = 0; group < BaseGroupsCount; ++group)
            if (groups & (1 << group))
                ++groupCounts[group];
        BaseTreeItem *treeItem = new BaseTreeItem(QStringList() << cleanText(base->name) << QString::fromLatin1(it.key())
                                                                << (base->types.isEmpty() ? QString() : QString::fromLatin1(base->types.first()))
                                                                << QString::number(base->levelReq) << (isQuest ? tr("Quest") : QString()), baseImagePath(base));
        treeItem->setData(0, Qt::UserRole, QString::fromLatin1(it.key()));
        treeItem->setData(0, Qt::UserRole + 1, groups);
        if (isQuest)
        {
            for (int column = 0; column < _customBasesTree->columnCount(); ++column)
            {
                treeItem->setForeground(column, questColor);
                treeItem->setToolTip(column, reason);
            }
        }
        _customBasesTree->addTopLevelItem(treeItem);
    }
    _customBasesTree->sortByColumn(0, Qt::AscendingOrder);
    fitColumns(_customBasesTree);

    _customGroupsTree = createTree(QStringList() << tr("Group"), basesWidget);
    _customGroupsTree->setRootIsDecorated(true);
    createCustomGroups(groupCounts);
    _customGroupsTree->resizeColumnToContents(0);
    _customGroupsTree->setMinimumWidth(_customGroupsTree->columnWidth(0) + _customGroupsTree->style()->pixelMetric(QStyle::PM_ScrollBarExtent) + 8);

    QSplitter *basesSplitter = new QSplitter(Qt::Horizontal, basesWidget);
    basesSplitter->setChildrenCollapsible(false);
    basesSplitter->addWidget(_customGroupsTree);
    basesSplitter->addWidget(_customBasesTree);
    basesSplitter->setStretchFactor(0, 1);
    basesSplitter->setStretchFactor(1, 4);
    QVBoxLayout *basesLayout = new QVBoxLayout(basesWidget);
    basesLayout->setContentsMargins(0, 0, 0, 0);
    basesLayout->addWidget(_customBasesFilter);
    basesLayout->addWidget(basesSplitter, 1);

    // properties
    QWidget *statsWidget = new QWidget(splitter);
    _customStatsLabel = new QLabel(tr("Choose a base item."), statsWidget);
    _customStatsLabel->setWordWrap(true);
    _customStatsFilter = new QLineEdit(statsWidget);
    _customStatsFilter->setPlaceholderText(tr("Search properties"));
    _customStatsTree = createTree(QStringList() << tr("Property") << tr("ID") << tr("Stat") << tr("Value") << tr("Range"), statsWidget);
    _customStatsTree->setSortingEnabled(true);
    _customStatsTree->sortByColumn(1, Qt::AscendingOrder);
    QPushButton *changeButton = new QPushButton(tr("Change value..."), statsWidget);
    QPushButton *maximumButton = new QPushButton(tr("Checked ones to maximum"), statsWidget);
    QPushButton *otherButton = new QPushButton(tr("Add other property..."), statsWidget);
    otherButton->setToolTip(tr("Adds any property with any value, also one that can't roll on this base"));
    QHBoxLayout *buttonsLayout = new QHBoxLayout;
    buttonsLayout->addWidget(changeButton);
    buttonsLayout->addWidget(maximumButton);
    buttonsLayout->addWidget(otherButton);
    buttonsLayout->addStretch();
    QVBoxLayout *statsLayout = new QVBoxLayout(statsWidget);
    statsLayout->setContentsMargins(0, 0, 0, 0);
    statsLayout->addWidget(_customStatsLabel);
    statsLayout->addWidget(_customStatsFilter);
    statsLayout->addWidget(_customStatsTree, 1);
    statsLayout->addLayout(buttonsLayout);

    splitter->addWidget(basesWidget);
    splitter->addWidget(statsWidget);
    splitter->setStretchFactor(0, 2);
    splitter->setStretchFactor(1, 3);
    QVBoxLayout *layout = new QVBoxLayout(tab);
    layout->addWidget(splitter);

    connect(_customBasesFilter, SIGNAL(textChanged(const QString &)), SLOT(filterCustomBases()));
    connect(_customGroupsTree, SIGNAL(currentItemChanged(QTreeWidgetItem *, QTreeWidgetItem *)), SLOT(filterCustomBases()));
    connect(_customBasesTree, SIGNAL(currentItemChanged(QTreeWidgetItem *, QTreeWidgetItem *)), SLOT(customBaseSelected()));
    connect(_customStatsFilter, SIGNAL(textChanged(const QString &)), SLOT(filterCustomStats(const QString &)));
    connect(_customStatsTree, SIGNAL(itemChanged(QTreeWidgetItem *, int)), SLOT(customStatChanged(QTreeWidgetItem *, int)));
    connect(_customStatsTree, SIGNAL(itemDoubleClicked(QTreeWidgetItem *, int)), SLOT(changeCustomStat()));
    connect(changeButton, SIGNAL(clicked()), SLOT(changeCustomStat()));
    connect(maximumButton, SIGNAL(clicked()), SLOT(setCheckedCustomStatsToMaximum()));
    connect(otherButton, SIGNAL(clicked()), SLOT(addOtherCustomStat()));
    return tab;
}

bool CreateItemDialog::selectCustomBase(const QByteArray &itemCode)
{
    for (int i = 0; i < _customBasesTree->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem *treeItem = _customBasesTree->topLevelItem(i);
        if (treeItem->data(0, Qt::UserRole).toString().toLatin1() == itemCode)
        {
            _customBasesTree->setCurrentItem(treeItem);
            return true;
        }
    }
    return false;
}

ItemStatList CreateItemDialog::checkedCustomStats() const
{
    const ItemBase *base = ItemDataBase::Items()->value(_customBaseCode);
    ItemStatList stats;
    foreach (const CustomStatRow &row, _customRows)
    {
        if (!row.isChecked)
            continue;
        bool isMinimum;
        if (!row.isExtra && ItemEditor::isDamageStat(row.stat.id, &isMinimum)) // the damage stats that fit the base, like the game's damage properties
            stats += ItemEditor::damageStats(base, row.stat.values.value(0), isMinimum);
        else
            stats << row.stat;
    }
    return stats;
}

int CreateItemDialog::baseGroups(const ItemBase *base)
{
    int groups = 1 << AllGroup;
    if (!base)
        return groups;
    const QList<QByteArray> &types = base->types;
    if (ItemParser::itemTypesInheritFromType(types, "weap"))
        groups |= (1 << WeaponsGroup) | (1 << (base->is2h ? TwoHandedGroup : OneHandedGroup));
    if (ItemParser::itemTypesInheritFromType(types, "armo"))
    {
        static const char *const armorTypes[] = { "helm", "tors", "shld", "glov", "boot", "belt" };
        static const int armorGroups[] = { HelmsGroup, BodyArmorGroup, ShieldsGroup, GlovesGroup, BootsGroup, BeltsGroup };
        int armorGroup = OtherArmorGroup;
        for (int i = 0; i < 6 && armorGroup == OtherArmorGroup; ++i)
            if (ItemParser::itemTypesInheritFromType(types, armorTypes[i]))
                armorGroup = armorGroups[i];
        groups |= (1 << ArmorGroup) | (1 << armorGroup);
    }
    static const char *const miscTypes[] = { "ring", "amul", "char", "jewl" };
    static const int miscGroups[] = { RingsGroup, AmuletsGroup, CharmsGroup, JewelsGroup };
    for (int i = 0; i < 4; ++i)
        if (ItemParser::itemTypesInheritFromType(types, miscTypes[i]))
            groups |= 1 << miscGroups[i];
    if (groups == (1 << AllGroup))
        groups |= 1 << OtherGroup;
    if (ItemEditor::isQuestBase(base))
        groups |= 1 << QuestGroup;
    return groups;
}

void CreateItemDialog::createCustomGroups(const QVector<int> &counts)
{
    QTreeWidget *tree = _customGroupsTree;
    QTreeWidgetItem *all = addGroupItem(tree, 0, AllGroup, tr("All items"), counts);
    if (QTreeWidgetItem *weapons = addGroupItem(tree, 0, WeaponsGroup, tr("Weapons"), counts))
    {
        addGroupItem(tree, weapons, OneHandedGroup, tr("One-handed"), counts);
        addGroupItem(tree, weapons, TwoHandedGroup, tr("Two-handed"), counts);
    }
    if (QTreeWidgetItem *armor = addGroupItem(tree, 0, ArmorGroup, tr("Armor"), counts))
    {
        addGroupItem(tree, armor, HelmsGroup, tr("Helms"), counts);
        addGroupItem(tree, armor, BodyArmorGroup, tr("Body armor"), counts);
        addGroupItem(tree, armor, ShieldsGroup, tr("Shields"), counts);
        addGroupItem(tree, armor, GlovesGroup, tr("Gloves"), counts);
        addGroupItem(tree, armor, BootsGroup, tr("Boots"), counts);
        addGroupItem(tree, armor, BeltsGroup, tr("Belts"), counts);
        addGroupItem(tree, armor, OtherArmorGroup, tr("Other armor"), counts);
    }
    addGroupItem(tree, 0, RingsGroup, tr("Rings"), counts);
    addGroupItem(tree, 0, AmuletsGroup, tr("Amulets"), counts);
    addGroupItem(tree, 0, CharmsGroup, tr("Charms"), counts);
    addGroupItem(tree, 0, JewelsGroup, tr("Jewels"), counts);
    if (QTreeWidgetItem *quest = addGroupItem(tree, 0, QuestGroup, tr("Quest items"), counts))
        quest->setToolTip(0, tr("Quest and special items (the game's quest column); they are listed to show what they are, but can't be made here"));
    addGroupItem(tree, 0, OtherGroup, tr("Other"), counts);
    tree->expandAll();
    tree->setCurrentItem(all);
}

bool CreateItemDialog::selectCustomGroup(int group)
{
    QTreeWidgetItemIterator it(_customGroupsTree);
    for (; *it; ++it)
    {
        if ((*it)->data(0, Qt::UserRole).toInt() == group)
        {
            _customGroupsTree->setCurrentItem(*it);
            return true;
        }
    }
    return false;
}

void CreateItemDialog::applyCustomBaseFilter()
{
    QTreeWidgetItem *groupItem = _customGroupsTree->currentItem();
    int group = groupItem ? groupItem->data(0, Qt::UserRole).toInt() : static_cast<int>(AllGroup);
    QString pattern = _customBasesFilter->text().trimmed();
    for (int i = 0; i < _customBasesTree->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem *treeItem = _customBasesTree->topLevelItem(i);
        bool isShown = treeItem->data(0, Qt::UserRole + 1).toInt() & (1 << group);
        if (isShown && !pattern.isEmpty())
        {
            isShown = false;
            for (int column = 0; !isShown && column < _customBasesTree->columnCount(); ++column)
                isShown = treeItem->text(column).contains(pattern, Qt::CaseInsensitive);
        }
        treeItem->setHidden(!isShown);
    }
}

void CreateItemDialog::updateItemImage()
{
    QString path = itemImagePath(_item);
    if (path.isEmpty() && _tabWidget->currentIndex() == CustomItemTab) // a base that can't be made still shows its picture
        path = baseImagePath(ItemDataBase::Items()->value(_customBaseCode));
    QPixmap pixmap(path);
    if (pixmap.isNull())
        _imageLabel->clear();
    else
        _imageLabel->setPixmap(pixmap.scaled(pixmap.size() * 2, Qt::KeepAspectRatio, Qt::FastTransformation)); // twice the inventory size, sharp pixels
}

void CreateItemDialog::filterCustomStats(const QString &text)
{
    filterTree(_customStatsTree, text);
}

void CreateItemDialog::customBaseSelected()
{
    QTreeWidgetItem *treeItem = _customBasesTree->currentItem();
    _customBaseCode = treeItem ? treeItem->data(0, Qt::UserRole).toString().toLatin1() : QByteArray();
    const ItemBase *base = ItemDataBase::Items()->value(_customBaseCode);
    int ilvl = _ilvlSpinBox->value();
    _customRanges = ItemEditor::possibleStatRanges(base, ilvl);
    fillCustomStats();

    if (!base)
        _customStatsLabel->setText(tr("Choose a base item."));
    else if (ItemEditor::isQuestBase(base))
        _customStatsLabel->setText(tr("%1 is a quest or special item, so it can't be made here.").arg(cleanText(base->name)));
    else if (_customRanges.isEmpty())
        _customStatsLabel->setText(tr("No magic prefix or suffix can roll on %1 at item level %2. Use \"Add other property...\" to add any property.").arg(cleanText(base->name)).arg(ilvl));
    else
        _customStatsLabel->setText(tr("Properties that magic prefixes and suffixes can roll on %1 at item level %2, with the range from the lowest to the highest roll. "
                                      "Check the ones the item gets:").arg(cleanText(base->name)).arg(ilvl));
    updatePreview();
}

void CreateItemDialog::fillCustomStats()
{
    // keep the user's choices: checked rows that are still possible (values kept in the new range) and the added rows
    QMap<QPair<int, quint32>, ItemStat> checkedStats;
    QList<CustomStatRow> extraRows;
    foreach (const CustomStatRow &row, _customRows)
    {
        if (row.isExtra)
            extraRows << row;
        else if (row.isChecked)
            checkedStats.insert(qMakePair(row.stat.id, row.stat.param), row.stat);
    }

    _customRows.clear();
    for (StatRanges::const_iterator it = _customRanges.constBegin(); it != _customRanges.constEnd(); ++it)
    {
        int statId = it.key().first, firstId = ItemEditor::statGroupFirst(statId);
        if (firstId != statId && _customRanges.contains(qMakePair(firstId, 0u)))
            continue; // a value of the first stat's row
        bool isMinimum;
        if (ItemEditor::isDamageStat(statId, &isMinimum))
        {
            // one row for each end of the damage: the first of the 1-hand, 2-hand and throw damage stats, the others are added with it like the game does
            static const int minimumIds[] = { Enums::ItemProperties::MinimumDamage, Enums::ItemProperties::MinimumDamageSecondary, kThrowMinDamage };
            static const int maximumIds[] = { Enums::ItemProperties::MaximumDamage, Enums::ItemProperties::MaximumDamageSecondary, kThrowMaxDamage };
            const int *ids = isMinimum ? minimumIds : maximumIds;
            int rowId = statId;
            for (int i = 2; i >= 0; --i)
                if (_customRanges.contains(qMakePair(ids[i], 0u)))
                    rowId = ids[i];
            if (rowId != statId)
                continue;
        }

        CustomStatRow row;
        row.stat = ItemStat(statId, it.key().second, QList<int>());
        QMap<QPair<int, quint32>, ItemStat>::const_iterator checked = checkedStats.constFind(it.key());
        row.isChecked = checked != checkedStats.constEnd();
        QList<int> group = ItemEditor::statGroup(statId);
        for (int i = 0; i < group.size(); ++i)
        {
            StatRange range;
            bool hasRange = ItemEditor::statRange(_customRanges, row.stat, i, &range);
            qint64 value = hasRange ? range.best : 0; // new rows start at the maximum
            if (row.isChecked && i < checked->values.size())
            {
                value = checked->values.at(i);
                if (hasRange)
                    value = qBound(qMin(range.worst, range.best), value, qMax(range.worst, range.best));
            }
            row.stat.values << static_cast<int>(value);
        }
        _customRows << row;
    }
    _customRows += extraRows;

    _isFillingCustomStats = true;
    _customStatsTree->setSortingEnabled(false);
    _customStatsTree->clear();
    for (int i = 0; i < _customRows.size(); ++i)
        addCustomStatTreeItem(i);
    _customStatsTree->setSortingEnabled(true);
    fitColumns(_customStatsTree);
    filterTree(_customStatsTree, _customStatsFilter->text());
    _isFillingCustomStats = false;
}

QTreeWidgetItem *CreateItemDialog::addCustomStatTreeItem(int row)
{
    bool wasFilling = _isFillingCustomStats;
    _isFillingCustomStats = true;
    NumericTreeItem *treeItem = new NumericTreeItem(QStringList());
    treeItem->setFlags(treeItem->flags() | Qt::ItemIsUserCheckable);
    treeItem->setData(0, Qt::UserRole, row);
    _customStatsTree->addTopLevelItem(treeItem);
    updateCustomStatRow(row);
    _isFillingCustomStats = wasFilling;
    return treeItem;
}

void CreateItemDialog::updateCustomStatRow(int row)
{
    QTreeWidgetItem *treeItem = 0;
    for (int i = 0; i < _customStatsTree->topLevelItemCount() && !treeItem; ++i)
        if (_customStatsTree->topLevelItem(i)->data(0, Qt::UserRole).toInt() == row)
            treeItem = _customStatsTree->topLevelItem(i);
    if (!treeItem)
        return;

    bool wasFilling = _isFillingCustomStats;
    _isFillingCustomStats = true;
    const CustomStatRow &customRow = _customRows.at(row);
    const ItemStat &stat = customRow.stat;
    RangeState state = NoRange;
    QString ranges = customRow.isExtra ? tr("(added)") : rangesText(_customRanges, stat, &state);
    QString values = stat.id == Enums::ItemProperties::ChargedSkill ? tr("%n charge(s)", 0, (stat.values.value(0) >> 8) & 255) : valuesText(stat);
    treeItem->setText(0, ItemEditor::statDescription(stat));
    treeItem->setText(1, QString::number(stat.id));
    treeItem->setText(2, ItemEditor::statName(stat.id) + (ItemEditor::maxStatParam(stat.id) ? QString("[%1]").arg(stat.param) : QString()));
    treeItem->setText(3, values);
    treeItem->setText(4, ranges);
    treeItem->setCheckState(0, customRow.isChecked ? Qt::Checked : Qt::Unchecked);
    for (int column = 3; column <= 4; ++column) // value and range: green at the maximum, orange below
    {
        if (state == NoRange)
            treeItem->setData(column, Qt::ForegroundRole, QVariant());
        else
            treeItem->setForeground(column, rangeStateColor(state));
    }
    _isFillingCustomStats = wasFilling;
}

int CreateItemDialog::currentCustomRow() const
{
    QTreeWidgetItem *treeItem = visibleCurrentItem(_customStatsTree);
    return treeItem ? treeItem->data(0, Qt::UserRole).toInt() : -1;
}

void CreateItemDialog::customStatChanged(QTreeWidgetItem *treeItem, int column)
{
    if (_isFillingCustomStats || column != 0)
        return;
    int row = treeItem->data(0, Qt::UserRole).toInt();
    if (row < 0 || row >= _customRows.size())
        return;
    bool isChecked = treeItem->checkState(0) == Qt::Checked;
    if (_customRows.at(row).isChecked == isChecked)
        return;
    _customRows[row].isChecked = isChecked;
    updatePreview();
}

void CreateItemDialog::changeCustomStat()
{
    int row = currentCustomRow();
    if (row < 0)
        return;

    CustomStatRow customRow = _customRows.at(row);
    PropertyDialog dialog(customRow.stat, this, &_customRanges, !customRow.isExtra); // possible rows keep their param and range
    if (dialog.exec() != QDialog::Accepted)
        return;
    _customRows[row].stat = dialog.stat();
    _customRows[row].isChecked = true;
    updateCustomStatRow(row);
    updatePreview();
}

void CreateItemDialog::setCheckedCustomStatsToMaximum()
{
    for (int row = 0; row < _customRows.size(); ++row)
    {
        CustomStatRow &customRow = _customRows[row];
        if (!customRow.isChecked || customRow.isExtra)
            continue;
        for (int i = 0; i < customRow.stat.values.size(); ++i)
        {
            StatRange range;
            if (ItemEditor::statRange(_customRanges, customRow.stat, i, &range))
                customRow.stat.values[i] = static_cast<int>(range.best);
        }
        updateCustomStatRow(row);
    }
    updatePreview();
}

void CreateItemDialog::addOtherCustomStat()
{
    PropertyDialog dialog(this, &_customRanges);
    if (dialog.exec() != QDialog::Accepted)
        return;

    CustomStatRow customRow;
    customRow.stat = dialog.stat();
    customRow.isChecked = customRow.isExtra = true;
    _customRows << customRow;
    QTreeWidgetItem *treeItem = addCustomStatTreeItem(_customRows.size() - 1);
    _customStatsTree->setCurrentItem(treeItem);
    _customStatsTree->scrollToItem(treeItem);
    updatePreview();
}


// MakeRunewordDialog

MakeRunewordDialog::MakeRunewordDialog(ItemInfo *item, QWidget *parent) : QDialog(parent), _item(item), _previewItem(0)
{
    setWindowTitle(tr("Make runeword"));
    QLabel *nameLabel = new QLabel(tr("Base item: %1").arg(plainItemName(item)), this);
    nameLabel->setWordWrap(true);

    QLineEdit *filter = new QLineEdit(this);
    filter->setPlaceholderText(tr("Search by ID, name or rune"));
    _runewordsTree = createTree(QStringList() << tr("ID") << tr("Name") << tr("Runes"), this);
    _runewordsTree->setSortingEnabled(true);
    const QList<RunewordTxt *> &runewords = *ItemDataBase::RunewordsTxt();
    foreach (RunewordTxt *runeword, ItemEditor::runewordsForItem(item))
    {
        NumericTreeItem *treeItem = new NumericTreeItem(QStringList() << QString::number(runeword->index) << ItemEditor::runewordName(runeword) << runesText(runeword));
        treeItem->setData(0, Qt::UserRole, runewords.indexOf(runeword));
        _runewordsTree->addTopLevelItem(treeItem);
    }
    _runewordsTree->sortByColumn(0, Qt::AscendingOrder);
    fitColumns(_runewordsTree);

    QLabel *hintLabel = new QLabel(tr("The item gets as many sockets as the runeword has runes, the runes are inserted, "
                                      "and every runeword property gets its best value."), this);
    hintLabel->setWordWrap(true);

    QVBoxLayout *leftLayout = new QVBoxLayout;
    leftLayout->addWidget(nameLabel);
    leftLayout->addWidget(filter);
    leftLayout->addWidget(_runewordsTree, 1);
    leftLayout->addWidget(hintLabel);

    _previewWidget = new PropertiesViewerWidget(this);
    QHBoxLayout *mainLayout = new QHBoxLayout;
    mainLayout->addLayout(leftLayout, 3);
    mainLayout->addWidget(_previewWidget, 2);

    _messageLabel = new QLabel(this);
    _messageLabel->setWordWrap(true);
    _buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, Qt::Horizontal, this);
    connect(_buttonBox, SIGNAL(accepted()), SLOT(accept()));
    connect(_buttonBox, SIGNAL(rejected()), SLOT(reject()));

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addLayout(mainLayout, 1);
    layout->addWidget(_messageLabel);
    layout->addWidget(_buttonBox);

    connect(filter, SIGNAL(textChanged(const QString &)), SLOT(filterRunewords(const QString &)));
    connect(_runewordsTree, SIGNAL(currentItemChanged(QTreeWidgetItem *, QTreeWidgetItem *)), SLOT(updatePreview()));

    resize(1000, 600);
    updatePreview();
}

MakeRunewordDialog::~MakeRunewordDialog()
{
    _previewWidget->clear();
    delete _previewItem;
}

RunewordTxt *MakeRunewordDialog::selectedRuneword() const
{
    QTreeWidgetItem *treeItem = visibleCurrentItem(_runewordsTree);
    return treeItem ? ItemDataBase::RunewordsTxt()->value(treeItem->data(0, Qt::UserRole).toInt()) : 0;
}

void MakeRunewordDialog::filterRunewords(const QString &text)
{
    filterTree(_runewordsTree, text);
}

void MakeRunewordDialog::updatePreview()
{
    ItemInfo *newItem = 0;
    QString error;
    QStringList warnings;
    if (RunewordTxt *runeword = selectedRuneword())
    {
        newItem = ItemEditor::cloneItem(_item, &error);
        if (newItem && !ItemEditor::makeRuneword(newItem, runeword, &error, &warnings))
        {
            delete newItem;
            newItem = 0;
        }
    }
    else
        error = _runewordsTree->topLevelItemCount() ? tr("Choose a runeword.") : tr("No runeword can be made in this item.");

    ItemInfo *oldItem = _previewItem;
    _previewItem = newItem;
    _previewWidget->showItem(_previewItem);
    delete oldItem;

    _messageLabel->setText(_previewItem ? warnings.join(QLatin1String("\n")) : error);
    setErrorStyle(_messageLabel, !_previewItem);
    _buttonBox->button(QDialogButtonBox::Ok)->setEnabled(_previewItem != 0);
}
