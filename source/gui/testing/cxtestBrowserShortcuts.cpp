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
#include "cxBrowserShortcuts.h"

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

} // namespace cxtest
