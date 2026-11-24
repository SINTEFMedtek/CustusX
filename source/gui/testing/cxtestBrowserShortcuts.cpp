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
#include "cxDynamicMainWindowWidgets.h"
#include <QMainWindow>
#include <QMenu>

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
