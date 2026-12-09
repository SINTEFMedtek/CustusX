/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#ifndef CXBACKGROUNDTASKS_H_
#define CXBACKGROUNDTASKS_H_

#include "cxResourceExport.h"
#include <map>
#include <QMutex>
#include <QObject>
#include <QStringList>

namespace cx
{

/**
 * The tasks processing data in the background, like filters, registrations,
 * reconstructions and saving, so the user can see that something is running
 * also when its own widget is hidden.
 *
 * begin() and end() can be called from any thread.
 *
 * \ingroup cx_resource_core_algorithms
 */
class cxResource_EXPORT BackgroundTasks : public QObject
{
	Q_OBJECT
public:
	static BackgroundTasks* getInstance();
	int begin(QString name); ///< Returns an id for end()
	void end(int id);
	QStringList getNames() const; ///< The running tasks, in start order
	static QString summarize(QStringList names); ///< A short text for the status bar, empty when nothing runs

signals:
	void changed(); ///< Emitted in the main thread

private:
	BackgroundTasks();
	void emitChanged();

	mutable QMutex mMutex;
	std::map<int, QString> mTasks;
	int mNextId = 1;
};

/**
 * Registers a task in BackgroundTasks for as long as it exists.
 */
class cxResource_EXPORT BackgroundTask
{
public:
	explicit BackgroundTask(QString name);
	~BackgroundTask();

private:
	BackgroundTask(const BackgroundTask&);
	BackgroundTask& operator=(const BackgroundTask&);
	int mId;
};

} // namespace cx

#endif // CXBACKGROUNDTASKS_H_
