/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "catch.hpp"

#include <QCoreApplication>
#include <QEventLoop>
#include <QElapsedTimer>
#include <qtconcurrentrun.h>
#include <atomic>
#include "vtkTimerLog.h"
#include "igtlioConnector.h"
#include "igtlioDevice.h"
#include "igtlioSession.h"

#include "cxNetworkHandler.h"
#include <QElapsedTimer>
#include <QThread>
#include <QTcpServer>
#include <QTcpSocket>
#include "cxtestReceiver.h"

#include "cxLogger.h"
#include "cxReporter.h"
#include "cxMessageListener.h"
#include "cxImage.h"
#include "cxTransform3D.h"
#include "cxtestQueuedSignalListener.h"
#include "cxNetworkHandler.h"
#include "cxProbeSector.h"
#include "cxtestUtilities.h"
#include <igtlioUsSectorDefinitions.h>
#include "cxUtilHelpers.h"

#include "cxtestPlusReceiver.h"
#include "cxtestIOReceiver.h"
#include "cxtestVideoGraphicsFixture.h"
#include <algorithm>
#include <chrono>
#include <functional>
#include <future>
#include <memory>
#include <thread>
#include <vector>

namespace
{
class igtlioServerClientFixture
{
public:
	igtlioLogicPointer logic;
	igtlioSessionPointer server;
	igtlioSessionPointer client;

	void startServerAndClientAndConnect()
	{
		std::string ip = "localhost";
		int port = 18944;

		logic = igtlioLogicPointer::New();

		// Server default port should be 18944
		// Verify this by not setting port on explicitly on server
		server = logic->StartServer();
		client = logic->ConnectToServer(ip, port);
		REQUIRE(server);
		REQUIRE(client);
	}

	void startServerAndClientAndConnect(int port)
	{
		logic = igtlioLogicPointer::New();
		server = logic->StartServer(port);
		client = logic->ConnectToServer("localhost", port);
		REQUIRE(server);
		REQUIRE(client);
	}
};

namespace
{
bool waitFor(std::function<bool()> condition, int timeout_ms)
{
	bool done = condition();
	for (int elapsed_ms = 0; !done && elapsed_ms < timeout_ms; elapsed_ms += 10)
	{
		cx::sleep_ms(10);
		done = condition();
	}
	return done;
}

// Tests that stop a server with a connected client can't reuse its port for up to a minute
// (TIME_WAIT, OpenIGTLink only sets SO_REUSEADDR on Windows), so give each test and process its own port.
int getUniqueTestPort(int testIndex)
{
	return 19000 + 10 * (QCoreApplication::applicationPid() % 100) + testIndex;
}

// Run Stop() on its own thread, so that a hang fails the test instead of blocking it forever.
bool stopsWithin(igtlioConnectorPointer connector, int timeout_ms)
{
	std::shared_ptr<std::promise<void>> stopped = std::make_shared<std::promise<void>>();
	std::future<void> future = stopped->get_future();
	std::thread([connector, stopped]() { connector->Stop(); stopped->set_value(); }).detach();
	return future.wait_for(std::chrono::milliseconds(timeout_ms)) == std::future_status::ready;
}
}

class NetworkHandlerTester : public cx::NetworkHandler
{
public:
	NetworkHandlerTester(igtlioLogicPointer logic) :
		NetworkHandler(logic)
	{}
	bool testConvertZeroesInsideSectorToOnes(cx::ThreadResult result, int threashold, int newValue)
	{
		return this->convertZeroesInsideSectorToOnes(result, threashold, newValue);
	}
	bool testCreateMask(cx::ThreadResult &result)
	{
		return this->createMask(result);
	}
	cx::ThreadResult testCreateThreadResultObject(QString deviceName, cx::ImagePtr image = cx::ImagePtr())
	{
		return this->createThreadResultObject(deviceName, image);
	}
	void testSaveThreadResult(cx::ThreadResult &threadResult)
	{
		return this->saveThreadResult(threadResult);
	}
	std::map<QString, cx::ThreadResult> getDevices()
	{
		return mDevices;
	}
	void testFutureImageFinished()
	{
		return this->futureImageFinished();
	}
	cx::ThreadResult testProcessImage(cx::ThreadResult result)
	{
		return this->processImage(result);
	}
	void testUpdateProbeSector(cx::ThreadResult& result)
	{
		this->updateProbeSector(result);
	}
	void addImageThread(std::function<cx::ThreadResult()> work)
	{
		QFutureWatcher<cx::ThreadResult>* watcher = new QFutureWatcher<cx::ThreadResult>(this);
		watcher->setFuture(QtConcurrent::run(work));
		mSaveImageThreads.push_back(watcher);
	}
};

} //namespace

