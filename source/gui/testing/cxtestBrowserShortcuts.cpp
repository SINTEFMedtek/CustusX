/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "catch.hpp"

#include <QVariant>
#include <QSize>
#include <QColor>
#include "cxBrowserShortcuts.h"
#include "cxBrowserUndoStack.h"
#include "cxTreeRepository.h"
#include "cxTreeNode.h"
#include "cxVisServices.h"
#include "cxDataInterface.h"
#include "cxImage.h"
#include "cxtestUtilities.h"
#include "cxtestSessionStorageTestFixture.h"
#include "cxPatientModelService.h"
#include "cxRegistrationTransform.h"
#include "cxTreeItemModel.h"
#include "cxBrowserWidget.h"
#include <QTreeView>
#include <QApplication>
#include "cxXmlOptionItem.h"
#include "cxDynamicMainWindowWidgets.h"
#include <QMainWindow>
#include <QMenu>
#include "cxDataGroupTreeNode.h"
#include "cxMesh.h"
#include "cxViewService.h"
#include "cxViewGroupData.h"
#include "cxStringListProperty.h"
#include "cxNavigation.h"
#include "cxTrackingService.h"
#include "cxTool.h"

namespace cxtest
{

TEST_CASE("BrowserShortcuts: number keys select view group", "[unit][gui]")
{
	CHECK(cx::BrowserShortcuts::viewGroupFromKey(Qt::Key_0) == 0);
	CHECK(cx::BrowserShortcuts::viewGroupFromKey(Qt::Key_3) == 3);
	CHECK(cx::BrowserShortcuts::viewGroupFromKey(Qt::Key_9) == 9);
	CHECK(cx::BrowserShortcuts::viewGroupFromKey(Qt::Key_A) == -1);
	CHECK(cx::BrowserShortcuts::viewGroupFromKey(Qt::Key_Space) == -1);
}

TEST_CASE("BrowserShortcuts: toggle shows all if any item is hidden", "[unit][gui]")
{
	QVariant hidden = Qt::CheckState(Qt::Unchecked);
	QVariant partly = Qt::CheckState(Qt::PartiallyChecked);
	QVariant shown = Qt::CheckState(Qt::Checked);
	QVariant noVisibility;

	CHECK(cx::BrowserShortcuts::visibilityAfterToggle({hidden}));
	CHECK_FALSE(cx::BrowserShortcuts::visibilityAfterToggle({shown}));
	CHECK_FALSE(cx::BrowserShortcuts::visibilityAfterToggle({partly}));
	CHECK(cx::BrowserShortcuts::visibilityAfterToggle({shown, hidden}));
	CHECK_FALSE(cx::BrowserShortcuts::visibilityAfterToggle({shown, partly}));
	CHECK(cx::BrowserShortcuts::visibilityAfterToggle({noVisibility, hidden}));
	CHECK_FALSE(cx::BrowserShortcuts::visibilityAfterToggle({noVisibility}));
	CHECK_FALSE(cx::BrowserShortcuts::visibilityAfterToggle({}));
}

TEST_CASE("BrowserShortcuts: items without view group visibility are ignored", "[unit][gui]")
{
	QVariant noVisibility;
	QVariant hidden = Qt::CheckState(Qt::Unchecked);

	CHECK_FALSE(cx::BrowserShortcuts::hasVisibility({}));
	CHECK_FALSE(cx::BrowserShortcuts::hasVisibility({noVisibility}));
	CHECK(cx::BrowserShortcuts::hasVisibility({noVisibility, hidden}));
}

TEST_CASE("BrowserShortcuts: properties go below the tree in a tall widget", "[unit][gui]")
{
	CHECK(cx::BrowserShortcuts::splitterOrientationForSize(QSize(300, 800)) == Qt::Vertical);
	CHECK(cx::BrowserShortcuts::splitterOrientationForSize(QSize(800, 300)) == Qt::Horizontal);
	CHECK(cx::BrowserShortcuts::splitterOrientationForSize(QSize(400, 400)) == Qt::Horizontal);
}

TEST_CASE("BrowserShortcuts: data are sorted by type, then name", "[unit][gui]")
{
	CHECK(cx::BrowserShortcuts::isSortedBefore("image", "b", "trackedStream", "a"));
	CHECK(cx::BrowserShortcuts::isSortedBefore("trackedStream", "z", "mesh", "a"));
	CHECK(cx::BrowserShortcuts::isSortedBefore("mesh", "z", "pointMetric", "a"));
	CHECK(cx::BrowserShortcuts::isSortedBefore("distanceMetric", "z", "unknownType", "a"));
	CHECK(cx::BrowserShortcuts::isSortedBefore("image", "a", "image", "b"));
	CHECK_FALSE(cx::BrowserShortcuts::isSortedBefore("image", "b", "image", "a"));
}

TEST_CASE("BrowserShortcuts: data without children are sorted before data with children", "[unit][gui]")
{
	CHECK(cx::BrowserShortcuts::isSortedBefore(false, "mesh", "z", true, "image", "a"));
	CHECK_FALSE(cx::BrowserShortcuts::isSortedBefore(true, "image", "a", false, "mesh", "z"));
	CHECK(cx::BrowserShortcuts::isSortedBefore(true, "image", "a", true, "image", "b"));
	CHECK(cx::BrowserShortcuts::isSortedBefore(false, "image", "z", false, "mesh", "a"));
}

TEST_CASE("BrowserShortcuts: a parent must not be in the subtree of its child", "[unit][gui]")
{
	std::map<QString, QString> parentOf;
	parentOf["root"] = "";
	parentOf["child"] = "root";
	parentOf["grandchild"] = "child";
	parentOf["loopA"] = "loopB";
	parentOf["loopB"] = "loopA";

	CHECK(cx::BrowserShortcuts::isInSubtree("child", "child", parentOf));
	CHECK(cx::BrowserShortcuts::isInSubtree("grandchild", "root", parentOf));
	CHECK_FALSE(cx::BrowserShortcuts::isInSubtree("root", "child", parentOf));
	CHECK_FALSE(cx::BrowserShortcuts::isInSubtree("loopA", "root", parentOf));
	CHECK(cx::BrowserShortcuts::isInSubtree("loopA", "loopB", parentOf));
}

TEST_CASE("BrowserShortcuts: tool color and status text", "[unit][gui]")
{
	CHECK(cx::BrowserShortcuts::toolStatusColor(false, true, "") == QColor("darkgray"));
	CHECK(cx::BrowserShortcuts::toolStatusColor(true, false, "out of volume") == QColor("red"));
	CHECK(cx::BrowserShortcuts::toolStatusColor(true, true, "out of volume") == QColor("orange"));
	CHECK(cx::BrowserShortcuts::toolStatusColor(true, true, "") == QColor("green"));
	CHECK(cx::BrowserShortcuts::toolStatusText(true, true, "out of volume").contains("out of volume"));
	CHECK(cx::BrowserShortcuts::toolStatusText(true, false, "").contains("Not visible"));
}

TEST_CASE("StringPropertyParentFrame: no parent and missing parents are named", "[unit][gui]")
{
	cx::ImagePtr parent = cxtest::Utilities::create3DImage();
	CHECK(cx::StringPropertyParentFrame::getParentDisplayName("", cx::DataPtr()) == "<none>");
	CHECK(cx::StringPropertyParentFrame::getParentDisplayName("deleted_seg", cx::DataPtr()) == "<missing: deleted_seg>");
	CHECK(cx::StringPropertyParentFrame::getParentDisplayName(parent->getUid(), parent) == parent->getName());
}

TEST_CASE("BrowserUndoStack: undo runs the last change first", "[unit][gui]")
{
	cx::BrowserUndoStack stack;
	QStringList undone;
	CHECK_FALSE(stack.canUndo());
	stack.push("first", [&]() { undone << "first"; });
	stack.push("second", [&]() { undone << "second"; });
	CHECK(stack.getUndoDescription() == "second");

	stack.undo();
	CHECK(stack.getUndoDescription() == "first");
	stack.undo();
	CHECK_FALSE(stack.canUndo());
	stack.undo();
	CHECK(undone == QStringList() << "second" << "first");
}

TEST_CASE("BrowserUndoStack: remove drops the changes with a description", "[unit][gui]")
{
	cx::BrowserUndoStack stack;
	QStringList undone;
	stack.push("delete", [&]() { undone << "first delete"; });
	stack.push("hide", [&]() { undone << "hide"; });
	stack.push("delete", [&]() { undone << "second delete"; });
	stack.remove("delete");
	stack.undo();
	CHECK_FALSE(stack.canUndo());
	CHECK(undone == QStringList() << "hide");
}

TEST_CASE("BrowserUndoStack: only the newest changes are kept", "[unit][gui]")
{
	cx::BrowserUndoStack stack(2);
	int calls = 0;
	stack.push("a", [&]() { ++calls; });
	stack.push("b", [&]() { ++calls; });
	stack.push("c", [&]() { ++calls; });
	stack.undo();
	stack.undo();
	CHECK_FALSE(stack.canUndo());
	CHECK(calls == 2);

	stack.push("d", [&]() { ++calls; });
	stack.clear();
	CHECK_FALSE(stack.canUndo());
}

TEST_CASE("TreeRepository: one tree with the spaces, view groups and tool items", "[unit][gui]")
{
	cx::TreeRepositoryPtr repo = cx::TreeRepository::create(cx::XmlOptionFile(), cx::VisServices::getNullObjects());
	repo->update();

	QStringList topLevel;
	for (const cx::TreeNodePtr& node : repo->getTopNode()->getVisibleChildren())
	{
		topLevel << node->getName();
	}
	CHECK(topLevel == QStringList() << "Reference space" << "View groups" << "Metric tools" << "Console");

	QStringList inReference;
	for (const cx::TreeNodePtr& node : repo->getNode(cx::CoordinateSystem(cx::csREF).toString())->getVisibleChildren())
	{
		inReference << node->getName();
	}
	CHECK(inReference.contains("Patient reference"));
}

TEST_CASE("DynamicMainWindowWidgets: widgets in the Browser are not in the Window menu", "[unit][gui]")
{
	QMainWindow mainWindow;
	cx::DynamicMainWindowWidgets widgets(&mainWindow);
	QWidget* shown = new QWidget;
	shown->setObjectName("shown_widget");
	shown->setWindowTitle("Shown");
	QWidget* hidden = new QWidget;
	hidden->setObjectName("hidden_widget");
	hidden->setWindowTitle("Hidden");
	widgets.addAsDockWidget(shown, "Group");
	widgets.addAsDockWidget(hidden, "Group", NULL, false);

	std::unique_ptr<QMenu> menu(widgets.createPopupMenu());
	QStringList titles;
	for (QAction* action : menu->actions().front()->menu()->actions())
	{
		titles << action->text();
	}
	CHECK(titles.contains("Shown"));
	CHECK_FALSE(titles.contains("Hidden"));
	CHECK(widgets.getDockWidget("Hidden"));
}

} // namespace cxtest

