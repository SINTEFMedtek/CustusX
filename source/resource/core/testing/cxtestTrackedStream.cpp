/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "catch.hpp"
#include <QApplication>
#include <QEventLoop>
#include <QTimer>
#include "cxTrackedStream.h"
#include "cxBasicVideoSource.h"
#include "cxImage.h"
#include "cxVolumeHelpers.h"

namespace
{
cx::ImagePtr createFrame()
{
	return cx::ImagePtr(new cx::Image("us", cx::generateVtkImageData(Eigen::Array3i(10, 10, 1), cx::Vector3D(1, 1, 1), 50)));
}

bool waitForLiveChange(cx::TrackedStreamPtr stream)
{
	QEventLoop loop;
	QTimer timer;
	timer.setSingleShot(true);
	bool changed = false;
	QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
	QObject::connect(stream.get(), &cx::TrackedStream::liveChanged, &loop, [&changed, &loop]() { changed = true; loop.quit(); });
	timer.start(5000);
	loop.exec();
	return changed;
}
} // namespace

TEST_CASE("TrackedStream: is live only while frames arrive, and tells when that changes", "[unit][resource][core]")
{
	cx::BasicVideoSourcePtr source(new cx::BasicVideoSource());
	cx::TrackedStreamPtr stream = cx::TrackedStream::create("stream");
	stream->setVideoSource(source);
	std::vector<bool> changes;
	QObject::connect(stream.get(), &cx::TrackedStream::liveChanged, [&changes](bool live) { changes.push_back(live); });

	source->start();
	CHECK_FALSE(stream->isLive());

	source->setInput(createFrame());
	CHECK(stream->isStreaming());
	CHECK(stream->isLive());
	source->setInput(createFrame());

	CHECK(waitForLiveChange(stream));
	CHECK(stream->isStreaming());
	CHECK_FALSE(stream->isLive());

	source->setInput(createFrame());
	CHECK(stream->isLive());
	source->stop();
	CHECK_FALSE(source->validData());
	CHECK_FALSE(stream->isLive());
	source->start();
	CHECK(stream->isStreaming());
	CHECK_FALSE(stream->isLive());

	std::vector<bool> expected = {true, false, true, false};
	CHECK(changes == expected);
}
