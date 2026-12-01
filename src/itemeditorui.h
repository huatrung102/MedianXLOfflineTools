#ifndef ITEMEDITORUI_H
#define ITEMEDITORUI_H

#include "itemeditor.h"

#include <QColor>
#include <QStringList>
#include <QTreeWidgetItem>

class QLabel;
class QTreeWidget;
class QWidget;


// Widgets and texts shared by the item editor dialogs (itemeditordialogs.cpp, itemeditorpanel.cpp).
namespace ItemEditorUi
{
// a tree row that sorts numbers as numbers
class NumericTreeItem : public QTreeWidgetItem
{
public:
    explicit NumericTreeItem(const QStringList &texts = QStringList()) : QTreeWidgetItem(texts) {}

    virtual bool operator<(const QTreeWidgetItem &other) const;
};

enum RangeState
{
    NoRange,
    BelowMaximum,
    AtMaximum
};

QTreeWidget *createTree(const QStringList &headers, QWidget *parent);
void fitColumns(QTreeWidget *tree);
void filterTree(QTreeWidget *tree, const QString &text);
QTreeWidgetItem *visibleCurrentItem(QTreeWidget *tree);
void setErrorStyle(QLabel *label, bool isError);
void resizeToScreen(QWidget *window, int width, int height); // at most the free area of the screen

QString cleanText(const QString &text); // without color codes and line breaks
QString plainItemName(ItemInfo *item);
QString valuesText(const ItemStat &stat);
QString rangesText(const StatRanges &ranges, const ItemStat &stat, RangeState *state); // "-" for a value without a range
QColor rangeStateColor(RangeState state);

// item pictures: the same choice as the storage view (set and unique pictures, variable graphics, then the base picture)
QString existingImagePath(const QString &imageName);
QString baseImagePath(const ItemBase *base);
QString itemImagePath(ItemInfo *item);
void showPicture(QLabel *label, const QString &path); // twice the inventory size, sharp pixels; clears the label without a picture
}

#endif // ITEMEDITORUI_H
