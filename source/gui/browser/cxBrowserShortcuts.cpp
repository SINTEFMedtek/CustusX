/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "cxBrowserShortcuts.h"
#include <QVariant>
#include <QSize>

namespace cx
{

int BrowserShortcuts::viewGroupFromKey(int key)
{
	int retval = -1;
	if ((key >= Qt::Key_0) && (key <= Qt::Key_9))
	{
		retval = key - Qt::Key_0;
	}
	return retval;
}

bool BrowserShortcuts::visibilityAfterToggle(const std::vector<QVariant>& checkStates)
{
	bool anyHidden = false;
	for (const QVariant& state : checkStates)
	{
		if (state.isValid() && (state.toInt() == Qt::Unchecked))
		{
			anyHidden = true;
		}
	}
	return anyHidden;
}

bool BrowserShortcuts::hasVisibility(const std::vector<QVariant>& checkStates)
{
	bool retval = false;
	for (const QVariant& state : checkStates)
	{
		if (state.isValid())
		{
			retval = true;
		}
	}
	return retval;
}

Qt::Orientation BrowserShortcuts::splitterOrientationForSize(QSize size)
{
	Qt::Orientation retval = Qt::Horizontal;
	if (size.height() > size.width())
	{
		retval = Qt::Vertical;
	}
	return retval;
}

} // namespace cx