namespace cxtest
{

void tryToReceiveEvents(igtlioLogicPointer logic, Receiver &receiver)
{
	Q_UNUSED(receiver);
	igtlioConnectorPointer connector = logic->GetConnector(0);

	double timeout = 1;
	double starttime = vtkTimerLog::GetUniversalTime();
	while (vtkTimerLog::GetUniversalTime() - starttime < timeout)
	{
		logic->PeriodicProcess();
	}
}

void listenToAllDevicesToCountMessages(igtlioLogicPointer logic, Receiver &receiver)
{
	unsigned index = logic->GetNumberOfDevices();
	for(unsigned i=0; i<index; ++i)
	{
		receiver.listen(logic->GetDevice(i), true);
	}
}

bool isConnected(igtlioLogicPointer logic)
{
	return logic->GetConnector(0)->GetState() == igtlioConnector::STATE_CONNECTED;
}

//----------------------------------------------------------------------------------------------------------------------------------

TEST_CASE("Can connect to a plus server and receive messages", "[plugins][org.custusx.core.openigtlink3][manual]")
{
	//expecting server to be run with:
	// PlusServer.exe --config-file="C:\d\PlusB-bin\PlusLibData\ConfigFiles\PlusDeviceSet_Server_BkProFocusOem.xml"

	std::string ip = "10.218.140.107"; //ovs
	//std::string ip = "10.218.140.127"; //jbake
	int port = 18944; //-1

	igtlioLogicPointer logic = igtlioLogicPointer::New();

	PlusReceiver receiver(logic);
	receiver.connect(ip, port);

	tryToReceiveEvents(logic, receiver);

	REQUIRE(isConnected(logic));
	tryToReceiveEvents(logic, receiver);
	listenToAllDevicesToCountMessages(logic, receiver);
	tryToReceiveEvents(logic, receiver);

//	REQUIRE(receiver.number_of_events_received > 0);
//	REQUIRE(receiver.image_received);
	//REQUIRE(receiver.transform_received);

	//receiver.sendString();

	//receiver.send_RequestDepthAndGain();

	receiver.send_RequestDepth();
	receiver.send_RequestGain();
	receiver.send_RequestUsSectorParameters();
//	receiver.send_RequestDeviceIds();
//	receiver.send_RequestChannelIds();
//	receiver.send_RequestDeviceChannelIds();
//	receiver.send_RequestInputDeviceIds();
	tryToReceiveEvents(logic, receiver);
	//REQUIRE(receiver.string_received);
	REQUIRE(receiver.command_respons_received);

}

TEST_CASE("Can connect to a igtlioQtClient server", "[plugins][org.custusx.core.openigtlink3][manual]")
{
	//expecting a igtlioQtClient to run

	std::string ip = "localhost";
	int port = 18944;

	igtlioLogicPointer logic = igtlioLogicPointer::New();

	IOReceiver receiver(logic);
	receiver.connect(ip, port);

	tryToReceiveEvents(logic, receiver);
	REQUIRE(isConnected(logic));

	tryToReceiveEvents(logic, receiver);
	listenToAllDevicesToCountMessages(logic, receiver);
	tryToReceiveEvents(logic, receiver);

	receiver.sendCommand_Get_Parameter_Depth();

	tryToReceiveEvents(logic, receiver);
	REQUIRE(receiver.command_respons_received);

}

//Hangs occasionally on Windows
TEST_CASE("Connect client to server", "[plugins][org.custusx.core.openigtlink3][integration][not_win64]")
{
	igtlioServerClientFixture fixture;
	fixture.startServerAndClientAndConnect();

	REQUIRE(fixture.client->GetConnector()->IsConnected());
	REQUIRE(fixture.client->GetConnector()->Stop());
	REQUIRE_FALSE(fixture.client->GetConnector()->IsConnected());
}

//Hangs occasionally on Windows
TEST_CASE("Stop and remove client and server connectors works", "[plugins][org.custusx.core.openigtlink3][integration][not_win64]")
{
	igtlioServerClientFixture fixture;
	fixture.startServerAndClientAndConnect();

	igtlioConnectorPointer connector = fixture.client->GetConnector();
	REQUIRE(connector);

	REQUIRE(connector->GetState() == igtlioConnector::STATE_CONNECTED);

	REQUIRE(connector->IsConnected());
	REQUIRE(connector->Stop());
	REQUIRE_FALSE(connector->IsConnected());
	REQUIRE_FALSE(connector->Stop());

	REQUIRE(connector->GetState() == igtlioConnector::STATE_OFF);

	connector = fixture.server->GetConnector();
	REQUIRE(connector);
	//Server connector is not connected?

	REQUIRE(fixture.logic->RemoveConnector(fixture.client->GetConnector()));
	REQUIRE_FALSE(fixture.logic->RemoveConnector(fixture.client->GetConnector()));

	REQUIRE(fixture.logic->RemoveConnector(fixture.server->GetConnector()));
	REQUIRE_FALSE(fixture.logic->RemoveConnector(fixture.server->GetConnector()));
}

TEST_CASE("Stop server connector while a client is connected", "[plugins][org.custusx.core.openigtlink3][integration][not_win64]")
{
	igtlioServerClientFixture fixture;
	fixture.startServerAndClientAndConnect(getUniqueTestPort(0));
	igtlioConnectorPointer server = fixture.server->GetConnector();
	REQUIRE(waitFor([server]() { return !server->GetClientIds().empty(); }, 5000));

	REQUIRE(stopsWithin(server, 10000));
	CHECK(server->GetState() == igtlioConnector::STATE_OFF);
	REQUIRE(stopsWithin(fixture.client->GetConnector(), 10000));
}

TEST_CASE("Stop and restart client connector repeatedly", "[plugins][org.custusx.core.openigtlink3][integration][not_win64]")
{
	igtlioServerClientFixture fixture;
	fixture.startServerAndClientAndConnect(getUniqueTestPort(1));
	igtlioConnectorPointer client = fixture.client->GetConnector();

	for (int i = 0; i < 10; ++i)
	{
		INFO("Iteration " << i);
		REQUIRE(waitFor([client]() { return client->IsConnected(); }, 5000));
		REQUIRE(stopsWithin(client, 10000));
		REQUIRE_FALSE(client->IsConnected());
		REQUIRE(client->Start());
	}
	REQUIRE(stopsWithin(client, 10000));
	REQUIRE(stopsWithin(fixture.server->GetConnector(), 10000));
}

TEST_CASE("Connect/disconnect using NetworkHandler, use default network port", "[plugins][org.custusx.core.openigtlink3][integration]")
{
	igtlioLogicPointer logic = igtlioLogicPointer::New();
	cx::NetworkHandlerPtr networkHandler= cx::NetworkHandlerPtr(new cx::NetworkHandler(logic));

	std::string ip = "localhost";

	igtlioSessionPointer server = logic->StartServer();

	igtlioSessionPointer client = networkHandler->requestConnectToServer(ip);
	REQUIRE(client);
	REQUIRE(client->GetConnector());
	REQUIRE(client->GetConnector()->IsConnected());

	networkHandler->disconnectFromServer();
	REQUIRE(client->GetConnector());
	REQUIRE_FALSE(client->GetConnector()->IsConnected());
}

namespace
{
/** A bound socket that doesn't listen: the port stays reserved, and connections to it are refused. */
class ClosedPort
{
public:
	ClosedPort() { mSocket.bind(QHostAddress(QHostAddress::LocalHost), 0); }
	int port() const { return mSocket.localPort(); }
private:
	QTcpSocket mSocket;
};

/** A plain TCP server that accepts OpenIGTLink clients, and can be stopped and started again on the same port. */
class TcpServer
{
public:
	TcpServer()
	{
		mServer.listen(QHostAddress::LocalHost, 0);
		mPort = mServer.serverPort();
	}
	int port() const { return mPort; }
	void stop()
	{
		this->acceptClients();
		for (QTcpSocket* client : mClients)
		{
			client->abort();
		}
		mClients.clear();
		mServer.close();
	}
	bool start() { return mServer.listen(QHostAddress::LocalHost, mPort); }
	void acceptClients()
	{
		while (mServer.hasPendingConnections())
		{
			mClients.push_back(mServer.nextPendingConnection());
		}
	}
	bool hasClients()
	{
		this->acceptClients();
		return !mClients.empty();
	}
private:
	QTcpServer mServer;
	int mPort = 0;
	std::vector<QTcpSocket*> mClients;
};

bool processEventsUntil(std::function<bool()> condition, int timeout_ms)
{
	QElapsedTimer timer;
	timer.start();
	while (!condition() && (timer.elapsed() < timeout_ms))
	{
		qApp->processEvents();
		QThread::msleep(10);
	}
	return condition();
}

/** Imports the connector's events, including ConnectedEvent, without processing Qt events. */
void handleConnectorEventsUntilConnected(igtlioLogicPointer logic, cx::NetworkHandlerPtr networkHandler)
{
	QElapsedTimer timer;
	timer.start();
	while (!networkHandler->isConnected() && (timer.elapsed() < 5000))
	{
		logic->PeriodicProcess();
		QThread::msleep(10);
	}
	timer.restart();
	while (timer.elapsed() < 200) // ConnectedEvent is queued just after the state changes
	{
		logic->PeriodicProcess();
		QThread::msleep(10);
	}
}

struct SignalCounts
{
	int connected = 0;
	int reconnected = 0;
	int disconnected = 0;
};

void countSignals(cx::NetworkHandlerPtr networkHandler, SignalCounts& counts)
{
	QObject::connect(networkHandler.get(), &cx::NetworkHandler::connected, [&counts]() { ++counts.connected; });
	QObject::connect(networkHandler.get(), &cx::NetworkHandler::reconnected, [&counts]() { ++counts.reconnected; });
	QObject::connect(networkHandler.get(), &cx::NetworkHandler::disconnected, [&counts]() { ++counts.disconnected; });
}
}

TEST_CASE("NetworkHandler: tracking and video share one connection attempt, without waiting for a missing server", "[plugins][org.custusx.core.openigtlink3][integration]")
{
	igtlioLogicPointer logic = igtlioLogicPointer::New();
	cx::NetworkHandlerPtr networkHandler(new cx::NetworkHandler(logic));
	ClosedPort closedPort;
	int port = closedPort.port();
	REQUIRE(port > 0);

	QElapsedTimer timer;
	timer.start();
	networkHandler->acquireConnection("tracking", "127.0.0.1", port);
	networkHandler->acquireConnection("video", "127.0.0.1", port);
	CHECK(timer.elapsed() < 2000);
	CHECK(logic->GetNumberOfConnectors() == 1);
	CHECK(networkHandler->isConnecting("127.0.0.1", port));
	CHECK_FALSE(networkHandler->isConnected());

	networkHandler->releaseConnection("tracking");
	CHECK(logic->GetNumberOfConnectors() == 1);
	networkHandler->releaseConnection("video");
	CHECK(logic->GetNumberOfConnectors() == 0);
	CHECK_FALSE(networkHandler->isConnecting("127.0.0.1", port));
}

TEST_CASE("NetworkHandler: a connection to another server replaces the attempt", "[plugins][org.custusx.core.openigtlink3][integration]")
{
	igtlioLogicPointer logic = igtlioLogicPointer::New();
	cx::NetworkHandlerPtr networkHandler(new cx::NetworkHandler(logic));
	ClosedPort closedPort1;
	ClosedPort closedPort2;

	networkHandler->acquireConnection("tracking", "127.0.0.1", closedPort1.port());
	networkHandler->acquireConnection("video", "127.0.0.1", closedPort2.port());
	CHECK(logic->GetNumberOfConnectors() == 1);
	CHECK(networkHandler->isConnecting("127.0.0.1", closedPort2.port()));
	networkHandler->releaseConnection("tracking");
	networkHandler->releaseConnection("video");
	CHECK(logic->GetNumberOfConnectors() == 0);
}

TEST_CASE("NetworkHandler: a user that asks for another server shares the connection with a warning", "[plugins][org.custusx.core.openigtlink3][integration][not_win64]")
{
	cx::Reporter::initialize();
	{
		cx::MessageListenerPtr listener = cx::MessageListener::createWithQueue();
		TcpServer server;
		ClosedPort otherServer;
		igtlioLogicPointer logic = igtlioLogicPointer::New();
		cx::NetworkHandlerPtr networkHandler(new cx::NetworkHandler(logic));
		SignalCounts counts;
		countSignals(networkHandler, counts);

		networkHandler->acquireConnection("tracking", "127.0.0.1", server.port());
		REQUIRE(processEventsUntil([&]() { server.acceptClients(); return counts.connected > 0; }, 5000));
		networkHandler->acquireConnection("video", "127.0.0.1", otherServer.port());
		CHECK(networkHandler->isConnected());
		CHECK(logic->GetNumberOfConnectors() == 1);
		QString warning = QString("video uses the connection to 127.0.0.1:%1, not 127.0.0.1:%2").arg(server.port()).arg(otherServer.port());
		CHECK(processEventsUntil([&]() { return listener->containsText(warning); }, 1000));

		networkHandler->releaseConnection("video");
		networkHandler->releaseConnection("tracking");
	}
	cx::Reporter::shutdown();
}

TEST_CASE("NetworkHandler: connected() is emitted when the server answers, after OpenIGTLinkIO has handled its events", "[plugins][org.custusx.core.openigtlink3][integration][not_win64]")
{
	TcpServer server;
	igtlioLogicPointer logic = igtlioLogicPointer::New();
	cx::NetworkHandlerPtr networkHandler(new cx::NetworkHandler(logic));
	SignalCounts counts;
	countSignals(networkHandler, counts);

	networkHandler->acquireConnection("tracking", "127.0.0.1", server.port());
	handleConnectorEventsUntilConnected(logic, networkHandler);
	REQUIRE(networkHandler->isConnected());
	CHECK(counts.connected == 0);
	CHECK(processEventsUntil([&]() { return counts.connected > 0; }, 1000));
	CHECK_FALSE(networkHandler->isConnecting("127.0.0.1", server.port()));

	networkHandler->releaseConnection("tracking");
	processEventsUntil([]() { return false; }, 100);
	CHECK(counts.connected == 1);
	CHECK(counts.disconnected == 1);
}

TEST_CASE("NetworkHandler: a reconnect after the server was restarted emits reconnected(), not connected()", "[plugins][org.custusx.core.openigtlink3][integration][not_win64]")
{
	TcpServer server;
	igtlioLogicPointer logic = igtlioLogicPointer::New();
	cx::NetworkHandlerPtr networkHandler(new cx::NetworkHandler(logic));
	SignalCounts counts;
	countSignals(networkHandler, counts);

	networkHandler->acquireConnection("tracking", "127.0.0.1", server.port());
	REQUIRE(processEventsUntil([&]() { return server.hasClients() && counts.connected > 0; }, 5000));
	server.stop();
	REQUIRE(processEventsUntil([&]() { return counts.disconnected > 0; }, 5000));
	REQUIRE(server.start());
	CHECK(processEventsUntil([&]() { server.acceptClients(); return counts.reconnected > 0; }, 5000));
	CHECK(counts.connected == 1);
	CHECK(counts.disconnected == 1);

	networkHandler->releaseConnection("tracking");
}

TEST_CASE("NetworkHandler: a connect is not reported when the connection is released before the signal is delivered", "[plugins][org.custusx.core.openigtlink3][integration][not_win64]")
{
	TcpServer server;
	igtlioLogicPointer logic = igtlioLogicPointer::New();
	cx::NetworkHandlerPtr networkHandler(new cx::NetworkHandler(logic));
	SignalCounts counts;
	countSignals(networkHandler, counts);

	networkHandler->acquireConnection("tracking", "127.0.0.1", server.port());
	handleConnectorEventsUntilConnected(logic, networkHandler);
	REQUIRE(networkHandler->isConnected());
	networkHandler->releaseConnection("tracking");
	processEventsUntil([]() { return false; }, 100);
	CHECK(counts.connected == 0);
}

TEST_CASE("NetworkHandler: disconnected() is emitted once when the connector is stopped elsewhere, and connected() when started again", "[plugins][org.custusx.core.openigtlink3][integration][not_win64]")
{
	TcpServer server;
	igtlioLogicPointer logic = igtlioLogicPointer::New();
	cx::NetworkHandlerPtr networkHandler(new cx::NetworkHandler(logic));
	SignalCounts counts;
	countSignals(networkHandler, counts);

	networkHandler->acquireConnection("tracking", "127.0.0.1", server.port());
	REQUIRE(processEventsUntil([&]() { server.acceptClients(); return counts.connected > 0; }, 5000));
	logic->GetConnector(0)->Stop();
	CHECK(processEventsUntil([&]() { return counts.disconnected > 0; }, 5000));
	logic->GetConnector(0)->Start();
	CHECK(processEventsUntil([&]() { server.acceptClients(); return counts.connected > 1; }, 5000));
	CHECK(counts.reconnected == 0);

	networkHandler->releaseConnection("tracking");
	processEventsUntil([]() { return false; }, 100);
	CHECK(counts.disconnected == 2);
}

TEST_CASE("NetworkHandler: a slot of connected() can release the connection", "[plugins][org.custusx.core.openigtlink3][integration][not_win64]")
{
	TcpServer server;
	igtlioLogicPointer logic = igtlioLogicPointer::New();
	cx::NetworkHandlerPtr networkHandler(new cx::NetworkHandler(logic));
	cx::NetworkHandler* handler = networkHandler.get();
	QObject::connect(handler, &cx::NetworkHandler::connected, [handler]() { handler->releaseConnection("tracking"); });

	networkHandler->acquireConnection("tracking", "127.0.0.1", server.port());
	CHECK(processEventsUntil([&]() { server.acceptClients(); return logic->GetNumberOfConnectors() == 0; }, 5000));
}

// Reused code from cxtestVideoGraphics
TEST_CASE_METHOD(cxtest::VideoGraphicsFixture, "VideoGraphics: Test US sector zero conversion", "[plugins][org.custusx.core.openigtlink3][unit][visualization]")
{
	QString imageFilename = "US_small.mhd";
	vtkImageDataPtr videoImage0 = this->readImageData(imageFilename, "input image");
	vtkImageDataPtr expected = this->readImageData("US_small_sector_masked.png", "input expected");

	cx::ProbeDefinition probeDefinition = this->readProbeDefinition(imageFilename);
	cx::ProbeDefinitionPtr probeDefinitionPtr = std::make_shared<cx::ProbeDefinition>(probeDefinition);
	REQUIRE(probeDefinitionPtr);

	igtlioLogicPointer logic = igtlioLogicPointer::New();
	NetworkHandlerTester networkHandler(logic);

	cx::ImagePtr image = cx::ImagePtr(new cx::Image(imageFilename, videoImage0));
	vtkImageDataPtr vtkImage = image->getBaseVtkImageData();

	cx::ThreadResult result;
	result.probeDefinition = probeDefinitionPtr;
	result.image = image;
	CHECK(networkHandler.testCreateMask(result));
	REQUIRE(result.USMask);

	unsigned char* imagePtr = static_cast<unsigned char*> (vtkImage->GetScalarPointer());
	unsigned char* maskPtr = static_cast<unsigned char*> (result.USMask->GetScalarPointer());
	Eigen::Array3i dims(vtkImage->GetDimensions());

	unsigned pos = 200 + 200 * dims[0]; // (x, y)
	CHECK(maskPtr[pos] != 0);
	CHECK(imagePtr[pos] != 0);
	imagePtr[pos] = 0;
	CHECK(imagePtr[pos] == 0);

	CHECK(networkHandler.testConvertZeroesInsideSectorToOnes(result, 0, 255));
	CHECK(imagePtr[pos] == 255);

	 //Renders and saves images for visual inspaction, but CHECK will fail
//	this->renderImageAndCompareToExpected(image->getBaseVtkImageData(), expected);
//	cx::sleep_ms(3000);
}

TEST_CASE("NetworkHandler: only pixels that are zero in all color channels inside the sector are converted", "[plugins][org.custusx.core.openigtlink3][unit]")
{
	vtkImageDataPtr rgb = vtkImageDataPtr::New();
	rgb->SetDimensions(4, 1, 1);
	rgb->AllocateScalars(VTK_UNSIGNED_CHAR, 3);
	const unsigned char pixels[] = {0, 0, 0,  255, 0, 0,  0, 0, 200,  0, 0, 0};
	std::copy(pixels, pixels + 12, static_cast<unsigned char*>(rgb->GetScalarPointer()));
	vtkImageDataPtr mask = vtkImageDataPtr::New();
	mask->SetDimensions(4, 1, 1);
	mask->AllocateScalars(VTK_UNSIGNED_CHAR, 1);
	const unsigned char inside[] = {1, 1, 1, 0};
	std::copy(inside, inside + 4, static_cast<unsigned char*>(mask->GetScalarPointer()));

	igtlioLogicPointer logic = igtlioLogicPointer::New();
	NetworkHandlerTester networkHandler(logic);
	cx::ThreadResult result;
	result.image = cx::ImagePtr(new cx::Image("rgb", rgb));
	result.USMask = mask;
	CHECK(networkHandler.testConvertZeroesInsideSectorToOnes(result, 0, 1));

	const unsigned char expected[] = {1, 1, 1,  255, 0, 0,  0, 0, 200,  0, 0, 0};
	const unsigned char* converted = static_cast<unsigned char*>(rgb->GetScalarPointer());
	CHECK(std::vector<unsigned char>(converted, converted + 12) == std::vector<unsigned char>(expected, expected + 12));

	rgb->SetDimensions(2, 1, 1);
	rgb->AllocateScalars(VTK_UNSIGNED_CHAR, 3);
	std::fill(static_cast<unsigned char*>(rgb->GetScalarPointer()), static_cast<unsigned char*>(rgb->GetScalarPointer()) + 6, 0);
	CHECK_FALSE(networkHandler.testConvertZeroesInsideSectorToOnes(result, 0, 1));
}

TEST_CASE_METHOD(cxtest::VideoGraphicsFixture, "VideoGraphics: Test US sector zero conversion speed", "[plugins][org.custusx.core.openigtlink3][unit][visualization]")
{
	QString imageFilename = "US_small.mhd";
	vtkImageDataPtr videoImage0 = this->readImageData(imageFilename, "input image");
	vtkImageDataPtr expected = this->readImageData("US_small_sector_masked.png", "input expected");

	cx::ProbeDefinition probeDefinition = this->readProbeDefinition(imageFilename);
	cx::ProbeDefinitionPtr probeDefinitionPtr = std::make_shared<cx::ProbeDefinition>(probeDefinition);
	REQUIRE(probeDefinitionPtr);

	igtlioLogicPointer logic = igtlioLogicPointer::New();
	NetworkHandlerTester networkHandler(logic);

	cx::ImagePtr image = cx::ImagePtr(new cx::Image(imageFilename, videoImage0));
	vtkImageDataPtr vtkImage = image->getBaseVtkImageData();

	cx::ThreadResult result;
	result.probeDefinition = probeDefinitionPtr;
	result.image = image;
	CHECK(networkHandler.testCreateMask(result));
	REQUIRE(result.USMask);

	QTime clock;
	unsigned times = 100;
	int timeMs = 0;
	for(int i = 0; i < times; ++i)
	{
		image = cx::ImagePtr(new cx::Image(imageFilename, videoImage0));
		clock.start();
		networkHandler.testConvertZeroesInsideSectorToOnes(result, 0, 255);
		timeMs += clock.elapsed();
	}
	int averageTime = timeMs/times;
	CX_LOG_DEBUG() << "Average image conversion time (sampled separately) for " << times << " images: " << averageTime << " ms.";
	CHECK(averageTime < 10);

	timeMs = 0;
	clock.start();
	for(int i = 0; i < times; ++i)
	{
//		image = cx::ImagePtr(new cx::Image(imageFilename, videoImage0));
		networkHandler.testConvertZeroesInsideSectorToOnes(result, 0, 255);
	}
	timeMs += clock.elapsed();
	averageTime = timeMs/times;
	CX_LOG_DEBUG() << "Average image conversion time (whole for loop, skipped image reload) for " << times << " images: " << averageTime << " ms.";
	CHECK(averageTime < 10);
}

TEST_CASE("NetworkHandler ThreadResult", "[plugins][org.custusx.core.openigtlink3][unit]")
{
	igtlioLogicPointer logic = igtlioLogicPointer::New();
	NetworkHandlerTester networkHandler(logic);

	std::map<QString, cx::ThreadResult> devices = networkHandler.getDevices();
	CHECK(devices.size() == 0);

	QString deviceName("TestDevice");
	cx::ThreadResult result = networkHandler.testCreateThreadResultObject(deviceName);
	REQUIRE(result.deviceName == deviceName);
	REQUIRE(result.probeDefinitionFromStringMessages);
	CHECK_FALSE(result.probeDefinitionFromStringMessages->haveValidValues());
	CHECK_FALSE(result.probeDefinitionHaveChanged);
	CHECK_FALSE(result.image);
	CHECK_FALSE(result.USMask);
	CHECK_FALSE(result.zeroesInImage);
	CHECK(result.skippedImages == 0);
	CHECK(result.sentNumProbeDefinitions == 0);
	CHECK(result.shouldEmitProbeDefinition());

	devices = networkHandler.getDevices();
	CHECK(devices.size() == 1);

	networkHandler.testSaveThreadResult(result);
	devices = networkHandler.getDevices();
	CHECK(devices.size() == 1);
}

TEST_CASE("NetworkHandler: destruction waits for the image processing threads", "[plugins][org.custusx.core.openigtlink3][unit]")
{
	std::atomic<bool> finished(false);
	std::unique_ptr<NetworkHandlerTester> networkHandler(new NetworkHandlerTester(igtlioLogicPointer::New()));
	networkHandler->addImageThread([&finished]()
	{
		std::this_thread::sleep_for(std::chrono::milliseconds(200));
		finished = true;
		return cx::ThreadResult();
	});
	networkHandler.reset();
	CHECK(finished);
}

void processEventsFor(int duration_ms)
{
	QElapsedTimer timer;
	timer.start();
	while (timer.elapsed() < duration_ms)
	{
		QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
}

TEST_CASE("NetworkHandler: processed images are emitted in the order they were received", "[plugins][org.custusx.core.openigtlink3][unit]")
{
	NetworkHandlerTester networkHandler(igtlioLogicPointer::New());
	QStringList emitted;
	QObject::connect(&networkHandler, &cx::NetworkHandler::image, [&emitted](cx::ImagePtr image) { emitted << image->getUid(); });
	cx::ThreadResult first = networkHandler.testCreateThreadResultObject("first", cx::ImagePtr(new cx::Image("first", cx::Image::createDummyImageData(2, 1))));
	cx::ThreadResult second = networkHandler.testCreateThreadResultObject("second", cx::ImagePtr(new cx::Image("second", cx::Image::createDummyImageData(2, 1))));
	std::atomic<bool> releaseFirst(false);

	networkHandler.addImageThread([first, &releaseFirst]()
	{
		while (!releaseFirst)
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
		return first;
	});
	networkHandler.addImageThread([second]() { return second; });
	processEventsFor(100);
	networkHandler.testFutureImageFinished();
	CHECK(emitted.isEmpty());

	releaseFirst = true;
	processEventsFor(100);
	networkHandler.testFutureImageFinished();
	INFO("emitted: " << emitted.join(",").toStdString());
	CHECK(emitted == QStringList({"first", "second"}));
}

void setValidLinearProbe(cx::ProbeDefinitionFromStringMessagesPtr parser, QString depths)
{
	parser->parseValue(IGTLIO_KEY_PROBE_TYPE, "2");
	parser->parseValue(IGTLIO_KEY_ORIGIN, "0.0 0.0 0.0");
	parser->parseValue(IGTLIO_KEY_ANGLES, "0.0 0.0");
	parser->parseValue(IGTLIO_KEY_BOUNDING_BOX, "0 30 0 50");
	parser->parseValue(IGTLIO_KEY_DEPTHS, depths);
	parser->parseValue(IGTLIO_KEY_LINEAR_WIDTH, "30");
	parser->parseValue(IGTLIO_KEY_SPACING_X, "0.5");
	parser->parseValue(IGTLIO_KEY_SPACING_Y, "0.5");
}

TEST_CASE("NetworkHandler: the probe sector mask is made once per change, on the main thread", "[plugins][org.custusx.core.openigtlink3][unit]")
{
	NetworkHandlerTester networkHandler(igtlioLogicPointer::New());
	cx::ThreadResult first = networkHandler.testCreateThreadResultObject("BK", cxtest::Utilities::create3DImage());
	setValidLinearProbe(first.probeDefinitionFromStringMessages, "10 30");
	REQUIRE(first.probeDefinitionFromStringMessages->haveValidValues());
	networkHandler.testUpdateProbeSector(first);
	CHECK(first.probeDefinitionHaveChanged);
	REQUIRE(first.USMask);
	REQUIRE(first.probeDefinition);
	CHECK(first.sectorGeneration == 1);

	cx::ThreadResult second = networkHandler.testCreateThreadResultObject("BK", cxtest::Utilities::create3DImage());
	networkHandler.testUpdateProbeSector(second);
	CHECK_FALSE(second.probeDefinitionHaveChanged);
	CHECK(second.USMask == first.USMask);
	CHECK(second.sectorGeneration == 1);

	cx::ThreadResult third = networkHandler.testCreateThreadResultObject("BK", cxtest::Utilities::create3DImage());
	setValidLinearProbe(third.probeDefinitionFromStringMessages, "20 40");
	networkHandler.testUpdateProbeSector(third);
	CHECK(third.probeDefinitionHaveChanged);
	CHECK(third.USMask != first.USMask);
	CHECK(third.sectorGeneration == 2);

	first.zeroesInImage = false;
	networkHandler.testSaveThreadResult(first);
	CHECK(networkHandler.getDevices()["BK"].zeroesInImage);
}

TEST_CASE("NetworkHandler Process empty ThreadResult", "[plugins][org.custusx.core.openigtlink3][unit]")
{
	igtlioLogicPointer logic = igtlioLogicPointer::New();
	NetworkHandlerTester networkHandler(logic);
	networkHandler.testFutureImageFinished();

	QString deviceName("TestDevice");
	cx::ThreadResult result = networkHandler.testCreateThreadResultObject(deviceName);
	cx::ThreadResult processedResult = networkHandler.testProcessImage(result);

	REQUIRE(processedResult.deviceName == deviceName);
	REQUIRE(processedResult.probeDefinitionFromStringMessages);
	CHECK_FALSE(processedResult.probeDefinitionFromStringMessages->haveValidValues());
	CHECK_FALSE(processedResult.probeDefinitionHaveChanged);
	CHECK_FALSE(processedResult.image);
	CHECK_FALSE(processedResult.USMask);
	CHECK_FALSE(processedResult.zeroesInImage);
	CHECK(processedResult.skippedImages == 1);
	CHECK(processedResult.sentNumProbeDefinitions == 0);
	CHECK(processedResult.shouldEmitProbeDefinition());
}

} //namespace cxtest