namespace
{
QStringList getTreeNames(QAbstractItemModel* model, QModelIndex parent = QModelIndex())
{
	QStringList retval;
	for (int row = 0; row < model->rowCount(parent); ++row)
	{
		for (int column = 0; column < model->columnCount(parent); ++column)
		{
			QModelIndex index = model->index(row, column, parent);
			QString name = model->data(index, Qt::DisplayRole).toString();
			if (!name.isEmpty())
			{
				retval << name;
			}
			retval << getTreeNames(model, index);
		}
	}
	return retval;
}

QModelIndex findIndex(QAbstractItemModel* model, QString name, QModelIndex parent = QModelIndex())
{
	QModelIndex retval;
	for (int row = 0; (row < model->rowCount(parent)) && !retval.isValid(); ++row)
	{
		QModelIndex index = model->index(row, 0, parent);
		retval = (model->data(index, Qt::DisplayRole).toString() == name) ? index : findIndex(model, name, index);
	}
	return retval;
}

void repaint(QWidget* widget)
{
	for (int i = 0; i < 5; ++i)
	{
		widget->repaint();
		qApp->processEvents();
	}
}

}

TEST_CASE("Browser: the name column fits data added after an empty list was shown", "[integration][gui]")
{
	cxtest::SessionStorageTestFixture fixture;
	fixture.createSessions();
	fixture.loadSession1();
	cx::BrowserConfig config;
	config.dataOnly = true;
	cx::BrowserWidget browser(NULL, fixture.mServices, config);
	browser.show();
	repaint(&browser);
	QTreeView* tree = browser.findChild<QTreeView*>();
	REQUIRE(tree);
	REQUIRE(tree->model()->rowCount() == 0);

	cx::ImagePtr image = cxtest::Utilities::create3DImage();
	image->setName("a volume with a long name to show");
	fixture.mServices->patient()->insertData(image);
	repaint(&browser);

	REQUIRE(tree->model()->rowCount() == 1);
	CHECK(tree->columnWidth(0) > tree->fontMetrics().horizontalAdvance(image->getName()));
}

