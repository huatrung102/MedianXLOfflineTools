#include "itemeditordialogs.h"
#include "itemeditorpanel.h"
#include "itemeditorui.h"
#include "itemdatabase.h"
#include "itemparser.h"
#include "propertiesviewerwidget.h"
#include "resourcepathmanager.hpp"
#include "helpers.h"
#include "enums.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopWidget>
#include <QDialogButtonBox>
#include <QFile>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPixmap>
#include <QPushButton>
#include <QSet>
#include <QSpinBox>
#include <QSplitter>
#include <QStyle>
#include <QTabWidget>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

#if IS_QT5
#include <QScreen>
#endif

#include <algorithm>


// shared helpers (itemeditorui.h)

namespace ItemEditorUi
{
bool NumericTreeItem::operator<(const QTreeWidgetItem &other) const
{
    int column = treeWidget() ? treeWidget()->sortColumn() : 0;
    bool isNumber, isOtherNumber;
    int value = text(column).toInt(&isNumber), otherValue = other.text(column).toInt(&isOtherNumber);
    if (isNumber && isOtherNumber)
        return value < otherValue;
    return text(column).compare(other.text(column), Qt::CaseInsensitive) < 0;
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

QTreeWidgetItem *visibleCurrentItem(QTreeWidget *tree)
{
    QTreeWidgetItem *item = tree->currentItem();
    return item && !item->isHidden() ? item : 0;
}

void setErrorStyle(QLabel *label, bool isError)
{
    label->setStyleSheet(isError ? QLatin1String("color: red") : QString());
}

void resizeToScreen(QWidget *window, int width, int height)
{
#if IS_QT5
    QRect screen = qApp->primaryScreen()->availableGeometry();
#else
    QRect screen = qApp->desktop()->availableGeometry();
#endif
    const int frame = 40; // title bar and borders
    window->resize(qMin(width, screen.width() - frame), qMin(height, screen.height() - frame));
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

void showPicture(QLabel *label, const QString &path)
{
    QPixmap pixmap(path);
    if (pixmap.isNull())
        label->clear();
    else
        label->setPixmap(pixmap.scaled(pixmap.size() * 2, Qt::KeepAspectRatio, Qt::FastTransformation));
}
} // namespace ItemEditorUi

using namespace ItemEditorUi;

namespace
{
int lastCreateItemTab = 0; // the create dialog opens with the tab used last time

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

// data of a row of the runeword list and of the set item list, for the filters (column 0 has the index in ItemDataBase::RunewordsTxt() or the set item ID as Qt::UserRole)
enum FilterRole
{
    FilterClassMaskRole = Qt::UserRole + 1,
    FilterLevelRole,
    FilterSearchRole // the texts the search box looks in, one per line
};

QString classMaskText(int classMask)
{
    QStringList names;
    const QStringList &classes = Enums::ClassName::classes();
    for (int i = 0; i < ItemEditor::ClassesCount; ++i)
        if (classMask & (1 << i))
            names << classes.at(i);
    if (classMask & ItemEditor::OtherClassBit)
        names << ItemFilterWidget::tr("Other");
    return names.join(QLatin1String(", "));
}

bool lessByText(const QPair<QString, QByteArray> &first, const QPair<QString, QByteArray> &second)
{
    return first.first.compare(second.first, Qt::CaseInsensitive) < 0;
}

// can the row's item be of this item type? (runewords: made in an item of the type or below it; set items: the base item is of the type or below it)
typedef bool (*RowFitsItemType)(const QTreeWidgetItem *row, const QByteArray &itemType);

bool runewordRowFitsItemType(const QTreeWidgetItem *row, const QByteArray &itemType)
{
    return ItemEditor::runewordFitsItemType(ItemDataBase::RunewordsTxt()->value(row->data(0, Qt::UserRole).toInt()), itemType);
}

bool setItemRowFitsItemType(const QTreeWidgetItem *row, const QByteArray &itemType)
{
    const SetItemTxt *setItem = ItemDataBase::SetItemsTxt()->value(row->data(0, Qt::UserRole).toUInt());
    const ItemBase *base = setItem ? ItemDataBase::Items()->value(setItem->itemCode) : 0;
    return base && ItemParser::itemTypesInheritFromType(base->types, itemType);
}

// shows the rows that pass the search text and the filters: a checked class, at most the required level, the item type; returns how many are shown
int showRowsThatPass(QTreeWidget *tree, const ItemFilterWidget *filter, const QString &searchText, RowFitsItemType fitsItemType)
{
    int classMask = filter->classMask(), maxLevel = filter->maxRequiredLevel();
    QByteArray itemType = filter->itemType();
    QString pattern = searchText.trimmed();
    int visible = 0;
    for (int i = 0; i < tree->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem *row = tree->topLevelItem(i);
        bool isShown = (row->data(0, FilterClassMaskRole).toInt() & classMask) != 0;
        isShown = isShown && (!maxLevel || row->data(0, FilterLevelRole).toInt() <= maxLevel);
        isShown = isShown && (itemType.isEmpty() || fitsItemType(row, itemType));
        isShown = isShown && (pattern.isEmpty() || row->data(0, FilterSearchRole).toString().contains(pattern, Qt::CaseInsensitive));
        row->setHidden(!isShown);
        visible += isShown;
    }
    return visible;
}

// a hidden row can't stay chosen: the first row that is shown takes its place, if there is one
void chooseShownRowIfHidden(QTreeWidget *tree)
{
    QTreeWidgetItem *current = tree->currentItem();
    if (!current || !current->isHidden())
        return;
    QTreeWidgetItem *firstShown = 0;
    for (int i = 0; i < tree->topLevelItemCount() && !firstShown; ++i)
        if (!tree->topLevelItem(i)->isHidden())
            firstShown = tree->topLevelItem(i);
    tree->setCurrentItem(firstShown);
}

int shownRowsCount(const QTreeWidget *tree)
{
    int count = 0;
    for (int i = 0; i < tree->topLevelItemCount(); ++i)
        count += !tree->topLevelItem(i)->isHidden();
    return count;
}
} // namespace


// ItemFilterWidget

ItemFilterWidget::ItemFilterWidget(Kind kind, QWidget *parent) : QWidget(parent), _isUpdatingClasses(false)
{
    const bool isRunewords = kind == RunewordsKind;

    // classes: the same boxes as the skill picker, All classes first
    QGroupBox *classBox = new QGroupBox(tr("Class"), this);
    classBox->setToolTip(isRunewords ? tr("The class whose items the runeword is made for. Runewords for items without a class (any weapon, helms, belts...) are in Other.")
                                     : tr("The class of the set item's base item (Amazon bows, orbs, pelts...). Set items without a class (armor, weapons, rings...) are in Other."));
    QGridLayout *classLayout = new QGridLayout(classBox);
    const int columns = 5;
    _allClassesCheckBox = new QCheckBox(tr("All classes"), classBox);
    _allClassesCheckBox->setChecked(true);
    classLayout->addWidget(_allClassesCheckBox, 0, 0);
    QStringList classNames = Enums::ClassName::classes();
    classNames << tr("Other");
    for (int i = 0; i < classNames.size(); ++i)
    {
        QCheckBox *checkBox = new QCheckBox(classNames.at(i), classBox);
        checkBox->setProperty("classCode", i < ItemEditor::ClassesCount ? i : -1);
        checkBox->setChecked(true);
        classLayout->addWidget(checkBox, (i + 1) / columns, (i + 1) % columns);
        _classCheckBoxes << checkBox;
        connect(checkBox, SIGNAL(toggled(bool)), SLOT(classToggled()));
    }
    for (int column = 0; column < columns; ++column)
        classLayout->setColumnStretch(column, 1);
    connect(_allClassesCheckBox, SIGNAL(toggled(bool)), SLOT(allClassesToggled(bool)));

    // required level: 0 is "Any"
    _levelSpinBox = new QSpinBox(this);
    _levelSpinBox->setRange(0, 999);
    _levelSpinBox->setSpecialValueText(tr("Any"));
    _levelSpinBox->setToolTip(isRunewords ? tr("Shows the runewords that need this level or less. The level of a runeword is the highest level of its runes; the base item can raise it.")
                                          : tr("Shows the set items that need this level or less."));
    QLabel *levelLabel = new QLabel(tr("Required level up to:"), this);
    levelLabel->setBuddy(_levelSpinBox);

    // item type
    _typeComboBox = new QComboBox(this);
    _typeComboBox->addItem(tr("All item types"), QByteArray());
    _typeComboBox->setMaxVisibleItems(25);
    _typeComboBox->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    _typeComboBox->setMinimumContentsLength(24);
    _typeComboBox->setToolTip(isRunewords ? tr("Shows the runewords that can be made in items of this type, or of a type below it. "
                                               "Bow lists the runewords for bows, Amazon bows and Druid bows, and the ones for any weapon.")
                                          : tr("Shows the set items whose base item is of this type, or of a type below it. "
                                               "Weapon lists every weapon, Any Armor every piece of armor."));
    QLabel *typeLabel = new QLabel(tr("Item type:"), this);
    typeLabel->setBuddy(_typeComboBox);

    _countLabel = new QLabel(this);

    QHBoxLayout *optionsLayout = new QHBoxLayout;
    optionsLayout->addWidget(levelLabel);
    optionsLayout->addWidget(_levelSpinBox);
    optionsLayout->addSpacing(12);
    optionsLayout->addWidget(typeLabel);
    optionsLayout->addWidget(_typeComboBox, 1);
    optionsLayout->addSpacing(12);
    optionsLayout->addWidget(_countLabel);

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(classBox);
    layout->addLayout(optionsLayout);

    connect(_levelSpinBox, SIGNAL(valueChanged(int)), SIGNAL(changed()));
    connect(_typeComboBox, SIGNAL(currentIndexChanged(int)), SIGNAL(changed()));
}

QString ItemFilterWidget::itemTypeText(const QByteArray &code)
{
    QString name = ItemDataBase::ItemTypes()->value(code).name;
    return name.isEmpty() ? QString::fromLatin1(code) : QString("%1 (%2)").arg(name, QString::fromLatin1(code));
}

QByteArray ItemFilterWidget::itemTypeOfBase(const ItemBase *base)
{
    QByteArray type = base && !base->types.isEmpty() ? base->types.first() : QByteArray();
    for (int i = 0; i < 4; ++i) // a tier can be of another tier (Special Helm (Sacred) is of Helm (Sacred)); the limit guards against loops in the data
    {
        const ItemType itemType = ItemDataBase::ItemTypes()->value(type);
        if (!itemType.name.endsWith(QLatin1String("(Sacred)")) || itemType.baseItemTypes.isEmpty())
            break;
        type = itemType.baseItemTypes.first();
    }
    return type;
}

void ItemFilterWidget::setItemTypes(const QList<QByteArray> &codes)
{
    QByteArray current = itemType();
    QList<QPair<QString, QByteArray> > types; // sorted by the shown text
    foreach (const QByteArray &code, codes)
        types << qMakePair(itemTypeText(code), code);
    std::sort(types.begin(), types.end(), lessByText);

    _typeComboBox->blockSignals(true);
    while (_typeComboBox->count() > 1)
        _typeComboBox->removeItem(1);
    for (int i = 0; i < types.size(); ++i)
        _typeComboBox->addItem(types.at(i).first, types.at(i).second);
    int index = current.isEmpty() ? 0 : _typeComboBox->findData(current);
    _typeComboBox->setCurrentIndex(index >= 0 ? index : 0);
    _typeComboBox->blockSignals(false);
}

void ItemFilterWidget::setCountText(const QString &text)
{
    _countLabel->setText(text);
}

int ItemFilterWidget::classMask() const
{
    int mask = 0;
    foreach (const QCheckBox *checkBox, _classCheckBoxes)
        if (checkBox->isChecked())
        {
            int classCode = checkBox->property("classCode").toInt();
            mask |= classCode >= 0 ? 1 << classCode : static_cast<int>(ItemEditor::OtherClassBit);
        }
    return mask;
}

int ItemFilterWidget::maxRequiredLevel() const
{
    return _levelSpinBox->value();
}

QByteArray ItemFilterWidget::itemType() const
{
    return _typeComboBox->itemData(_typeComboBox->currentIndex()).toByteArray();
}

void ItemFilterWidget::setClassChecked(int classCode, bool isChecked)
{
    foreach (QCheckBox *checkBox, _classCheckBoxes)
        if (checkBox->property("classCode").toInt() == classCode)
            checkBox->setChecked(isChecked);
}

void ItemFilterWidget::setAllClassesChecked(bool isChecked)
{
    _allClassesCheckBox->setChecked(isChecked);
    allClassesToggled(isChecked); // also when it was already in that state
}

void ItemFilterWidget::setMaxRequiredLevel(int level)
{
    _levelSpinBox->setValue(level);
}

bool ItemFilterWidget::setItemType(const QByteArray &code)
{
    int index = code.isEmpty() ? 0 : _typeComboBox->findData(code);
    if (index < 0)
        return false;
    _typeComboBox->setCurrentIndex(index);
    return true;
}

void ItemFilterWidget::allClassesToggled(bool isChecked)
{
    if (_isUpdatingClasses)
        return;
    _isUpdatingClasses = true;
    foreach (QCheckBox *checkBox, _classCheckBoxes)
        checkBox->setChecked(isChecked);
    _isUpdatingClasses = false;
    emit changed();
}

void ItemFilterWidget::classToggled()
{
    if (_isUpdatingClasses)
        return;
    bool isAll = true;
    foreach (const QCheckBox *checkBox, _classCheckBoxes)
        isAll = isAll && checkBox->isChecked();
    _isUpdatingClasses = true;
    _allClassesCheckBox->setChecked(isAll);
    _isUpdatingClasses = false;
    emit changed();
}


// CreateItemDialog

CreateItemDialog::CreateItemDialog(QWidget *parent, bool isPlacedAtCell) : QDialog(parent), _setItemsSearch(0), _runewordsSearch(0), _setItemFilter(0), _runewordFilter(0),
    _item(0), _customGroupsTree(0), _customBasesTree(0), _customBasesFilter(0), _customPanel(0), _isSyncingCustomBase(false)
{
    setWindowTitle(tr("Create item"));
    _tabWidget = new QTabWidget(this);

    // set items
    QWidget *setItemsTab = new QWidget(_tabWidget);
    _setItemsSearch = new QLineEdit(setItemsTab);
    _setItemsSearch->setPlaceholderText(tr("Search by ID, name, set, base item, class or item type"));
    _setItemFilter = new ItemFilterWidget(ItemFilterWidget::SetItemsKind, setItemsTab);
    _setItemsTree = createTree(QStringList() << tr("ID") << tr("Name") << tr("Set") << tr("Base item") << tr("Item type") << tr("Required level") << tr("Class"), setItemsTab);
    _setItemsTree->headerItem()->setToolTip(4, tr("The type of the base item. Set items are all of Sigma's Sacred tiers, so Boots (Sacred) is shown as Boots."));
    _setItemsTree->headerItem()->setToolTip(6, tr("The class of the base item (Amazon bows, orbs, pelts...). Set items for items without a class are in Other."));
    _setItemsTree->setSortingEnabled(true);
    QSet<QByteArray> setItemTypes; // the types of the listed set items (Sigma's own Yshari items have types of their own), and weapons, armor and jewelry as a whole
    for (QHash<uint, SetItemTxt *>::const_iterator it = ItemDataBase::SetItemsTxt()->constBegin(); it != ItemDataBase::SetItemsTxt()->constEnd(); ++it)
    {
        SetItemInfo *setItem = ItemDataBase::Sets()->value(it.key());
        ItemBase *base = ItemDataBase::Items()->value(it.value()->itemCode);
        if (!setItem || !base || !base->hasEditorData)
            continue;
        QByteArray type = ItemFilterWidget::itemTypeOfBase(base);
        bool hasTypeName = !ItemDataBase::ItemTypes()->value(type).name.isEmpty();
        if (hasTypeName)
            setItemTypes << type;
        static const char *const wholeGroups[] = { "weap", "armo", "ring", "amul" }; // every weapon, every piece of armor, every ring and amulet
        for (size_t i = 0; i < sizeof(wholeGroups) / sizeof(wholeGroups[0]); ++i)
            if (ItemParser::itemTypesInheritFromType(base->types, wholeGroups[i]))
                setItemTypes << QByteArray(wholeGroups[i]);
        int classMask = ItemEditor::itemClassMask(base);
        QString id = QString::number(it.key()), name = cleanText(setItem->itemName), setName = cleanText(setItem->setName), baseName = cleanText(base->name);
        QString typeText = hasTypeName ? ItemFilterWidget::itemTypeText(type) : QString(), classText = classMaskText(classMask);
        NumericTreeItem *treeItem = new NumericTreeItem(QStringList() << id << name << setName << baseName << typeText << QString::number(it.value()->lvlReq) << classText);
        treeItem->setData(0, Qt::UserRole, it.key());
        treeItem->setData(0, FilterClassMaskRole, classMask);
        treeItem->setData(0, FilterLevelRole, static_cast<int>(it.value()->lvlReq));
        treeItem->setData(0, FilterSearchRole, (QStringList() << id << name << setName << baseName << classText << typeText).join(QLatin1String("\n")));
        _setItemsTree->addTopLevelItem(treeItem);
    }
    QList<QByteArray> setItemTypeCodes;
    foreach (const QByteArray &type, setItemTypes)
        setItemTypeCodes << type;
    _setItemFilter->setItemTypes(setItemTypeCodes);
    _setItemsTree->sortByColumn(0, Qt::AscendingOrder);
    fitColumns(_setItemsTree);
    QVBoxLayout *setItemsLayout = new QVBoxLayout(setItemsTab);
    setItemsLayout->addWidget(_setItemsSearch);
    setItemsLayout->addWidget(_setItemFilter);
    setItemsLayout->addWidget(_setItemsTree);

    // runewords
    QWidget *runewordsTab = new QWidget(_tabWidget);
    _runewordsSearch = new QLineEdit(runewordsTab);
    _runewordsSearch->setPlaceholderText(tr("Search by ID, name, rune, class or item type"));
    _runewordFilter = new ItemFilterWidget(ItemFilterWidget::RunewordsKind, runewordsTab);
    // the runes come last: their text is the longest, and the other columns stay in view
    _runewordsTree = createTree(QStringList() << tr("ID") << tr("Name") << tr("Required level") << tr("Class") << tr("Item types") << tr("Runes"), runewordsTab);
    _runewordsTree->headerItem()->setToolTip(2, tr("The highest level of the runes. The base item can raise it."));
    _runewordsTree->headerItem()->setToolTip(3, tr("The class whose items the runeword is made for. Runewords for items without a class are in Other."));
    _runewordsTree->setSortingEnabled(true);
    QSet<QByteArray> itemTypes; // the types the listed runewords are allowed in, for the item type filter
    const QList<RunewordTxt *> &runewords = *ItemDataBase::RunewordsTxt();
    for (int i = 0; i < runewords.size(); ++i)
    {
        RunewordTxt *runeword = runewords.at(i);
        if (!runeword->isComplete || runeword->runes.isEmpty() || runeword->runes.contains(ItemDataBase::kJewelType))
            continue;
        QStringList types, typeNames;
        foreach (const QByteArray &type, runeword->allowedTypes)
        {
            types << QString::fromLatin1(type);
            typeNames << ItemFilterWidget::itemTypeText(type);
            itemTypes << type;
        }
        QString typesText = types.join(QLatin1String(", ")), typesToolTip = typeNames.join(QLatin1String(", "));
        if (!runeword->excludedTypes.isEmpty())
        {
            QStringList excluded, excludedNames;
            foreach (const QByteArray &type, runeword->excludedTypes)
            {
                excluded << QString::fromLatin1(type);
                excludedNames << ItemFilterWidget::itemTypeText(type);
            }
            typesText += tr(" (not %1)").arg(excluded.join(QLatin1String(", ")));
            typesToolTip += QLatin1Char('\n') + tr("Not: %1").arg(excludedNames.join(QLatin1String(", ")));
        }
        int classMask = ItemEditor::runewordClassMask(runeword), level = ItemEditor::runewordRequiredLevel(runeword);
        QString id = QString::number(runeword->index), name = ItemEditor::runewordName(runeword), classText = classMaskText(classMask), runes = runesText(runeword);
        NumericTreeItem *treeItem = new NumericTreeItem(QStringList() << id << name << QString::number(level) << classText << typesText << runes);
        treeItem->setToolTip(4, typesToolTip);
        treeItem->setToolTip(5, runes); // the last column is cut when the runes don't fit
        treeItem->setData(0, Qt::UserRole, i);
        treeItem->setData(0, FilterClassMaskRole, classMask);
        treeItem->setData(0, FilterLevelRole, level);
        treeItem->setData(0, FilterSearchRole, (QStringList() << id << name << classText << runes << typesText << typeNames.join(QLatin1String(", "))).join(QLatin1String("\n")));
        _runewordsTree->addTopLevelItem(treeItem);
    }
    QList<QByteArray> itemTypeCodes;
    foreach (const QByteArray &type, itemTypes)
        itemTypeCodes << type;
    _runewordFilter->setItemTypes(itemTypeCodes);
    _runewordsTree->sortByColumn(0, Qt::AscendingOrder);
    fitColumns(_runewordsTree);
    _baseComboBox = new QComboBox(runewordsTab);
    QHBoxLayout *baseLayout = new QHBoxLayout;
    baseLayout->addWidget(new QLabel(tr("Base item:"), runewordsTab));
    baseLayout->addWidget(_baseComboBox, 1);
    QVBoxLayout *runewordsLayout = new QVBoxLayout(runewordsTab);
    runewordsLayout->addWidget(_runewordsSearch);
    runewordsLayout->addWidget(_runewordFilter);
    runewordsLayout->addWidget(_runewordsTree);
    runewordsLayout->addLayout(baseLayout);

    _tabWidget->addTab(setItemsTab, tr("Set item"));
    _tabWidget->addTab(runewordsTab, tr("Runeword"));
    _tabWidget->addTab(createCustomItemTab(), tr("Custom item"));

    _ilvlWidget = new QWidget(this);
    _ilvlSpinBox = new QSpinBox(_ilvlWidget);
    _ilvlSpinBox->setRange(1, ItemEditor::MaxItemLevel);
    _ilvlSpinBox->setValue(99);
    QHBoxLayout *ilvlLayout = new QHBoxLayout(_ilvlWidget);
    ilvlLayout->setContentsMargins(0, 0, 0, 0);
    ilvlLayout->addWidget(new QLabel(tr("Item level:"), _ilvlWidget));
    ilvlLayout->addWidget(_ilvlSpinBox);
    ilvlLayout->addStretch();

    QString placementHint = isPlacedAtCell ? tr("The item is placed at the cell you clicked, or in the first free space of the current storage if it doesn't fit there.")
                                           : tr("The item is placed in the first free space of the current storage.");
    _setAndRunewordHint = tr("Every property gets its best value.") + QLatin1Char(' ') + placementHint;
    _customItemHint = tr("Choose a base item, then its quality, name or affixes, and the properties. New properties start at their maximum.") + QLatin1Char(' ') + placementHint;
    _hintLabel = new QLabel(_setAndRunewordHint, this);
    _hintLabel->setWordWrap(true);

    QVBoxLayout *leftLayout = new QVBoxLayout;
    leftLayout->addWidget(_tabWidget, 1);
    leftLayout->addWidget(_ilvlWidget);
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
    mainLayout->addLayout(rightLayout, 1);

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

    connect(_setItemsSearch, SIGNAL(textChanged(const QString &)), SLOT(applySetItemFilter()));
    connect(_setItemFilter, SIGNAL(changed()), SLOT(applySetItemFilter()));
    connect(_runewordsSearch, SIGNAL(textChanged(const QString &)), SLOT(applyRunewordFilter()));
    connect(_runewordFilter, SIGNAL(changed()), SLOT(applyRunewordFilter()));
    connect(_setItemsTree, SIGNAL(currentItemChanged(QTreeWidgetItem *, QTreeWidgetItem *)), SLOT(updatePreview()));
    connect(_runewordsTree, SIGNAL(currentItemChanged(QTreeWidgetItem *, QTreeWidgetItem *)), SLOT(runewordSelected()));
    connect(_baseComboBox, SIGNAL(currentIndexChanged(int)), SLOT(updatePreview()));
    connect(_ilvlSpinBox, SIGNAL(valueChanged(int)), SLOT(runewordSelected()));
    connect(_tabWidget, SIGNAL(currentChanged(int)), SLOT(tabChanged(int)));

    resizeToScreen(this, 1400, 860);
    applySetItemFilter(); // the counts under the filters
    applyRunewordFilter();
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

void CreateItemDialog::setSetItemSearchText(const QString &text)
{
    _setItemsSearch->setText(text);
}

int CreateItemDialog::visibleSetItemCount() const
{
    return shownRowsCount(_setItemsTree);
}

void CreateItemDialog::setRunewordSearchText(const QString &text)
{
    _runewordsSearch->setText(text);
}

int CreateItemDialog::visibleRunewordCount() const
{
    return shownRowsCount(_runewordsTree);
}

QString CreateItemDialog::messageText() const
{
    return _messageLabel->text();
}

// a set item is shown if it passes the search text and every filter (see showRowsThatPass()); a hidden one can't stay chosen
void CreateItemDialog::applySetItemFilter()
{
    int visible = showRowsThatPass(_setItemsTree, _setItemFilter, _setItemsSearch->text(), setItemRowFitsItemType);
    _setItemFilter->setCountText(tr("%1 of %2 set items").arg(visible).arg(_setItemsTree->topLevelItemCount()));
    chooseShownRowIfHidden(_setItemsTree);
    if (!visibleCurrentItem(_setItemsTree))
        updatePreview(); // nothing is chosen: the message says "Choose a set item." or "No set item matches the filters." (a chosen item keeps its preview)
}

// the same for the runewords
void CreateItemDialog::applyRunewordFilter()
{
    int visible = showRowsThatPass(_runewordsTree, _runewordFilter, _runewordsSearch->text(), runewordRowFitsItemType);
    _runewordFilter->setCountText(tr("%1 of %2 runewords").arg(visible).arg(_runewordsTree->topLevelItemCount()));
    chooseShownRowIfHidden(_runewordsTree);
    if (!visibleCurrentItem(_runewordsTree))
        runewordSelected(); // nothing is chosen: the message says "Choose a runeword." or "No runeword matches the filters."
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
            error = visibleSetItemCount() ? tr("Choose a set item.") : tr("No set item matches the filters.");
        break;
    case RunewordTab:
    {
        QTreeWidgetItem *treeItem = visibleCurrentItem(_runewordsTree);
        RunewordTxt *runeword = treeItem ? ItemDataBase::RunewordsTxt()->value(treeItem->data(0, Qt::UserRole).toInt()) : 0;
        QByteArray code = _baseComboBox->itemData(_baseComboBox->currentIndex()).toByteArray();
        if (!runeword)
            error = visibleRunewordCount() ? tr("Choose a runeword.") : tr("No runeword matches the filters.");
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
    {
        QString reason;
        if (_customBaseCode.isEmpty())
            error = tr("Choose a base item.");
        else if (!ItemEditor::canCreateCustomItem(ItemDataBase::Items()->value(_customBaseCode), &reason))
            error = reason;
        else
            newItem = _customPanel->createItem(&error);
        break;
    }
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
    _ilvlWidget->setVisible(tab != CustomItemTab);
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

    // everything else about the item
    _customPanel = new ItemEditorPanel(splitter);
    _customPanel->clear();

    splitter->addWidget(basesWidget);
    splitter->addWidget(_customPanel);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 2);
    splitter->setSizes(QList<int>() << 230 << 520); // room for about 6 base items with pictures
    QVBoxLayout *layout = new QVBoxLayout(tab);
    layout->addWidget(splitter);

    connect(_customBasesFilter, SIGNAL(textChanged(const QString &)), SLOT(filterCustomBases()));
    connect(_customGroupsTree, SIGNAL(currentItemChanged(QTreeWidgetItem *, QTreeWidgetItem *)), SLOT(filterCustomBases()));
    connect(_customBasesTree, SIGNAL(currentItemChanged(QTreeWidgetItem *, QTreeWidgetItem *)), SLOT(customBaseSelected()));
    connect(_customPanel, SIGNAL(changed()), SLOT(updatePreview()));
    connect(_customPanel, SIGNAL(baseChanged(const QByteArray &)), SLOT(customBaseChangedInPanel(const QByteArray &)));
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

void CreateItemDialog::customBaseSelected()
{
    if (_isSyncingCustomBase)
        return;
    QTreeWidgetItem *treeItem = _customBasesTree->currentItem();
    _customBaseCode = treeItem ? treeItem->data(0, Qt::UserRole).toString().toLatin1() : QByteArray();
    const ItemBase *base = ItemDataBase::Items()->value(_customBaseCode);
    if (ItemEditor::canCreateCustomItem(base))
        _customPanel->setNewBase(_customBaseCode);
    else
        _customPanel->clear();
    updatePreview();
}

void CreateItemDialog::customBaseChangedInPanel(const QByteArray &code)
{
    _customBaseCode = code;
    _isSyncingCustomBase = true;
    selectCustomBase(code);
    _isSyncingCustomBase = false;
    updatePreview();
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
    showPicture(_imageLabel, path);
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
