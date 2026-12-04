/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#ifndef CXBROWSERCONFIG_H
#define CXBROWSERCONFIG_H

#include <functional>
#include <QString>
#include <QStringList>
#include "cxForwardDeclarations.h"

namespace cx
{

/**
 * How a Browser is set up: the full Browser, or a simpler list of some of the data,
 * like the volumes and segmentations of a workflow.
 *
 * \ingroup cx_gui
 */
struct BrowserConfig
{
	QString name = "BrowserWidget"; ///< Object name, also the settings element
	QString title = "Browser";
	bool dataOnly = false; ///< Only data: no spaces, tools, view groups or other widgets
	bool showProperties = true; ///< The properties of the current item next to the list
	bool showSettings = true; ///< The settings button above the list
	bool focusShortcut = true; ///< Ctrl+B moves the focus to the list
	QStringList columns; ///< Default columns, like color and vg0, empty for the color and view groups 0-3
	std::function<bool(DataPtr)> dataFilter; ///< The data to list, all if empty
	std::function<QString(DataPtr)> dataGroup; ///< The name of a group under the parent of the data to list it in, none if empty
};

} // namespace cx

#endif // CXBROWSERCONFIG_H