TEST_CASE("Browser: data added after the user expanded a node starts expanded", "[integration][gui]")
{
	cxtest::SessionStorageTestFixture fixture;
	fixture.createSessions();
	fixture.loadSession1();
	cx::ImagePtr first = cxtest::Utilities::create3DImage();
	first->setName("first");
	fixture.mServices->patient()->insertData(first);
	cx::BrowserWidget browser(NULL, fixture.mServices);
	browser.show();
	repaint(&browser);
	QTreeView* tree = browser.findChild<QTreeView*>();
	REQUIRE(tree);
	QModelIndex firstIndex = findIndex(tree->model(), "first");
	REQUIRE(firstIndex.isValid());
	tree->collapse(firstIndex.parent());
	tree->expand(firstIndex.parent());

	cx::ImagePtr second = cxtest::Utilities::create3DImage();
	second->setName("second");
	second->get_rMd_History()->setParentSpace(first->getUid());
	fixture.mServices->patient()->insertData(second);
	cx::ImagePtr third = cxtest::Utilities::create3DImage();
	third->setName("third");
	third->get_rMd_History()->setParentSpace(second->getUid());
	fixture.mServices->patient()->insertData(third);
	repaint(&browser);

	CHECK(tree->isExpanded(findIndex(tree->model(), "first")));
	CHECK(tree->isExpanded(findIndex(tree->model(), "second")));
	QModelIndex thirdIndex = findIndex(tree->model(), "third");
	REQUIRE(thirdIndex.isValid());

	tree->collapse(findIndex(tree->model(), "first"));
	fixture.mServices->patient()->insertData(cxtest::Utilities::create3DImage());
	repaint(&browser);
	CHECK_FALSE(tree->isExpanded(findIndex(tree->model(), "first")));
	tree->expand(findIndex(tree->model(), "first"));
	CHECK(tree->isExpanded(findIndex(tree->model(), "second")));
}

