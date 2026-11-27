/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxBackgroundTasks.h"

#include <QCoreApplication>
#include <QMutexLocker>

namespace cx
{

BackgroundTasks* BackgroundTasks::getInstance()
{
	static BackgroundTasks* instance = new BackgroundTasks();
	return instance;
}

BackgroundTasks::BackgroundTasks() :
	QObject()
{
	if (QCoreApplication::instance())
	{
		this->moveToThread(QCoreApplication::instance()->thread());
	}
}

int BackgroundTasks::begin(QString name)
{
	int retval = 0;
	{
		QMutexLocker lock(&mMutex);
		retval = mNextId++;
		mTasks[retval] = name;
	}
	this->emitChanged();
	return retval;
}

void BackgroundTasks::end(int id)
{
	{
		QMutexLocker lock(&mMutex);
		mTasks.erase(id);
	}
	this->emitChanged();
}

QStringList BackgroundTasks::getNames() const
{
	QMutexLocker lock(&mMutex);
	QStringList retval;
	for (std::map<int, QString>::const_iterator iter = mTasks.begin(); iter != mTasks.end(); ++iter)
	{
		retval << iter->second;
	}
	return retval;
}

QString BackgroundTasks::summarize(QStringList names)
{
	names.removeDuplicates();
	QString retval;
	if (names.size() > 2)
	{
		retval = QString("Processing %1 tasks").arg(names.size());
	}
	else if (!names.isEmpty())
	{
		retval = "Processing: " + names.join(", ");
	}
	return retval;
}

void BackgroundTasks::emitChanged()
{
	QMetaObject::invokeMethod(this, "changed", Qt::QueuedConnection);
}

BackgroundTask::BackgroundTask(QString name) :
	mId(BackgroundTasks::getInstance()->begin(name))
{
}

BackgroundTask::~BackgroundTask()
{
	BackgroundTasks::getInstance()->end(mId);
}

} // namespace cx
