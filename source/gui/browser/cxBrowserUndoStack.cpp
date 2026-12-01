/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "cxBrowserUndoStack.h"
#include <algorithm>

namespace cx
{

BrowserUndoStack::BrowserUndoStack(unsigned maxSize) :
	mMaxSize(maxSize)
{
}

void BrowserUndoStack::push(QString description, std::function<void()> undoFunction)
{
	Entry entry;
	entry.description = description;
	entry.undoFunction = undoFunction;
	mEntries.push_back(entry);
	if (mEntries.size() > mMaxSize)
	{
		mEntries.erase(mEntries.begin());
	}
}

bool BrowserUndoStack::canUndo() const
{
	return !mEntries.empty();
}

QString BrowserUndoStack::getUndoDescription() const
{
	QString retval;
	if (this->canUndo())
	{
		retval = mEntries.back().description;
	}
	return retval;
}

void BrowserUndoStack::undo()
{
	if (this->canUndo())
	{
		Entry entry = mEntries.back();
		mEntries.pop_back();
		entry.undoFunction();
	}
}

void BrowserUndoStack::clear()
{
	mEntries.clear();
}

void BrowserUndoStack::remove(QString description)
{
	mEntries.erase(std::remove_if(mEntries.begin(), mEntries.end(), [=](const Entry& entry)
	{
		return entry.description == description;
	}), mEntries.end());
}

} // namespace cx