TEST_CASE("Browser: data whose parents lead back to itself are shown", "[integration][gui]")
{
	cxtest::SessionStorageTestFixture fixture;
	fixture.createSessions();
	fixture.loadSession1();
	cx::ImagePtr first = cxtest::Utilities::create3DImage();
	first->setName("first");
	cx::ImagePtr second = cxtest::Utilities::create3DImage();
	second->setName("second");
	first->get_rMd_History()->setParentSpace(second->getUid());
	second->get_rMd_History()->setParentSpace(first->getUid());
	fixture.mServices->patient()->insertData(first);
	fixture.mServices->patient()->insertData(second);

	cx::TreeItemModel model(cx::XmlOptionFile(), fixture.mServices);
	model.update();
	QStringList names = getTreeNames(&model);
	CHECK(names.contains("first"));
	CHECK(names.contains("second"));
}

TEST_CASE("Browser: changing the columns resets the model", "[integration][gui]")
{
	cxtest::SessionStorageTestFixture fixture;
	fixture.createSessions();
	fixture.loadSession1();
	cx::TreeItemModel model(cx::XmlOptionFile(), fixture.mServices);
	model.update();
	int resets = 0;
	QObject::connect(&model, &QAbstractItemModel::modelReset, [&]() { ++resets; });

	model.getShowColumnsProperty()->setValue(QStringList() << "color" << "vg0");

	CHECK(resets == 1);
	CHECK(model.columnCount() == 3);
}

