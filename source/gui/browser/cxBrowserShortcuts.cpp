/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "cxBrowserShortcuts.h"
#include <cmath>
#include <algorithm>
#include <QVariant>
#include <QSize>
#include <QColor>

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

int BrowserShortcuts::typeOrder(QString dataType)
{
	int retval = 4;
	if (dataType == "image")
	{
		retval = 0;
	}
	else if (dataType == "trackedStream")
	{
		retval = 1;
	}
	else if (dataType == "mesh")
	{
		retval = 2;
	}
	else if (dataType.contains("Metric", Qt::CaseInsensitive))
	{
		retval = 3;
	}
	return retval;
}

bool BrowserShortcuts::isSortedBefore(QString typeA, QString nameA, QString typeB, QString nameB)
{
	bool retval = false;
	if (typeOrder(typeA) != typeOrder(typeB))
	{
		retval = typeOrder(typeA) < typeOrder(typeB);
	}
	else
	{
		retval = QString::localeAwareCompare(nameA, nameB) < 0;
	}
	return retval;
}

bool BrowserShortcuts::isSortedBefore(bool hasChildrenA, QString typeA, QString nameA, bool hasChildrenB, QString typeB, QString nameB)
{
	bool retval = false;
	if (hasChildrenA != hasChildrenB)
	{
		retval = !hasChildrenA;
	}
	else
	{
		retval = isSortedBefore(typeA, nameA, typeB, nameB);
	}
	return retval;
}

bool BrowserShortcuts::isInSubtree(QString uid, QString root, const std::map<QString, QString>& parentOf)
{
	bool retval = false;
	QString current = uid;
	for (unsigned steps = 0; !retval && !current.isEmpty() && (steps <= parentOf.size()); ++steps)
	{
		retval = (current == root);
		std::map<QString, QString>::const_iterator iter = parentOf.find(current);
		current = (iter != parentOf.end()) ? iter->second : QString();
	}
	return retval;
}

double BrowserShortcuts::getLuminance(QColor color)
{
	double channels[3] = {color.redF(), color.greenF(), color.blueF()};
	for (double& channel : channels)
	{
		channel = (channel <= 0.03928) ? channel / 12.92 : std::pow((channel + 0.055) / 1.055, 2.4);
	}
	return 0.2126 * channels[0] + 0.7152 * channels[1] + 0.0722 * channels[2];
}

QColor BrowserShortcuts::readableOnWhite(QColor color)
{
	double maxLuminance = 0.18;
	double h = color.hsvHueF();
	double s = color.hsvSaturationF();
	double v = color.valueF();
	QColor retval = color;
	for (int step = 0; (step < 20) && (getLuminance(retval) > maxLuminance); ++step)
	{
		v *= 0.9;
		retval = QColor::fromHsvF(std::max(h, 0.0), s, v);
	}
	return retval;
}

QColor BrowserShortcuts::toolStatusColor(bool initialized, bool visible, QString positionWarning)
{
	QColor retval("green");
	if (!initialized)
	{
		retval = QColor("darkgray");
	}
	else if (!visible)
	{
		retval = QColor("red");
	}
	else if (!positionWarning.isEmpty())
	{
		retval = QColor("orange");
	}
	return retval;
}

QString BrowserShortcuts::toolStatusText(bool initialized, bool visible, QString positionWarning)
{
	QString retval = "Visible and tracked.";
	if (!initialized)
	{
		retval = "Not initialized: tracking has not been started for this tool.";
	}
	else if (!visible)
	{
		retval = "Not visible: the tracking system does not see the tool.";
	}
	else if (!positionWarning.isEmpty())
	{
		retval = QString("Visible, but the position may be inaccurate: %1.").arg(positionWarning);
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

bool BrowserShortcuts::shouldFocusViewGroup(bool shown, bool groupWasEmpty)
{
	return shown && groupWasEmpty;
}

bool BrowserShortcuts::shouldExpand(bool defaultExpanded, bool userExpanded, bool userCollapsed)
{
	return userExpanded || (defaultExpanded && !userCollapsed);
}

} // namespace cx
