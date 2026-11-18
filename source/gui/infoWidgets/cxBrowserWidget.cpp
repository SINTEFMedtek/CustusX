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
#include <QSplitter>
#include <QMenu>
#include <QLabel>
#include "cxTreeNode.h"
#include "cxPopupToolbarWidget.h"
#include <QWidgetAction>
#include <QCheckBox>
#include "boost/bind/bind.hpp"
#include "cxTreeRepository.h"
#include "cxProfile.h"
#include "cxStringListSelectWidget.h"
#include "cxDataSelectWidget.h"
#include "cxBrowserShortcuts.h"
#include "cxViewService.h"
#include "cxVisServices.h"
#include "cxStringListProperty.h"
#include <QKeyEvent>
#include <QActionGroup>
#include <algorithm>
#include <QResizeEvent>

namespace cx
{

BrowserWidget::BrowserWidget(QWidget* parent, VisServicesPtr services) :
	BaseWidget(parent, "BrowserWidget", "Browser"),
	mServices(services),
	mModel(NULL),
	mSplitter(NULL)
{
	mOptions = profile()->getXmlSettings().descend(this->objectName());
	this->setModified();
}

void BrowserWidget::createGUI()
{
	QVBoxLayout* layout = new QVBoxLayout(this);
	layout->setMargin(0);
	layout->setSpacing(0);

	mModel = new TreeItemModel(mOptions.descend("model"), mServices, this);
	connect(mModel, &TreeItemModel::modelAboutToBeReset, this, &BrowserWidget::setModified);
	connect(mModel, &TreeItemModel::currentItemChanged, this, &BrowserWidget::onCurrentItemChanged);
	connect(mModel, &TreeItemModel::loaded, this, &BrowserWidget::onLoaded);

	mTreeView = new QTreeView(this);
	mTreeView->setModel(mModel);
	mTreeView->setSelectionMode(QAbstractItemView::ExtendedSelection);
	mTreeView->setExpandsOnDoubleClick(false);
	mTreeView->setContextMenuPolicy(Qt::CustomContextMenu);
	mTreeView->installEventFilter(this);
	connect(mTreeView.data(), &QTreeView::collapsed, this, &BrowserWidget::onNodeCollapsed);
	connect(mTreeView.data(), &QTreeView::expanded, this, &BrowserWidget::onNodeExpanded);
	connect(mTreeView.data(), &QTreeView::doubleClicked, this, &BrowserWidget::onDoubleClicked);
	connect(mTreeView.data(), &QTreeView::customContextMenuRequested, this, &BrowserWidget::onContextMenu);
	connect(mServices->view().get(), &ViewService::activeViewChanged, mModel, &TreeItemModel::onActiveViewGroupChanged);
	mModel->setSelectionModel(mTreeView->selectionModel());

	mPopupWidget = new PopupToolbarWidget(this);
	connect(mPopupWidget, &PopupToolbarWidget::popup, this, &BrowserWidget::onPopup);
	layout->addWidget(mPopupWidget);
	mPopupWidget->setPopupVisible(this->getShowToolbarOption().readValue(QString::number(false)).toInt());

	mPropertiesWidget = new ReplacableContentWidget(this);
	mPropertiesWidget->setWidgetDeleteOld(new QLabel("no\nproperties\nselected"));

	mSplitter = new ControllableSplitter(mOptions.descend("splitter"), this);
	layout->addWidget(mSplitter, 1);
	mSplitter->addLeftWidget(mTreeView, "browser");
	mSplitter->addRightWidget(mPropertiesWidget, "properties");
	mSplitter->setOrientation(BrowserShortcuts::splitterOrientationForSize(this->size()));

	this->createButtonWidget(mPopupWidget->getToolbar());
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
	Qt::KeyboardModifiers modifiers = event->modifiers() & ~Qt::KeypadModifier;
	int group = BrowserShortcuts::viewGroupFromKey(event->key());
	bool allowedModifiers = (modifiers == Qt::NoModifier) || ((group >= 0) && (modifiers == Qt::ShiftModifier));
	if (event->key() == Qt::Key_Space)
	{
		group = mModel->getActiveViewGroup();
	}
	if (allowedModifiers && mModel->hasViewGroupColumn(group))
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
	bool isCheckBoxColumn = mModel->isViewGroupColumn(index.column());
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

std::vector<TreeNodePtr> BrowserWidget::getSelectedNodes()
{
	std::vector<TreeNodePtr> retval;
	QModelIndexList rows = mTreeView->selectionModel()->selectedRows(0);
	for (const QModelIndex& index : rows)
	{
		TreeNodePtr node = mModel->getNodeFromIndex(index);
		if (node)
		{
			retval.push_back(node);
		}
	}
	if (retval.empty() && mModel->getCurrentItem())
	{
		retval.push_back(mModel->getCurrentItem());
	}
	return retval;
}

std::vector<QVariant> BrowserWidget::getViewGroupStates(const std::vector<TreeNodePtr>& nodes, int group) const
{
	std::vector<QVariant> retval;
	for (const TreeNodePtr& node : nodes)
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
	for (const TreeNodePtr& node : nodes)
	{
		QVariant state = node->getViewGroupVisibility(group);
		bool isShown = state.isValid() && (state.toInt() != Qt::Unchecked);
		if (state.isValid() && (isShown != visible))
		{
			node->setViewGroupVisibility(group, visible);
		}
	}
	mTreeView->viewport()->update();
}

void BrowserWidget::onContextMenu(const QPoint& pos)
{
	QMenu menu(this);
	this->addViewGroupActions(&menu, this->getSelectedNodes());
	menu.addSeparator();
	this->addStringPropertyMenu(&menu, mModel->repo()->getModeProperty());
	this->addStringListPropertyMenu(&menu, mModel->repo()->getVisibilityProperty());
	this->addStringListPropertyMenu(&menu, mModel->getShowColumnsProperty());
	menu.exec(mTreeView->viewport()->mapToGlobal(pos));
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

void BrowserWidget::addStringPropertyMenu(QMenu* menu, StringPropertyPtr property)
{
	QMenu* submenu = menu->addMenu(property->getDisplayName());
	submenu->setToolTipsVisible(true);
	submenu->setToolTip(property->getHelp());
	QActionGroup* group = new QActionGroup(submenu);
	QStringList range = property->getValueRange();
	for (const QString& value : range)
	{
		QAction* action = submenu->addAction(property->convertInternal2Display(value));
		action->setCheckable(true);
		action->setChecked(property->getValue() == value);
		group->addAction(action);
		connect(action, &QAction::triggered, this, [=]() { property->setValue(value); });
	}
}

void BrowserWidget::addStringListPropertyMenu(QMenu* menu, StringListPropertyPtr property)
{
	QMenu* submenu = menu->addMenu(property->getDisplayName());
	QStringList range = property->getValueRange();
	for (const QString& value : range)
	{
		QAction* action = submenu->addAction(property->convertInternal2Display(value));
		action->setCheckable(true);
		action->setChecked(property->getValue().contains(value));
		connect(action, &QAction::triggered, this, [=](bool checked)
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

void BrowserWidget::onNodeCollapsed(const QModelIndex & index)
{
	mExpanded.removeAll(mModel->getNodeFromIndex(index)->getUid());
}

void BrowserWidget::onNodeExpanded(const QModelIndex & index)
{
	QString uid = mModel->getNodeFromIndex(index)->getUid();
	if (!mExpanded.contains(uid))
		mExpanded.push_back(uid);
}

void BrowserWidget::onPopup()
{
	this->getShowToolbarOption().writeValue(QString::number(mPopupWidget->popupIsVisible()));
}

BrowserWidget::~BrowserWidget()
{
}

void BrowserWidget::prePaintEvent()
{
	if (!mModel)
		this->createGUI();
	mPopupWidget->refresh();
	mModel->update();
	this->resetView();
}

void BrowserWidget::updateNodeName()
{
	TreeNodePtr node =  mModel->getCurrentItem();

	if (mName->actions().empty())
		mName->addAction(node->getIcon(), QLineEdit::LeadingPosition);
	else
		mName->actions().front()->setIcon(node->getIcon());


	mName->setText(node->getName());

	int height = mName->height();

	QFontMetrics fm(QFont("", 0));
	mName->setFixedSize(fm.horizontalAdvance(mName->text())+height*2, height);

}


void BrowserWidget::createButtonWidget(QWidget* widget)
{
	QHBoxLayout* buttonLayout = new QHBoxLayout(widget);
	buttonLayout->setMargin(0);
	buttonLayout->setSpacing(0);

	StringListSelectWidget* visibility = new StringListSelectWidget(this, mModel->repo()->getVisibilityProperty());
	visibility->showLabel(false);
	visibility->setIcon(QIcon(":/icons/open_icon_library/arrange_vertical.png"));
	buttonLayout->addWidget(visibility);

	LabeledComboBoxWidget* mode = new LabeledComboBoxWidget(this, mModel->repo()->getModeProperty());
	mode->showLabel(false);
	buttonLayout->addSpacing(8);
	buttonLayout->addWidget(mode);
	buttonLayout->setStretch(buttonLayout->count()-1, 0);

	StringListSelectWidget* columns = new StringListSelectWidget(this, mModel->getShowColumnsProperty());
	columns->showLabel(false);
	columns->setIcon(QIcon(":/icons/open_icon_library/arrange_horizontal.png"));
	buttonLayout->addWidget(columns);

	buttonLayout->addSpacing(8);

	// everything being added after this will be aligned to the right side
	buttonLayout->addStretch(1);

	mRemoveButton = new EraseDataToolButton(this);
	connect(mRemoveButton, &EraseDataToolButton::eraseData, this, &BrowserWidget::eraseCurrentNode);
	buttonLayout->addWidget(mRemoveButton);

	mName = new QLineEdit;
	mName->setReadOnly(true);
	buttonLayout->addWidget(mName);

	QToolButton* button;
	button = new CXSmallToolButton();
	button->setDefaultAction(mSplitter->getMoveLeftAction());
	buttonLayout->addWidget(button);

	button = new CXSmallToolButton();
	button->setDefaultAction(mSplitter->getMoveRightAction());
	buttonLayout->addWidget(button);
}

XmlOptionItem BrowserWidget::getShowToolbarOption()
{
	return XmlOptionItem("show_toolbar", mOptions.getElement());
}

void BrowserWidget::expandDefault(QModelIndex index)
{
	TreeNodePtr node = mModel->getNodeFromIndex(index);
	if (!node->isDefaultExpanded())
		return;

	mTreeView->expand(index);

	int rc = mModel->rowCount(index);
	for (int r=0; r<rc; ++r)
	{
		QModelIndex child = mModel->index(r, 0, index);
		this->expandDefault(child);
	}
}

void BrowserWidget::expandRestore(QModelIndex index)
{
	TreeNodePtr node = mModel->getNodeFromIndex(index);
	if (index.isValid() && !mExpanded.contains(node->getUid()))
		return;

	mTreeView->expand(index);

	int rc = mModel->rowCount(index);
	for (int r=0; r<rc; ++r)
	{
		QModelIndex child = mModel->index(r, 0, index);
		this->expandRestore(child);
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
	mTreeView->setRootIsDecorated(mModel->repo()->getMode()!="spaces");

	if (mExpanded.empty())
	{
		this->expandDefault(QModelIndex());

		for (unsigned i=0; i<mModel->columnCount(); ++i)
			mTreeView->resizeColumnToContents(i);
	}
	else
	{
		this->expandRestore(QModelIndex());
	}

	this->setCurrentNode(mActiveNodeUid, QModelIndex());

}

void BrowserWidget::onLoaded()
{
	mExpanded.clear();
	this->setModified();
}

void BrowserWidget::onCurrentItemChanged()
{

	TreeNodePtr node = mModel->getCurrentItem();

	if (node->getUid() == mActiveNodeUid)
		return;
	if (node->getUid() == mModel->repo()->getTopNode()->getUid())
		return;

	mRemoveButton->setEnabled(node && node->isRemovable());
	this->updateNodeName();

	if (node)
	{
		mActiveNodeUid = node->getUid();
		std::shared_ptr<QWidget> widget = node->createPropertiesWidget();
		mPropertiesWidget->setWidget(widget);
	}
}

void BrowserWidget::eraseCurrentNode()
{
	TreeNodePtr node = mModel->getCurrentItem();
	if (!node)
		return;

	node->remove();
}

}//end namespace cx
