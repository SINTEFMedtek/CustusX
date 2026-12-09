/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#ifndef CXBROWSERSHORTCUTS_H
#define CXBROWSERSHORTCUTS_H

#include "cxGuiExport.h"
#include <vector>
#include <map>
#include <QString>
#include <qnamespace.h>
class QVariant;
class QSize;
class QColor;

namespace cx
{

/**
 * Pure logic behind the Browser widget's shortcuts and layout.
 *
 * \ingroup cxGUI
 */
class cxGui_EXPORT BrowserShortcuts
{
public:
	static int viewGroupFromKey(int key); ///< Qt::Key_0..Key_9 -> view group 0..9, otherwise -1
	static bool visibilityAfterToggle(const std::vector<QVariant>& checkStates); ///< Show all if any item is hidden, else hide all
	static bool hasVisibility(const std::vector<QVariant>& checkStates); ///< True if any item can be shown in a view group
	static Qt::Orientation splitterOrientationForSize(QSize size); ///< Properties below the tree when taller than wide
	static bool shouldFocusViewGroup(bool shown, bool groupWasEmpty); ///< Fit the 3D view when data is shown in an empty view group, else keep the user's zoom
	static bool shouldExpand(bool defaultExpanded, bool userExpanded, bool userCollapsed); ///< The user's choice wins over the default
	static int typeOrder(QString dataType); ///< Images first, then streams, meshes, metrics and the rest
	static bool isSortedBefore(QString typeA, QString nameA, QString typeB, QString nameB);
	static bool isSortedBefore(bool hasChildrenA, QString typeA, QString nameA, bool hasChildrenB, QString typeB, QString nameB); ///< Data without children first, then by type and name
	static QColor readableOnWhite(QColor color); ///< The color darkened, keeping its hue, until it has a contrast of 4.5:1 to white
	static double getLuminance(QColor color); ///< Relative luminance [0-1], as defined for contrast in WCAG
	static QColor toolStatusColor(bool initialized, bool visible, QString positionWarning); ///< Gray, red, orange or green
	static QString toolStatusText(bool initialized, bool visible, QString positionWarning); ///< Explains the color
	static bool isInSubtree(QString uid, QString root, const std::map<QString, QString>& parentOf); ///< True if uid is root or has root as an ancestor
};

} // namespace cx

#endif // CXBROWSERSHORTCUTS_H
