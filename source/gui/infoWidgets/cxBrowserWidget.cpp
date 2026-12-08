/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "cxBrowserWidget.h"
#include <memory>
#include <functional>

#include <QTreeView>
#include "cxTreeItemModel.h"
#include "cxLogger.h"
#include "cxSettings.h"
#include <QSplitter>
#include <QMenu>
#include <QLabel>
#include "cxTreeNode.h"
#include <QWidgetAction>
#include <QCheckBox>
#include "boost/bind/bind.hpp"
#include "cxTreeRepository.h"
#include "cxProfile.h"
#include "cxDataSelectWidget.h"
#include "cxBrowserShortcuts.h"
#include "cxViewService.h"
#include "cxVisServices.h"
#include "cxStringListProperty.h"
#include <QKeyEvent>
#include <QHeaderView>
#include <QShortcut>
#include <QDockWidget>
#include <QTimer>
#include <QToolButton>
#include <QFrame>
#include <QCheckBox>
#include <QGridLayout>
#include "cxViewGroupData.h"
#include <QMessageBox>
#include "cxPatientModelService.h"
#include "cxData.h"
#include "cxRegistrationTransform.h"
#include <algorithm>
#include <QResizeEvent>
#include <QColorDialog>

namespace cx
{

BrowserWidget::BrowserWidget(QWidget* parent, VisServicesPtr services, BrowserConfig config) :
	BaseWidget(parent, config.name, config.title),
	mModel(NULL),
	mServices(services),
	mConfig(config),
	mSplitter(NULL)
{
	mOptions = profile()->getXmlSettings().descend(this->objectName());
	if (mConfig.focusShortcut)
	{
		mFocusShortcut = new QShortcut(QKeySequence("Ctrl+B"), parent ? parent : this);
		mFocusShortcut->setContext(Qt::ApplicationShortcut);
		connect(mFocusShortcut.data(), &QShortcut::activated, this, &BrowserWidget::focusBrowser);
	}
	connect(mServices->patient().get(), &PatientModelService::patientChanged, this, [=]() { mUndo.clear(); });
	this->setModified();
}

void BrowserWidget::showPlaceholder()
{
	mActiveNodeUid = "";
	if (mPropertiesWidget)
	{
		QLabel* placeholder = new QLabel("Select an item to see its properties.");
		placeholder->setWordWrap(true);
		placeholder->setAlignment(Qt::AlignTop | Qt::AlignLeft);
		placeholder->setMargin(4);
		mPropertiesWidget->setWidget(std::shared_ptr<QWidget>(placeholder));
	}
}

void BrowserWidget::focusBrowser()
{
	QDockWidget* dock = NULL;
	for (QWidget* widget = this->parentWidget(); widget && !dock; widget = widget->parentWidget())
	{
		dock = qobject_cast<QDockWidget*>(widget);
	}
	if (dock)
	{
		dock->show();
		dock->raise();
	}
	this->window()->activateWindow();
	if (!mModel)
	{
		this->createGUI();
	}
	QTimer::singleShot(0, this, [=]()
	{
		mTreeView->setFocus(Qt::ShortcutFocusReason);
	});
}

void BrowserWidget::createGUI()
{
	QVBoxLayout* layout = new QVBoxLayout(this);
	layout->setMargin(0);
	layout->setSpacing(0);

	mModel = new TreeItemModel(mOptions.descend("model"), mServices, this, mConfig);
	connect(mModel, &TreeItemModel::modelAboutToBeReset, this, &BrowserWidget::setModified);
	connect(mModel, &TreeItemModel::currentItemChanged, this, &BrowserWidget::onCurrentItemChanged);
	connect(mModel, &TreeItemModel::loaded, this, &BrowserWidget::onLoaded);
	connect(mModel->getShowColumnsProperty().get(), &Property::changed, this, [=]() { mColumnsFitted = false; });

	mTreeView = new QTreeView(this);
	mTreeView->setModel(mModel);
	mTreeView->setSelectionMode(QAbstractItemView::ExtendedSelection);
	mTreeView->setExpandsOnDoubleClick(false);
	mTreeView->setContextMenuPolicy(Qt::CustomContextMenu);
	if (mConfig.focusShortcut)
	{
		mTreeView->setToolTip("Ctrl+B moves the keyboard focus here from anywhere in the application");
	}
	mTreeView->installEventFilter(this);
	connect(mTreeView.data(), &QTreeView::collapsed, this, &BrowserWidget::onNodeCollapsed);
	connect(mTreeView.data(), &QTreeView::expanded, this, &BrowserWidget::onNodeExpanded);
	connect(mTreeView.data(), &QTreeView::doubleClicked, this, &BrowserWidget::onDoubleClicked);
	connect(mTreeView.data(), &QTreeView::clicked, this, &BrowserWidget::onClicked);
	connect(mTreeView.data(), &QTreeView::customContextMenuRequested, this, &BrowserWidget::onContextMenu);
	mTreeView->header()->setSectionsClickable(true);
	connect(mTreeView->header(), &QHeaderView::sectionClicked, this, [=](int section)
	{
		int group = mModel->getViewGroupForColumn(section);
		if (group >= 0)
		{
			mServices->view()->setActiveViewGroup(group);
		}
	});
	connect(mServices->view().get(), &ViewService::activeViewChanged, mModel, &TreeItemModel::onActiveViewGroupChanged);
	connect(mModel, &TreeItemModel::viewGroupAboutToChange, this, [=](int group, QString uid)
	{
		this->pushViewGroupUndo(group, QString("show/hide in view group %1").arg(group), QStringList(uid));
	});
	mModel->setSelectionModel(mTreeView->selectionModel());

	if (mConfig.showSettings)
	{
		layout->addWidget(this->createSettingsRow());
	}
	if (mConfig.showProperties)
	{
		mPropertiesWidget = new ReplacableContentWidget(this);
		this->showPlaceholder();
		mSplitter = new ControllableSplitter(mOptions.descend("splitter"), this);
		layout->addWidget(mSplitter, 1);
		mSplitter->addLeftWidget(mTreeView, "browser");
		mSplitter->addRightWidget(mPropertiesWidget, "properties");
		mSplitter->setOrientation(BrowserShortcuts::splitterOrientationForSize(this->size()));
	}
	else
	{
		layout->addWidget(mTreeView, 1);
	}
}

std::vector<DataPtr> BrowserWidget::getSelectedData()
{
	return this->getData(expandDataGroups(this->getSelectedRows()));
}

std::vector<TreeNodePtr> BrowserWidget::getSelectedRows()
{
	std::vector<TreeNodePtr> retval;
	QModelIndexList rows = mTreeView ? mTreeView->selectionModel()->selectedRows(0) : QModelIndexList();
	for (const QModelIndex& index : rows)
	{
		TreeNodePtr node = mModel->getNodeFromIndex(index);
		if (node)
		{
			retval.push_back(node);
		}
	}
	return retval;
}

std::vector<TreeNodePtr> BrowserWidget::expandDataGroups(const std::vector<TreeNodePtr>& nodes)
{
	std::vector<TreeNodePtr> retval;
	for (const TreeNodePtr& node : nodes)
	{
		std::vector<TreeNodePtr> children = (node->getType() == "datagroup") ? node->getVisibleChildren() : std::vector<TreeNodePtr>(1, node);
		retval.insert(retval.end(), children.begin(), children.end());
	}
	return retval;
}

QStringList BrowserWidget::getUidsWithChildren(QStringList uids)
{
	QStringList retval;
	for (const QString& uid : uids)
	{
		retval << uid;
		TreeNodePtr node = mModel->repo()->getNode(uid);
		std::vector<TreeNodePtr> children = (node && (node->getType() == "datagroup")) ? node->getVisibleChildren() : std::vector<TreeNodePtr>();
		for (const TreeNodePtr& child : children)
		{
			retval << child->getUid();
		}
	}
	return retval;
}

QSize BrowserWidget::sizeHint() const
{
	QSize retval = BaseWidget::sizeHint();
	if (!mModel)
	{
		retval = QSize(350, 500);
	}
	return retval;
}

void BrowserWidget::resizeEvent(QResizeEvent* event)
{
	BaseWidget::resizeEvent(event);
	if (mSplitter)
	{
		mSplitter->setOrientation(BrowserShortcuts::splitterOrientationForSize(event->size()));
	}
}

bool BrowserWidget::eventFilter(QObject* watched, QEvent* event)
{
	bool retval = false;
	if ((watched == mTreeView) && (event->type() == QEvent::KeyPress))
	{
		retval = this->handleKeyPress(static_cast<QKeyEvent*>(event));
	}
	if (!retval)
	{
		retval = BaseWidget::eventFilter(watched, event);
	}
	return retval;
}

bool BrowserWidget::handleKeyPress(QKeyEvent* event)
{
	bool retval = false;
	if (event->matches(QKeySequence::Undo))
	{
		mUndo.undo();
		retval = true;
	}
	Qt::KeyboardModifiers modifiers = event->modifiers() & ~Qt::KeypadModifier;
	int group = BrowserShortcuts::viewGroupFromKey(event->key());
	bool allowedModifiers = (modifiers == Qt::NoModifier) || ((group >= 0) && (modifiers == Qt::ShiftModifier));
	if (event->key() == Qt::Key_Space)
	{
		group = mModel->getActiveViewGroup();
	}
	if (!retval && allowedModifiers && mModel->hasViewGroupColumn(group))
	{
		this->toggleInViewGroup(this->getSelectedNodes(), group);
		retval = true;
	}
	return retval;
}

void BrowserWidget::onDoubleClicked(const QModelIndex& index)
{
	TreeNodePtr node = mModel->getNodeFromIndex(index);
	std::vector<TreeNodePtr> nodes;
	if (node)
	{
		nodes.push_back(node);
	}
	int group = mModel->getActiveViewGroup();
	bool isCheckBoxColumn = mModel->isViewGroupColumn(index.column()) || this->isEditableColor(index);
	bool hasVisibility = mModel->hasViewGroupColumn(group) && BrowserShortcuts::hasVisibility(this->getViewGroupStates(nodes, group));
	if (!isCheckBoxColumn && hasVisibility)
	{
		this->toggleInViewGroup(nodes, group);
	}
	else if (!isCheckBoxColumn)
	{
		QModelIndex nameIndex = index.sibling(index.row(), 0);
		mTreeView->setExpanded(nameIndex, !mTreeView->isExpanded(nameIndex));
	}
}

void BrowserWidget::onClicked(const QModelIndex& index)
{
	if (this->isEditableColor(index))
	{
		this->editColor(mModel->getNodeFromIndex(index));
	}
}

bool BrowserWidget::isEditableColor(const QModelIndex& index)
{
	TreeNodePtr node = mModel->getNodeFromIndex(index);
	return node && mModel->isColorColumn(index.column()) && node->isColorEditable();
}

void BrowserWidget::editColor(TreeNodePtr node)
{
	QColor oldColor = node->getColor().value<QColor>();
	QColor newColor = QColorDialog::getColor(oldColor, this, QString("Color of %1").arg(node->getName()),
											 QColorDialog::ShowAlphaChannel | QColorDialog::DontUseNativeDialog);
	if (newColor.isValid() && (newColor != oldColor))
	{
		QString uid = node->getUid();
		node->setColor(newColor);
		mUndo.push("color change", [=]()
		{
			TreeNodePtr current = mModel->repo()->getNode(uid);
			if (current)
			{
				current->setColor(oldColor);
			}
			this->refreshTree();
		});
		this->refreshTree();
	}
}

std::vector<TreeNodePtr> BrowserWidget::getSelectedNodes()
{
	std::vector<TreeNodePtr> retval = this->getSelectedRows();
	if (retval.empty() && mModel->getCurrentItem())
	{
		retval.push_back(mModel->getCurrentItem());
	}
	return retval;
}

std::vector<QVariant> BrowserWidget::getViewGroupStates(const std::vector<TreeNodePtr>& nodes, int group) const
{
	std::vector<QVariant> retval;
	for (const TreeNodePtr& node : expandDataGroups(nodes))
	{
		retval.push_back(node->getViewGroupVisibility(group));
	}
	return retval;
}

void BrowserWidget::toggleInViewGroup(std::vector<TreeNodePtr> nodes, int group)
{
	bool visible = BrowserShortcuts::visibilityAfterToggle(this->getViewGroupStates(nodes, group));
	this->setInViewGroup(nodes, group, visible);
}

void BrowserWidget::setInViewGroup(std::vector<TreeNodePtr> nodes, int group, bool visible)
{
	std::vector<TreeNodePtr> changed;
	for (const TreeNodePtr& node : expandDataGroups(nodes))
	{
		QVariant state = node->getViewGroupVisibility(group);
		bool isShown = state.isValid() && (state.toInt() != Qt::Unchecked);
		if (state.isValid() && (isShown != visible))
		{
			changed.push_back(node);
		}
	}
	if (!changed.empty())
	{
		QStringList uids;
		for (const TreeNodePtr& node : changed)
		{
			uids << node->getUid();
		}
		this->pushViewGroupUndo(group, QString("%1 in view group %2").arg(visible ? "show" : "hide").arg(group), uids);
	}
	for (const TreeNodePtr& node : changed)
	{
		node->setViewGroupVisibility(group, visible);
	}
	mTreeView->viewport()->update();
}

void BrowserWidget::onContextMenu(const QPoint& pos)
{
	QMenu menu(this);
	std::vector<TreeNodePtr> nodes = this->getSelectedNodes();
	if (mUndo.canUndo())
	{
		QAction* undo = menu.addAction(QString("Undo %1").arg(mUndo.getUndoDescription()));
		undo->setShortcut(QKeySequence::Undo);
		connect(undo, &QAction::triggered, this, [=]() { mUndo.undo(); });
		menu.addSeparator();
	}
	this->addViewGroupActions(&menu, nodes);
	menu.addSeparator();
	this->addSetParentMenu(&menu, this->getData(nodes));
	this->addDeleteAction(&menu, nodes);
	menu.exec(mTreeView->viewport()->mapToGlobal(pos));
}

std::vector<DataPtr> BrowserWidget::getData(const std::vector<TreeNodePtr>& nodes) const
{
	std::vector<DataPtr> retval;
	for (const TreeNodePtr& node : nodes)
	{
		DataPtr data = mServices->patient()->getData(node->getUid());
		if (data && (node->getType() == "data"))
		{
			retval.push_back(data);
		}
	}
	return retval;
}

void BrowserWidget::addSetParentMenu(QMenu* menu, std::vector<DataPtr> datas)
{
	if (!datas.empty())
	{
		QMenu* submenu = menu->addMenu("Set parent");
		submenu->setToolTipsVisible(true);
		QString current = datas.front()->getParentSpace();
		this->addSetParentAction(submenu, datas, "", "<none>", current);
		submenu->addSeparator();
		for (const DataPtr& candidate : this->getParentCandidates(datas))
		{
			this->addSetParentAction(submenu, datas, candidate->getUid(), candidate->getName(), current);
		}
	}
}

std::vector<DataPtr> BrowserWidget::getParentCandidates(const std::vector<DataPtr>& children) const
{
	std::map<QString, DataPtr> all = mServices->patient()->getDatas();
	std::map<QString, QString> parentOf;
	for (std::map<QString, DataPtr>::iterator iter = all.begin(); iter != all.end(); ++iter)
	{
		parentOf[iter->first] = iter->second->getParentSpace();
	}
	std::vector<DataPtr> retval;
	for (std::map<QString, DataPtr>::iterator iter = all.begin(); iter != all.end(); ++iter)
	{
		bool wouldMakeCycle = false;
		for (const DataPtr& child : children)
		{
			wouldMakeCycle = wouldMakeCycle || BrowserShortcuts::isInSubtree(iter->first, child->getUid(), parentOf);
		}
		if (!wouldMakeCycle)
		{
			retval.push_back(iter->second);
		}
	}
	std::stable_sort(retval.begin(), retval.end(), [](const DataPtr& a, const DataPtr& b)
	{
		return BrowserShortcuts::isSortedBefore(a->getType(), a->getName(), b->getType(), b->getName());
	});
	return retval;
}

void BrowserWidget::addSetParentAction(QMenu* menu, std::vector<DataPtr> datas, QString parentUid, QString text, QString current)
{
	QAction* action = menu->addAction(text);
	action->setCheckable(true);
	action->setChecked(parentUid == current);
	action->setToolTip("Data connected to a parent move together with it in registrations");
	connect(action, &QAction::triggered, this, [=]()
	{
		std::vector<std::function<void()> > undoFunctions;
		for (const DataPtr& data : datas)
		{
			undoFunctions.push_back(this->setParentWithUndo(data, parentUid));
		}
		mUndo.push("set parent", [=]()
		{
			for (const std::function<void()>& undoFunction : undoFunctions)
			{
				undoFunction();
			}
			this->refreshTree();
		});
		this->refreshTree();
	});
}

std::function<void()> BrowserWidget::setParentWithUndo(DataPtr data, QString parentUid)
{
	RegistrationHistoryPtr history = data->get_rMd_History();
	std::vector<ParentSpace> before = history->getParentSpaces();
	QDateTime activeTime = history->getActiveTime();
	history->addParentSpace(parentUid);
	std::vector<ParentSpace> added;
	for (const ParentSpace& entry : history->getParentSpaces())
	{
		if (std::find(before.begin(), before.end(), entry) == before.end())
		{
			added.push_back(entry);
		}
	}
	return [=]()
	{
		for (const ParentSpace& entry : added)
		{
			history->removeParentSpace(entry);
		}
		history->setActiveTime(activeTime);
	};
}

void BrowserWidget::addDeleteAction(QMenu* menu, std::vector<TreeNodePtr> nodes)
{
	std::vector<TreeNodePtr> removable;
	for (const TreeNodePtr& node : nodes)
	{
		if (node->isRemovable())
		{
			removable.push_back(node);
		}
	}
	if (!removable.empty())
	{
		QAction* action = menu->addAction(QIcon(":/icons/open_icon_library/edit-delete-2.png"), "Delete...");
		connect(action, &QAction::triggered, this, [=]() { this->deleteNodes(removable); });
	}
}

void BrowserWidget::deleteNodes(std::vector<TreeNodePtr> nodes)
{
	QString question = (nodes.size() == 1)
			? QString("Delete %1 from the patient?").arg(nodes.front()->getName())
			: QString("Delete %1 items from the patient?").arg(nodes.size());
	if (QMessageBox::question(this, "Delete", question) == QMessageBox::Yes)
	{
		this->pushDeleteUndo(this->getData(nodes));
		for (const TreeNodePtr& node : nodes)
		{
			node->remove();
		}
		this->showPlaceholder();
	}
}

void BrowserWidget::pushDeleteUndo(std::vector<DataPtr> datas)
{
	QStringList uids;
	for (const DataPtr& data : datas)
	{
		uids << data->getUid();
	}
	std::vector<std::map<QString, DataViewProperties> > views;
	for (unsigned group = 0; group < mServices->view()->groupCount(); ++group)
	{
		views.push_back(this->getViewGroupProperties(group, uids));
	}
	mUndo.remove("delete");
	mUndo.push("delete", [=]()
	{
		for (const DataPtr& data : datas)
		{
			mServices->patient()->insertData(data);
		}
		for (unsigned group = 0; group < views.size(); ++group)
		{
			this->restoreViewGroupProperties(group, views[group]);
		}
		this->refreshTree();
	});
}

void BrowserWidget::pushViewGroupUndo(int group, QString description, QStringList uids)
{
	std::map<QString, DataViewProperties> before = this->getViewGroupProperties(group, this->getUidsWithChildren(uids));
	mUndo.push(description, [=]()
	{
		this->restoreViewGroupProperties(group, before);
		mTreeView->viewport()->update();
	});
}

std::map<QString, DataViewProperties> BrowserWidget::getViewGroupProperties(int group, QStringList uids) const
{
	std::map<QString, DataViewProperties> retval;
	ViewGroupDataPtr groupData = mServices->view()->getGroup(group);
	for (int i = 0; (i < uids.size()) && groupData; ++i)
	{
		retval[uids[i]] = groupData->getProperties(uids[i]);
	}
	return retval;
}

void BrowserWidget::restoreViewGroupProperties(int group, const std::map<QString, DataViewProperties>& properties)
{
	ViewGroupDataPtr groupData = mServices->view()->getGroup(group);
	for (std::map<QString, DataViewProperties>::const_iterator iter = properties.begin(); (iter != properties.end()) && groupData; ++iter)
	{
		bool exists = bool(mServices->patient()->getData(iter->first));
		DataViewProperties current = groupData->getProperties(iter->first);
		bool same = (current.hasVolume3D() == iter->second.hasVolume3D())
				&& (current.hasSlice3D() == iter->second.hasSlice3D())
				&& (current.hasSlice2D() == iter->second.hasSlice2D());
		if (exists && !same)
		{
			groupData->setProperties(iter->first, iter->second);
		}
	}
}

void BrowserWidget::refreshTree()
{
	mModel->repo()->invalidate();
	this->setModified();
}

QWidget* BrowserWidget::createSettingsRow()
{
	QWidget* row = new QWidget(this);
	QHBoxLayout* layout = new QHBoxLayout(row);
	layout->setMargin(0);
	layout->addStretch();
	QToolButton* button = new QToolButton(row);
	button->setIcon(QIcon(":/icons/open_icon_library/system-run-5.png"));
	button->setAutoRaise(true);
	button->setToolTip("Browser settings: item types and columns");
	connect(button, &QToolButton::clicked, this, [=]() { this->showSettingsPopup(button); });
	layout->addWidget(button);
	return row;
}

void BrowserWidget::showSettingsPopup(QWidget* anchor)
{
	QFrame* popup = new QFrame(this, Qt::Popup);
	popup->setAttribute(Qt::WA_DeleteOnClose);
	popup->setFrameStyle(QFrame::StyledPanel);
	QVBoxLayout* layout = new QVBoxLayout(popup);
	this->addCheckBoxes(layout, mModel->repo()->getVisibilityProperty());
	this->addCheckBoxes(layout, mModel->getShowColumnsProperty());
	QCheckBox* dataText = new QCheckBox("Data names in views", popup);
	dataText->setToolTip("Show the names of the data in the views. The same as Show Data Text in the preferences");
	dataText->setChecked(settings()->value("View/showDataText").toBool());
	connect(dataText, &QCheckBox::toggled, this, [](bool on) { settings()->setValue("View/showDataText", on); });
	layout->addWidget(dataText);
	popup->adjustSize();
	QPoint position = anchor->mapToGlobal(QPoint(anchor->width() - popup->width(), anchor->height()));
	popup->move(position);
	popup->show();
}

void BrowserWidget::addCheckBoxes(QVBoxLayout* layout, StringListPropertyPtr property)
{
	layout->addWidget(new QLabel(QString("<b>%1</b>").arg(property->getDisplayName())));
	QGridLayout* grid = new QGridLayout;
	layout->addLayout(grid);
	int columns = 3;
	QStringList range = property->getValueRange();
	for (int i = 0; i < range.size(); ++i)
	{
		QString value = range[i];
		QCheckBox* box = new QCheckBox(property->convertInternal2Display(value));
		box->setChecked(property->getValue().contains(value));
		grid->addWidget(box, i / columns, i % columns);
		connect(box, &QCheckBox::toggled, this, [=](bool checked)
		{
			QStringList values = property->getValue();
			values.removeAll(value);
			if (checked)
			{
				values.push_back(value);
			}
			property->setValue(values);
		});
	}
}

void BrowserWidget::addViewGroupActions(QMenu* menu, std::vector<TreeNodePtr> nodes)
{
	int activeGroup = mModel->getActiveViewGroup();
	for (int group = 0; mModel->hasViewGroupColumn(group); ++group)
	{
		std::vector<QVariant> states = this->getViewGroupStates(nodes, group);
		if (BrowserShortcuts::hasVisibility(states))
		{
			QString active = (group == activeGroup) ? " (active)" : "";
			QAction* action = menu->addAction(QString("Show in view group %1%2").arg(group).arg(active));
			action->setShortcut(QKeySequence(Qt::Key_0 + group));
			action->setCheckable(true);
			action->setChecked(!BrowserShortcuts::visibilityAfterToggle(states));
			connect(action, &QAction::triggered, this, [=](bool checked) { this->setInViewGroup(nodes, group, checked); });
		}
	}
}

void BrowserWidget::onNodeCollapsed(const QModelIndex & index)
{
	if (!mExpanding)
	{
		QString uid = mModel->getNodeFromIndex(index)->getUid();
		mExpanded.remove(uid);
		mCollapsed.insert(uid);
	}
}

void BrowserWidget::onNodeExpanded(const QModelIndex & index)
{
	if (!mExpanding)
	{
		QString uid = mModel->getNodeFromIndex(index)->getUid();
		mCollapsed.remove(uid);
		mExpanded.insert(uid);
	}
}

BrowserWidget::~BrowserWidget()
{
	if (mFocusShortcut)
	{
		mFocusShortcut->deleteLater();
	}
}

void BrowserWidget::prePaintEvent()
{
	if (!mModel)
		this->createGUI();
	mModel->update();
	this->resetView();
}

void BrowserWidget::expandNodes(QModelIndex index)
{
	TreeNodePtr node = mModel->getNodeFromIndex(index);
	QString uid = node->getUid();
	bool userChoice = mExpanded.contains(uid) || mCollapsed.contains(uid);
	bool defaultExpanded = !userChoice && node->isDefaultExpanded();
	if (index.isValid() && BrowserShortcuts::shouldExpand(defaultExpanded, mExpanded.contains(uid), mCollapsed.contains(uid)))
	{
		mTreeView->expand(index);
	}
	int rc = mModel->rowCount(index);
	for (int r=0; r<rc; ++r)
	{
		this->expandNodes(mModel->index(r, 0, index));
	}
}

bool BrowserWidget::setCurrentNode(QString uid, QModelIndex index)
{
	TreeNodePtr node = mModel->getNodeFromIndex(index);

	if (node && (node->getUid()==uid))
	{
		mTreeView->selectionModel()->setCurrentIndex(index, QItemSelectionModel::Select);
		return true;
	}

	int rc = mModel->rowCount(index);
	for (int r=0; r<rc; ++r)
	{
		QModelIndex child = mModel->index(r, 0, index);
		if (this->setCurrentNode(uid, child))
			return true;
	}
	return false;
}

void BrowserWidget::resetView()
{

	mExpanding = true;
	this->expandNodes(QModelIndex());
	mExpanding = false;
	if (!mColumnsFitted)
	{
		for (int i=0; i<mModel->columnCount(); ++i)
		{
			mTreeView->resizeColumnToContents(i);
		}
		mColumnsFitted = (mModel->rowCount() > 0);
	}

	mModel->setActivateCurrent(false);
	this->setCurrentNode(mActiveNodeUid, QModelIndex());
	mModel->setActivateCurrent(true);
}

void BrowserWidget::onLoaded()
{
	mExpanded.clear();
	mCollapsed.clear();
	mColumnsFitted = false;
	this->setModified();
}

void BrowserWidget::onCurrentItemChanged()
{

	TreeNodePtr node = mModel->getCurrentItem();

	if (node->getUid() == mActiveNodeUid)
		return;
	if (node->getUid() == mModel->repo()->getTopNode()->getUid())
		return;

	if (node)
	{
		mActiveNodeUid = node->getUid();
	}
	if (node && mPropertiesWidget)
	{
		mPropertiesWidget->setWidget(node->createPropertiesWidget());
	}
}

}//end namespace cx
