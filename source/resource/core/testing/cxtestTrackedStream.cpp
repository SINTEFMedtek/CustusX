/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "catch.hpp"
#include <QMetaObject>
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

/** Runs the timeout check of the source now, instead of waiting a second for its timer. */
void checkTimeout(cx::BasicVideoSourcePtr source)
{
	REQUIRE(QMetaObject::invokeMethod(source.get(), "timeout"));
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

	checkTimeout(source);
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

TEST_CASE("BasicVideoSource: a frame arriving after stop doesn't make the stopped stream valid", "[unit][resource][core]")
{
	cx::BasicVideoSourcePtr source(new cx::BasicVideoSource());
	source->start();
	source->setInput(createFrame());
	REQUIRE(source->validData());

	source->stop();
	source->setInput(createFrame());
	CHECK_FALSE(source->validData());

	source->start();
	CHECK_FALSE(source->validData());
	source->setInput(createFrame());
	CHECK(source->validData());
}

TEST_CASE("BasicVideoSource: a source without timeout checks, like a playback, is invalid while stopped", "[unit][resource][core]")
{
	cx::BasicVideoSourcePtr source(new cx::BasicVideoSource());
	source->overrideTimeout(false);
	source->setInput(createFrame());
	source->start();
	REQUIRE(source->validData());

	source->stop();
	CHECK_FALSE(source->validData());
	source->start();
	CHECK(source->validData());
}
