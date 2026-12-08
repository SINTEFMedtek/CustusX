/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "catch.hpp"

#include <chrono>
#include <thread>
#include <iostream>
#include <QEventLoop>
#include <QElapsedTimer>
#include <QTimer>

#include "igtlioLogic.h"
#include "cxNetworkHandler.h"

namespace
{

int environmentValue(const char* name, int defaultValue)
{
	bool ok = false;
	int retval = qEnvironmentVariableIntValue(name, &ok);
	if (!ok)
	{
		retval = defaultValue;
	}
	return retval;
}

/** Images per second out of the NetworkHandler, while the main thread is blocked busy_ms of every interval_ms. */
double measureReceivedImagesPerSecond(cx::NetworkHandler& network, int busy_ms, int interval_ms, int duration_ms)
{
	int images = 0;
	QMetaObject::Connection counter = QObject::connect(&network, &cx::NetworkHandler::image, [&images](cx::ImagePtr) { ++images; });

	QTimer renderSimulation;
	renderSimulation.setInterval(interval_ms);
	QObject::connect(&renderSimulation, &QTimer::timeout, [busy_ms]() { std::this_thread::sleep_for(std::chrono::milliseconds(busy_ms)); });
	if (busy_ms > 0)
	{
		renderSimulation.start();
	}

	QElapsedTimer timer;
	timer.start();
	QEventLoop loop;
	QTimer::singleShot(duration_ms, &loop, &QEventLoop::quit);
	loop.exec();
	renderSimulation.stop();
	QObject::disconnect(counter);
	return images * 1000.0 / timer.elapsed();
}

}

/** Start the sender first, e.g.
 *  python3 testing/tools/cxOpenIGTLinkUsReplay.py <US_Acq folder> --fps 45 --rgb
 *  Optional environment: CX_IGTL_TEST_HOST, CX_IGTL_TEST_PORT, CX_IGTL_TEST_DURATION_MS
 */
TEST_CASE("NetworkHandler: received images per second while the main thread is busy",
		  "[plugins][org.custusx.core.openigtlink3][manual][hide]")
{
	QString host = qEnvironmentVariable("CX_IGTL_TEST_HOST", "localhost");
	int port = environmentValue("CX_IGTL_TEST_PORT", 18944);
	int duration_ms = environmentValue("CX_IGTL_TEST_DURATION_MS", 5000);
	int renderInterval_ms = 33;

	cx::NetworkHandler network(igtlioLogicPointer::New());
	network.requestConnectToServer(host.toStdString(), port);
	REQUIRE(network.isConnected());
	measureReceivedImagesPerSecond(network, 0, renderInterval_ms, 1000);

	std::vector<int> busyTimes = {0, 10, 20, 25, 30};
	for (unsigned i = 0; i < busyTimes.size(); ++i)
	{
		double rate = measureReceivedImagesPerSecond(network, busyTimes[i], renderInterval_ms, duration_ms);
		std::cout << "Main thread busy " << busyTimes[i] << " of " << renderInterval_ms << " ms: "
				  << rate << " images/s received" << std::endl;
	}
	network.disconnectFromServer();
}
