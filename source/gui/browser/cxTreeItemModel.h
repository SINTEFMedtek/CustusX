#ifndef CXTREEITEMMODEL_H
#define CXTREEITEMMODEL_H

#include "cxBaseWidget.h"
#include "cxGuiExport.h"
#include <memory>

#include <QtGui>
#include "cxImage.h"
#include "cxTreeNode.h"
#include "cxStringProperty.h"
#include "cxXmlOptionItem.h"
#include "cxLabeledComboBoxWidget.h"
#include "cxBrowserConfig.h"

class QTreeWidget;
class QVBoxLayout;
class QTreeWidgetItem;
class QTreeView;

namespace cx
{

typedef std::shared_ptr<class StringListProperty> StringListPropertyPtr;
typedef std::shared_ptr<class TreeRepository> TreeRepositoryPtr;

/**
 * \ingroup cxGUI
 *
 */
class cxGui_EXPORT TreeItemModel : public QAbstractItemModel
{
  Q_OBJECT
public:
  TreeItemModel(XmlOptionFile options, VisServicesPtr services, QObject* parent = 0, BrowserConfig config = BrowserConfig());
  virtual ~TreeItemModel();
  void setSelectionModel(QItemSelectionModel* selectionModel);

  virtual int columnCount (const QModelIndex& parent = QModelIndex() ) const;
  virtual int rowCount(const QModelIndex& parent = QModelIndex() ) const;

  virtual QVariant data(const QModelIndex& index, int role = Qt::DisplayRole ) const;
  virtual bool setData(const QModelIndex& index, const QVariant& value, int role);
  virtual Qt::ItemFlags flags(const QModelIndex& index ) const;
  virtual QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole ) const;

  virtual QModelIndex index(int row, int column, const QModelIndex& parent = QModelIndex() ) const;
  virtual QModelIndex parent(const QModelIndex& index ) const;

  TreeNodePtr getCurrentItem();
  TreeNodePtr getNodeFromIndex(const QModelIndex& index);
  TreeRepositoryPtr repo() { return mRepository; }
  StringListPropertyPtr getShowColumnsProperty() { return mShowColumnsProperty; }
  bool isViewGroupColumn(int col) const;
  bool isColorColumn(int col) const;
  int getActiveViewGroup() const;
  bool hasViewGroupColumn(int group) const;
  int getViewGroupForColumn(int column) const; ///< -1 if the column is not a view group column
  void setActivateCurrent(bool on); ///< Whether a new current item is activated, like setting the active data

signals:
  void loaded();
  void currentItemChanged();
  void viewGroupAboutToChange(int group, QString uid);

public slots:
  void update();
  void onActiveViewGroupChanged();

private slots:
  void currentItemChangedSlot(const QModelIndex& current, const QModelIndex& previous);
  void onRepositoryChanged(TreeNode* node);

private:
  int mViewGroupCount, mViewGroupIndex, mColorIndex, mNameIndex, mColumnCount;
  bool mActivateCurrent;

  TreeRepositoryPtr mRepository;
  QItemSelectionModel* mSelectionModel;
  XmlOptionFile mOptions;
  VisServicesPtr mServices;
  StringListPropertyPtr mShowColumnsProperty;

  int viewGroupFromColumn(int col) const;

  TreeNode* itemFromIndex(const QModelIndex& index) const;
  QModelIndex indexFromItem(TreeNode* item, int column) const; ///< Invalid if the item is not shown
  void fillModelTreeFromViewManager(TreeNodePtr root);
  QIcon getColorIcon(QColor color) const;
  QVariant getToolTip(TreeNode* item, int column) const;
  QColor adjustColorToContrastWithWhite(QColor color) const;
  QVariant getHeaderText(int section) const;
  void createShowColumnsProperty(QStringList defaultColumns);
  void onShowColumnsChanged();
};

}//end namespace cx


#endif // CXTREEITEMMODEL_H