TEST_CASE("Browser: a configured browser lists only the chosen data, with groups under their parent", "[integration][gui]")
{
	cxtest::SessionStorageTestFixture fixture;
	fixture.createSessions();
	fixture.loadSession1();
	cx::ImagePtr volume = cxtest::Utilities::create3DImage();
	volume->setName("volume");
	cx::ImagePtr other = cxtest::Utilities::create3DImage();
	other->setName("other");
	fixture.mServices->patient()->insertData(volume);
	fixture.mServices->patient()->insertData(other);
	cx::MeshPtr segment(new cx::Mesh("segment1", "segment1"));
	segment->get_rMd_History()->setParentSpace(volume->getUid());
	cx::MeshPtr liver(new cx::Mesh("liver", "liver"));
	liver->get_rMd_History()->setParentSpace(volume->getUid());
	fixture.mServices->patient()->insertData(segment);
	fixture.mServices->patient()->insertData(liver);

	cx::BrowserConfig config;
	config.dataOnly = true;
	config.dataFilter = [other](cx::DataPtr data) { return data != other; };
	config.dataGroup = [](cx::DataPtr data) { return data->getName().startsWith("segment") ? QString("Segments") : QString(); };
	cx::TreeRepositoryPtr repo = cx::TreeRepository::create(cx::XmlOptionFile(), fixture.mServices, config);
	repo->update();

	std::vector<cx::TreeNodePtr> top = repo->getTopNode()->getVisibleChildren();
	REQUIRE(top.size() == 1);
	CHECK(top.front()->getName() == "volume");
	QStringList children;
	for (const cx::TreeNodePtr& node : top.front()->getVisibleChildren())
	{
		children << node->getName();
	}
	children.sort();
	CHECK(children == QStringList() << "Segments" << "liver");
	cx::TreeNodePtr group = repo->getNode(cx::DataGroupTreeNode::createUid(volume->getUid(), "Segments"));
	REQUIRE(group);
	REQUIRE(group->getVisibleChildren().size() == 1);
	CHECK(group->getVisibleChildren().front()->getName() == "segment1");

	group->setViewGroupVisibility(1, true);
	CHECK_FALSE(fixture.mServices->view()->getGroup(1)->getProperties(segment->getUid()).empty());
	CHECK(group->getViewGroupVisibility(1).toInt() == Qt::Checked);
	group->setViewGroupVisibility(1, false);
	CHECK(fixture.mServices->view()->getGroup(1)->getProperties(segment->getUid()).empty());

	cx::MeshPtr segment2(new cx::Mesh("segment2", "segment2"));
	fixture.mServices->patient()->insertData(segment2);
	segment2->get_rMd_History()->setParentSpace(volume->getUid());
	repo->update();
	group = repo->getNode(cx::DataGroupTreeNode::createUid(volume->getUid(), "Segments"));
	REQUIRE(group);
	REQUIRE(group->getVisibleChildren().size() == 2);
	fixture.mServices->view()->getGroup(1)->setProperties(segment->getUid(), cx::DataViewProperties::createSlice2D());
	CHECK(group->getViewGroupVisibility(1).toInt() == Qt::PartiallyChecked);
	group->setViewGroupVisibility(1, true);
	CHECK(fixture.mServices->view()->getGroup(1)->getProperties(segment->getUid()).hasSlice2D());
	CHECK_FALSE(fixture.mServices->view()->getGroup(1)->getProperties(segment->getUid()).hasSlice3D());
	CHECK_FALSE(fixture.mServices->view()->getGroup(1)->getProperties(segment2->getUid()).empty());

	repo->getVisibilityProperty()->setValue(QStringList() << "image");
	repo->update();
	CHECK(repo->getTopNode()->getVisibleChildren().front()->getVisibleChildren().empty());
}

TEST_CASE("Browser: grouped data in a parent cycle is listed under the reference space", "[integration][gui]")
{
	cxtest::SessionStorageTestFixture fixture;
	fixture.createSessions();
	fixture.loadSession1();
	cx::MeshPtr first(new cx::Mesh("first", "first"));
	cx::MeshPtr second(new cx::Mesh("second", "second"));
	fixture.mServices->patient()->insertData(first);
	fixture.mServices->patient()->insertData(second);
	first->get_rMd_History()->setParentSpace(second->getUid());
	second->get_rMd_History()->setParentSpace(first->getUid());

	cx::BrowserConfig config;
	config.dataGroup = [](cx::DataPtr) { return QString("Group"); };
	cx::TreeRepositoryPtr repo = cx::TreeRepository::create(cx::XmlOptionFile(), fixture.mServices, config);
	repo->update();

	QStringList inReference;
	for (const cx::TreeNodePtr& node : repo->getNode(cx::CoordinateSystem(cx::csREF).toString())->getVisibleChildren())
	{
		inReference << node->getName();
	}
	CHECK(inReference.contains("first"));
	CHECK(inReference.contains("second"));
}

TEST_CASE("DataGroupTreeNode: a group is checked when all its data are, partly when some are", "[unit][gui]")
{
	QVariant checked = Qt::CheckState(Qt::Checked);
	QVariant partly = Qt::CheckState(Qt::PartiallyChecked);
	QVariant unchecked = Qt::CheckState(Qt::Unchecked);
	CHECK_FALSE(cx::DataGroupTreeNode::combineVisibility({}).isValid());
	CHECK(cx::DataGroupTreeNode::combineVisibility({checked, checked}).toInt() == Qt::Checked);
	CHECK(cx::DataGroupTreeNode::combineVisibility({checked, unchecked}).toInt() == Qt::PartiallyChecked);
	CHECK(cx::DataGroupTreeNode::combineVisibility({partly, checked}).toInt() == Qt::PartiallyChecked);
	CHECK(cx::DataGroupTreeNode::combineVisibility({unchecked, QVariant()}).toInt() == Qt::Unchecked);
}

