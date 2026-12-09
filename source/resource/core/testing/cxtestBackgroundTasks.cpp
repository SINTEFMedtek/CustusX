/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "catch.hpp"
#include <memory>
#include <QtConcurrent/QtConcurrentRun>
#include "cxBackgroundTasks.h"
#include "cxTimedAlgorithm.h"

namespace
{
class TestAlgorithm : public cx::TimedBaseAlgorithm
{
public:
	TestAlgorithm() : cx::TimedBaseAlgorithm("Test algorithm", 1) {}
	virtual void execute() { emit started(0); }
	virtual bool isFinished() const { return false; }
	virtual bool isRunning() const { return true; }
	void finish() { emit finished(); }
};
}

TEST_CASE("BackgroundTasks: tasks are listed while they run, also from other threads", "[unit][resource][core]")
{
	cx::BackgroundTasks* tasks = cx::BackgroundTasks::getInstance();
	int before = tasks->getNames().size();
	{
		cx::BackgroundTask segmentation("Segmentation");
		std::unique_ptr<cx::BackgroundTask> saving(new cx::BackgroundTask("Saving"));
		CHECK(tasks->getNames().size() == before + 2);
		CHECK(tasks->getNames().contains("Saving"));
		saving.reset();
		CHECK_FALSE(tasks->getNames().contains("Saving"));
		CHECK(tasks->getNames().contains("Segmentation"));
	}
	CHECK(tasks->getNames().size() == before);

	int inThread = QtConcurrent::run([tasks]()
	{
		cx::BackgroundTask task("Thread");
		return tasks->getNames().count("Thread");
	}).result();
	CHECK(inThread == 1);
	CHECK(tasks->getNames().size() == before);
}

TEST_CASE("BackgroundTasks: the status bar text is short", "[unit][resource][core]")
{
	CHECK(cx::BackgroundTasks::summarize(QStringList()).isEmpty());
	CHECK(cx::BackgroundTasks::summarize(QStringList() << "Elastix") == "Processing: Elastix");
	CHECK(cx::BackgroundTasks::summarize(QStringList() << "Elastix" << "Elastix") == "Processing: Elastix");
	CHECK(cx::BackgroundTasks::summarize(QStringList() << "A" << "B") == "Processing: A, B");
	CHECK(cx::BackgroundTasks::summarize(QStringList() << "A" << "B" << "C") == "Processing 3 tasks");
}

TEST_CASE("BackgroundTasks: a timed algorithm is listed from started until finished", "[unit][resource][core]")
{
	cx::BackgroundTasks* tasks = cx::BackgroundTasks::getInstance();
	{
		TestAlgorithm algorithm;
		CHECK_FALSE(tasks->getNames().contains("Test algorithm"));
		algorithm.execute();
		CHECK(tasks->getNames().count("Test algorithm") == 1);
		algorithm.execute();
		CHECK(tasks->getNames().count("Test algorithm") == 1);
		algorithm.finish();
		CHECK_FALSE(tasks->getNames().contains("Test algorithm"));
		algorithm.execute();
	}
	CHECK_FALSE(tasks->getNames().contains("Test algorithm"));
}
