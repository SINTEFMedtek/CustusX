/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#ifndef CXBROWSERWIDGET_H_
#define CXBROWSERWIDGET_H_

#include "cxBaseWidget.h"
#include <QSet>
#include <memory>
#include <vector>
#include "cxForwardDeclarations.h"
#include "cxXmlOptionItem.h"
#include "cxControllableSplitter.h"
#include "cxReplacableContentWidget.h"
#include "cxBrowserUndoStack.h"
#include "cxBrowserConfig.h"
#include "cxGuiExport.h"
#include <map>
#include <QPointer>

class QTreeWidget;
class QVBoxLayout;
class QTreeWidgetItem;
class QTreeView;
class QSplitter;
class QVariant;
class QMenu;
class QShortcut;
class QKeyEvent;
class QResizeEvent;

namespace cx
{

class TreeItemModel;
typedef std::shared_ptr<class TreeNode> TreeNodePtr;
typedef std::shared_ptr<class TreeRepository> TreeRepositoryPtr;
typedef std::shared_ptr<class StringListProperty> StringListPropertyPtr;
class DataViewProperties;


/**
 * \class BrowserWidget
 *
 * \brief Shows a treestructure containing the loaded images, meshes
 * and tools, with shortcuts for showing them in the view groups.
 * \ingroup cxGUI
 *
 * \date Feb 11, 2010
 * \\author Janne Beate Bakeng, SINTEF
 */
class cxGui_EXPORT BrowserWidget : public BaseWidget
{
  Q_OBJECT

public:
  BrowserWidget(QWidget* parent, VisServicesPtr services, BrowserConfig config = BrowserConfig());
  ~BrowserWidget();
  std::vector<DataPtr> getSelectedData(); ///< The selected data, empty when nothing is selected

protected slots:
  void resetView(); // called when tree is reset

protected:
  TreeItemModel* mModel;
  QPointer<QTreeView> mTreeView;

protected:
	virtual void prePaintEvent();
	virtual void resizeEvent(QResizeEvent* event);
	virtual QSize sizeHint() const;
	virtual bool eventFilter(QObject* watched, QEvent* event);
  
private:
  void createGUI();
  void onCurrentItemChanged();
  void expandNodes(QModelIndex index); ///< Expands the nodes expanded by default or by the user, except those the user collapsed
  void onLoaded();
  void onNodeCollapsed(const QModelIndex & index);
  void onNodeExpanded(const QModelIndex & index);
  bool setCurrentNode(QString uid, QModelIndex index);
  bool handleKeyPress(QKeyEvent* event);
  void onDoubleClicked(const QModelIndex& index);
  void onClicked(const QModelIndex& index);
  bool isEditableColor(const QModelIndex& index);
  void editColor(TreeNodePtr node);
  void onContextMenu(const QPoint& pos);
  std::vector<TreeNodePtr> getSelectedNodes();
  std::vector<TreeNodePtr> getSelectedRows();
  static std::vector<TreeNodePtr> expandDataGroups(const std::vector<TreeNodePtr>& nodes); ///< The data of each group instead of the group
  std::vector<QVariant> getViewGroupStates(const std::vector<TreeNodePtr>& nodes, int group) const;
  void toggleInViewGroup(std::vector<TreeNodePtr> nodes, int group);
  void setInViewGroup(std::vector<TreeNodePtr> nodes, int group, bool visible);
  void addViewGroupActions(QMenu* menu, std::vector<TreeNodePtr> nodes);
  std::vector<DataPtr> getData(const std::vector<TreeNodePtr>& nodes) const;
  void addSetParentMenu(QMenu* menu, std::vector<DataPtr> datas);
  std::vector<DataPtr> getParentCandidates(const std::vector<DataPtr>& children) const;
  void addSetParentAction(QMenu* menu, std::vector<DataPtr> datas, QString parentUid, QString text, QString current);
  void addDeleteAction(QMenu* menu, std::vector<TreeNodePtr> nodes);
  void deleteNodes(std::vector<TreeNodePtr> nodes);
  void pushDeleteUndo(std::vector<DataPtr> datas); ///< Only the last delete can be undone, so older deleted data is freed
  std::function<void()> setParentWithUndo(DataPtr data, QString parentUid); ///< Returns the undo
  void pushViewGroupUndo(int group, QString description, QStringList uids);
  QStringList getUidsWithChildren(QStringList uids); ///< Also the data in groups, so undo restores them
  std::map<QString, DataViewProperties> getViewGroupProperties(int group, QStringList uids) const;
  void restoreViewGroupProperties(int group, const std::map<QString, DataViewProperties>& properties);
  void refreshTree();
  QWidget* createSettingsRow();
  void showSettingsPopup(QWidget* anchor);
  void addCheckBoxes(QVBoxLayout* layout, StringListPropertyPtr property);
  void focusBrowser();
  void showPlaceholder();

  VisServicesPtr mServices;
  BrowserConfig mConfig;
  ControllableSplitter* mSplitter;
  QPointer<ReplacableContentWidget> mPropertiesWidget;
  XmlOptionFile mOptions;

  StringPropertyPtr mFilterSelector;
  QSet<QString> mExpanded;
  QSet<QString> mCollapsed;
  bool mExpanding = false;
  bool mColumnsFitted = false;
  QString mActiveNodeUid;
  BrowserUndoStack mUndo;
  QPointer<QShortcut> mFocusShortcut;
};
}//end namespace cx

#endif /* CXBROWSERWIDGET_H_ */