TEST_CASE("BrowserShortcuts: nodes are expanded by default unless the user collapsed them", "[unit][gui]")
{
	CHECK(cx::BrowserShortcuts::shouldExpand(true, false, false));
	CHECK_FALSE(cx::BrowserShortcuts::shouldExpand(true, false, true));
	CHECK(cx::BrowserShortcuts::shouldExpand(false, true, false));
	CHECK_FALSE(cx::BrowserShortcuts::shouldExpand(false, false, false));
}

TEST_CASE("BrowserShortcuts: the views are centered on data shown in an empty view group only", "[unit][gui]")
{
	CHECK(cx::BrowserShortcuts::shouldFocusViewGroup(true, true));
	CHECK_FALSE(cx::BrowserShortcuts::shouldFocusViewGroup(true, false));
	CHECK_FALSE(cx::BrowserShortcuts::shouldFocusViewGroup(false, true));
}

namespace
{
cx::Vector3D getToolPosition(cx::VisServicesPtr services)
{
	cx::ToolPtr tool = services->tracking()->getActiveTool();
	return services->patient()->get_rMpr().coord(tool->get_prMt().coord(cx::Vector3D(0, 0, tool->getTooltipOffset())));
}
}

TEST_CASE("Navigation: data shown in a view group moves the tool only if the tool is outside the data", "[integration][gui]")
{
	cxtest::SessionStorageTestFixture fixture;
	fixture.createSessions();
	fixture.loadSession1();
	cx::ImagePtr image = cxtest::Utilities::create3DImage();
	fixture.mServices->patient()->insertData(image);
	cx::ViewGroupDataPtr group = fixture.mServices->view()->getGroup(2);
	REQUIRE(group);
	group->setProperties(image->getUid(), cx::DataViewProperties::createDefault());
	cx::Vector3D center_r = image->get_rMd().coord(image->boundingBox().center());
	cx::Navigation navigation(fixture.mServices);

	cx::Vector3D inside_r = center_r + cx::Vector3D(1, 1, 1);
	navigation.centerToPosition(inside_r);
	navigation.centerToDataInViewGroupIfToolOutside(group);
	CHECK((getToolPosition(fixture.mServices) - inside_r).norm() < 0.01);

	navigation.centerToPosition(center_r + cx::Vector3D(1000, 0, 0));
	navigation.centerToDataInViewGroupIfToolOutside(group);
	CHECK((getToolPosition(fixture.mServices) - center_r).norm() < 0.01);
}

TEST_CASE("BrowserShortcuts: light colors are darkened to be read on white, keeping their hue", "[unit][gui]")
{
	QColor yellow = cx::BrowserShortcuts::readableOnWhite(QColor("yellow"));
	CHECK(cx::BrowserShortcuts::getLuminance(yellow) <= 0.18);
	CHECK(std::abs(yellow.hsvHueF() - QColor("yellow").hsvHueF()) < 0.01);
	QColor pink = cx::BrowserShortcuts::readableOnWhite(QColor(250, 200, 200));
	CHECK(cx::BrowserShortcuts::getLuminance(pink) <= 0.18);
	CHECK(cx::BrowserShortcuts::readableOnWhite(QColor("darkblue")) == QColor("darkblue"));
}

TEST_CASE("Browser: data registered together are listed under a registration frame", "[integration][gui]")
{
	cxtest::SessionStorageTestFixture fixture;
	fixture.createSessions();
	fixture.loadSession1();
	cx::ImagePtr image = cxtest::Utilities::create3DImage();
	fixture.mServices->patient()->insertData(image);
	image->get_rMd_History()->setParentSpace("frame_3");
	cx::TreeRepositoryPtr repo = cx::TreeRepository::create(cx::XmlOptionFile(), fixture.mServices);
	repo->update();
	cx::TreeNodePtr frame = repo->getNode(cx::CoordinateSystem(cx::csDATA, "frame_3").toString());
	REQUIRE(frame);
	CHECK(frame->getName() == "Registered together (frame_3)");
}
