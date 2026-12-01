/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#ifndef CXBROWSERUNDOSTACK_H
#define CXBROWSERUNDOSTACK_H

#include "cxGuiExport.h"
#include <functional>
#include <vector>
#include <QString>

namespace cx
{

/**
 * Session-only undo of the Browser's own changes, like show/hide and set parent.
 *
 * \ingroup cxGUI
 */
class cxGui_EXPORT BrowserUndoStack
{
public:
	explicit BrowserUndoStack(unsigned maxSize = 20);
	void push(QString description, std::function<void()> undoFunction);
	bool canUndo() const;
	QString getUndoDescription() const;
	void undo();
	void clear();
	void remove(QString description); ///< Remove all changes with this description

private:
	struct Entry
	{
		QString description;
		std::function<void()> undoFunction;
	};
	std::vector<Entry> mEntries;
	unsigned mMaxSize;
};

} // namespace cx

#endif // CXBROWSERUNDOSTACK_H
