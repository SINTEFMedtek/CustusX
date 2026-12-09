/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxNetworkHandler.h"

#include <algorithm>
#include <QTimer>
#include <qtconcurrentrun.h>

#include "igtlioLogic.h"
#include "igtlioImageDevice.h"
#include "igtlioTransformDevice.h"
#include "igtlioStatusDevice.h"
#include "igtlioStringDevice.h"

#include "igtlioConnector.h"

#include "igtlioImageConverter.h"
#include "igtlioTransformConverter.h"
#include "igtlioCommandConverter.h"
#include "igtlioStatusConverter.h"
#include "igtlioStringConverter.h"
#include "igtlioUsSectorDefinitions.h"

#include "cxLogger.h"
#include "cxTime.h"
#include "cxProbeSector.h"
#include "cxProbeDefinition.h"
#include "qfuturewatcher.h"
#include <vtkFieldData.h>
#include <vtkImageData.h>
#include <vtkStringArray.h>

namespace cx
{

NetworkHandler::NetworkHandler(igtlioLogicPointer logic) :
	mTimer(new QTimer(this))
{
	qRegisterMetaType<Transform3D>("Transform3D");
	qRegisterMetaType<ImagePtr>("ImagePtr");
	qRegisterMetaType<TransformStatus>("TransformStatus");

	mLogic = logic;

	this->connectToConnectionEvents();
	this->connectToDeviceEvents();

	connect(mTimer, SIGNAL(timeout()), this, SLOT(periodicProcess()));
	mTimer->start(5);
}

NetworkHandler::~NetworkHandler()
{
	mTimer->stop();
	for (QFutureWatcher<ThreadResult>* watcher : mSaveImageThreads)
	{
		watcher->waitForFinished();
	}
}

igtlioSessionPointer NetworkHandler::requestConnectToServer(std::string serverHost, int serverPort, IGTLIO_SYNCHRONIZATION_TYPE sync, double timeout_s)
{
	mSession = mLogic->ConnectToServer(serverHost, serverPort, sync, timeout_s);
	if (mSession && mSession->GetConnector())
	{
		// TCP already detects transfer errors. The CRC of each video frame took about 8% of a CPU core at 40 Hz.
		mSession->GetConnector()->SetCheckCRC(false);
	}
	//This seems to cause the OpenIGTLink crash (#15): Not sure if this use of OpenIGTLink is threadsafe.
	//Disabled for now
	// mSession2 = mLogic->ConnectToServer(serverHost, 18945, sync, timeout_s);//Hack for getting video and tracking from two different OpenIGTLink servers
	return mSession;
}

bool NetworkHandler::isConnected() const
{
	// Also connections made from the OpenIGTLink connection widget, which uses the same logic
	bool retval = false;
	for (int i = 0; mLogic && i < mLogic->GetNumberOfConnectors() && !retval; ++i)
	{
		igtlioConnectorPointer connector = mLogic->GetConnector(i);
		retval = connector && connector->GetState() == igtlioConnector::STATE_CONNECTED;
	}
	return retval;
}

void NetworkHandler::acquireConnection(QString user, QString serverHost, int serverPort)
{
	mConnectionUsers.insert(user);
	if (!this->isConnected() && !this->isConnecting(serverHost, serverPort))
	{
		this->warnIfReplacingConnection(user, serverHost, serverPort);
		this->disconnectFromServer(); // stop an earlier attempt to connect to another server
		CX_LOG_INFO() << QString("NetworkHandler: Connecting to OpenIGTLink server %1:%2 for %3").arg(serverHost).arg(serverPort).arg(user);
		mServerHost = serverHost;
		mServerPort = serverPort;
		// Without waiting: the connector keeps trying in its own thread, and connected() is emitted when it succeeds
		this->requestConnectToServer(serverHost.toStdString(), serverPort, IGTLIO_ASYNCHRONOUS);
		int attempt = ++mConnectionAttempt;
		mSharedConnectionReported.clear();
		QTimer::singleShot(mNoServerWarningDelay_ms, this, [this, attempt]() { this->warnIfNoServerAnswers(attempt); });
	}
	else
	{
		this->warnIfSharingConnectionToOtherServer(user, serverHost, serverPort);
	}
}

bool NetworkHandler::isOtherServer(QString serverHost, int serverPort) const
{
	return (serverHost != mServerHost) || (serverPort != mServerPort);
}

void NetworkHandler::warnIfSharingConnectionToOtherServer(QString user, QString serverHost, int serverPort)
{
	if (mSession && this->isOtherServer(serverHost, serverPort) && !mSharedConnectionReported.contains(user))
	{
		CX_LOG_WARNING() << QString("NetworkHandler: %1 uses the connection to %2:%3, not %4:%5 from its settings")
							.arg(user).arg(mServerHost).arg(mServerPort).arg(serverHost).arg(serverPort);
		mSharedConnectionReported.insert(user);
	}
}

void NetworkHandler::warnIfReplacingConnection(QString user, QString serverHost, int serverPort)
{
	QSet<QString> otherUsers = mConnectionUsers;
	otherUsers.remove(user);
	if (mSession && this->isOtherServer(serverHost, serverPort) && !otherUsers.isEmpty())
	{
		CX_LOG_WARNING() << QString("NetworkHandler: %1 connects to %2:%3, which replaces the connection to %4:%5 that %6 also uses")
							.arg(user).arg(serverHost).arg(serverPort).arg(mServerHost).arg(mServerPort).arg(QStringList(otherUsers.values()).join(", "));
	}
}

void NetworkHandler::warnIfNoServerAnswers(int attempt)
{
	if ((attempt == mConnectionAttempt) && this->isConnecting(mServerHost, mServerPort))
	{
		CX_LOG_WARNING() << QString("NetworkHandler: No OpenIGTLink server answers at %1:%2. Still trying.").arg(mServerHost).arg(mServerPort);
	}
}

bool NetworkHandler::isConnecting(QString serverHost, int serverPort) const
{
	igtlioConnector* connector = mSession ? mSession->GetConnector() : NULL;
	bool waiting = connector && (connector->GetState() == igtlioConnector::STATE_WAIT_CONNECTION);
	return waiting && (serverHost == mServerHost) && (serverPort == mServerPort);
}

void NetworkHandler::releaseConnection(QString user)
{
	mConnectionUsers.remove(user);
	if (mConnectionUsers.isEmpty())
	{
		this->disconnectFromServer();
	}
}

void NetworkHandler::disconnectFromServer()
{
	// Also a connector whose thread has not started yet, else two connectors would run at once
	if (mSession && mSession->GetConnector())
	{
		igtlioConnectorPointer connector = mSession->GetConnector();
		if (connector->GetState() != igtlioConnector::STATE_OFF)
		{
			CX_LOG_DEBUG() << "NetworkHandler: Disconnecting from server" << connector->GetName();
		}
		connector->Stop();
		mLogic->RemoveConnector(connector);
	}
	mSession = igtlioSessionPointer();
	// if (mSession2->GetConnector() && mSession2->GetConnector()->GetState()!=igtlioConnector::STATE_OFF)
	// {
		// CX_LOG_DEBUG() << "NetworkHandler: Disconnecting from server" << mSession2->GetConnector()->GetName();
		// igtlioConnectorPointer connector2 = mSession2->GetConnector();
		// connector2->Stop();
		// mLogic->RemoveConnector(connector2);
	// }
}

void NetworkHandler::resetConnectionReports()
{
	mInvalidMetadataReported.clear();
	mDroppedImagesReported = false;
}

void NetworkHandler::clearTimestampSynchronization()
{
	mClockSynchronizers.clear();
	mClockProblemsReported.clear();
}

double NetworkHandler::synchronizedTimestamp(QString clockId, double sentTimestampSec, double received_ms)
{
	SenderClockSynchronizer& synchronizer = mClockSynchronizers[clockId];
	double retval = synchronizer.getTimestamp(sentTimestampSec * 1000, received_ms);
	if (synchronizer.usedReceiveTime() && !mClockProblemsReported.contains(clockId))
	{
		// Reported once: e.g. a frozen ultrasound scanner stops its clock
		CX_LOG_INFO() << "NetworkHandler: The timestamps of " << clockId << " don't follow the system clock, using the receive time until they do";
		mClockProblemsReported.insert(clockId);
	}
	return retval;
}

void NetworkHandler::onDeviceReceived(vtkObject* caller_device, void* unknown, unsigned long event , void*)
{
	Q_UNUSED(unknown);
	Q_UNUSED(event);
	vtkSmartPointer<igtlioDevice> receivedDevice(reinterpret_cast<igtlioDevice*>(caller_device));

	igtlioBaseConverter::HeaderData header = receivedDevice->GetHeader();
	std::string device_type = receivedDevice->GetDeviceType();

	double received_ms = getMilliSecondsSinceEpoch();

//	CX_LOG_DEBUG() << "Device is modified, device type: " << device_type << " on device: " << receivedDevice->GetDeviceName() << " equipmentId: " << header.equipmentId;

	// Currently the only id available is the Device name defined in Plus xml. Looking like this: Probe_sToReference_s
	// Use this for all message types for now, instead of equipmentId.
	// Anser integration may send equipmentId, so this is checked for when we get a transform.
	QString deviceName(receivedDevice->GetDeviceName().c_str());
	// Only images and transforms are timestamped, each type and device on its own clock offset
	QString clockId = QString("%1:%2").arg(device_type.c_str()).arg(deviceName);

	if(device_type == igtlioImageConverter::GetIGTLTypeName())
	{
		igtlioImageDevicePointer imageDevice = igtlioImageDevice::SafeDownCast(receivedDevice);

		igtlioImageConverter::ContentData content = imageDevice->GetContent();
		addMetaData(content.image, receivedDevice);

//		QString deviceName(header.deviceName.c_str());
//		QString deviceName(header.equipmentId.c_str());//Use equipmentId
		ImagePtr cximage = ImagePtr(new Image(deviceName, content.image, deviceName, imUS));
		double timestampMS = this->synchronizedTimestamp(clockId, header.timestamp, received_ms);
		cximage->setAcquisitionTime( QDateTime::fromMSecsSinceEpoch(qint64(timestampMS)));
		cximage->setSoftwareAcquisitionTime(QDateTime::fromMSecsSinceEpoch(qint64(received_ms)));
		//this->decode_rMd(msg, retval);

		//Use the igtlio meta data from the image message
		std::string metaLabel;
		std::string metaDataValue;
		QStringList igtlioLabels;

		igtlioLabels << IGTLIO_KEY_PROBE_TYPE;
		igtlioLabels << IGTLIO_KEY_ORIGIN;
		igtlioLabels << IGTLIO_KEY_ANGLES;
		igtlioLabels << IGTLIO_KEY_BOUNDING_BOX;
		igtlioLabels << IGTLIO_KEY_DEPTHS;
		igtlioLabels << IGTLIO_KEY_LINEAR_WIDTH;
		igtlioLabels << IGTLIO_KEY_SPACING_X;
		igtlioLabels << IGTLIO_KEY_SPACING_Y;
		igtlioLabels << IGTLIO_KEY_SPACING_Z;
		igtlioLabels << IGTLIO_KEY_TIMESTAMP;
		//TODO: Use deciveNameLong when this is defined in IGTLIO and sent with Plus

		ThreadResult result = createThreadResultObject(deviceName, cximage);

		// Optional, so not in igtlioLabels, which warns when one is missing (CustusX#78). Cleared when an image
		// doesn't have them, e.g. from another streamer with the same device name
		if(!receivedDevice->GetMetaDataElement(CX_KEY_ARRAY_CENTER, metaDataValue))
		{
			metaDataValue.clear();
		}
		result.probeDefinitionFromStringMessages->parseValue(CX_KEY_ARRAY_CENTER, metaDataValue.c_str());
		if(!receivedDevice->GetMetaDataElement(CX_KEY_ARRAY_RADIUS, metaDataValue))
		{
			metaDataValue = "0";
		}
		result.probeDefinitionFromStringMessages->parseValue(CX_KEY_ARRAY_RADIUS, metaDataValue.c_str());

		for (int i = 0; i < igtlioLabels.size(); ++i)
		{
			metaLabel = igtlioLabels[i].toStdString();
			bool gotMetaData = receivedDevice->GetMetaDataElement(metaLabel, metaDataValue);
			if(!gotMetaData)
			{
				if(!result.probeDefinitionFromStringMessages->haveValidValues())
					CX_LOG_WARNING() << "Cannot get needed igtlio meta information: " << metaLabel;
			}
			else
			{
				result.probeDefinitionFromStringMessages->parseValue(metaLabel.c_str(), metaDataValue.c_str());
				//CX_LOG_DEBUG() << "Read variable " << metaLabel << " = " << metaDataValue;
				//It seems like we still don't get meta info from PLUS, use string messages for now (See ProbeDefinitionFromStringMessages)
				//To fix this for now: Set ClientHeaderVersion to IGTL_HEADER_VERSION_2 in src/PlusOpenIGTLink/PlusIgtlClientInfo.cxx, instead of IGTL_HEADER_VERSION_1
				if(QString(metaLabel.c_str()) == IGTLIO_KEY_TIMESTAMP)
				{
					qint64 originalTime = qint64(QString(metaDataValue.c_str()).toDouble());
					cximage->setOriginalAcquisitionTime(QDateTime::fromMSecsSinceEpoch(originalTime));
				}
			}
		}

		if(result.probeDefinitionFromStringMessages->haveValidValues())
		{
			//Use threading for processing image
			bool thread = true;
			if(thread)
			{
				//Limit the images being processed, especially as debug mode can stack up a high number of threads
				if(mSaveImageThreads.size() < mMaxImageThreads)
				{
					result.image = cximage->copy();//Thread need a copy, as VTK object isn't threadsafe
					this->updateProbeSector(result);
					QFuture<ThreadResult> future = QtConcurrent::run(this, &NetworkHandler::processImage, result);
					QFutureWatcher<ThreadResult>* futureWatcher = new QFutureWatcher<ThreadResult>(this);
					connect(futureWatcher, SIGNAL(finished()), this, SLOT(futureImageFinished()));
					futureWatcher->setFuture(future);
					mSaveImageThreads.push_back(futureWatcher);
				}
				else
				{
					this->reportDroppedImage(deviceName);
				}
			}
			else
			{
				result.image = cximage;
				this->updateProbeSector(result);
				result = processImage(result);
				this->emitProbeDefinitionIfNeeded(result);
				emit image(cximage);
				this->saveThreadResult(result);
			}
		}
		else
			CX_LOG_WARNING() << "Probe sector is not valid. Dropping received image";

		// CX-366: Currenly we don't use the transform from the image message, because there is no specification of what this transform should be.
		// Only the transforms from the transform messages are used.
//		double timestamp = header.timestamp;
//		Transform3D cxtransform = Transform3D::fromVtkMatrix(content.transform);
//		emit transform(deviceName, cxtransform, timestamp);
	}
	else if(device_type == igtlioTransformConverter::GetIGTLTypeName())
	{
		igtlioTransformDevicePointer transformDevice = igtlioTransformDevice::SafeDownCast(receivedDevice);
		igtlioTransformConverter::ContentData content = transformDevice->GetContent();

//		QString deviceName(content.deviceName.c_str());
//		QString deviceName(header.equipmentId.c_str());//Use equipmentId
		//QString streamIdTo(content.streamIdTo.c_str());
		//QString streamIdFrom(content.streamIdFrom.c_str());
		Transform3D cxtransform = Transform3D::fromVtkMatrix(content.transform);
		double timestampMS = this->synchronizedTimestamp(clockId, header.timestamp, received_ms);

//		CX_LOG_DEBUG() << "TRANSFORM: "
//										<< " deviceName: " << deviceName
//										<< " transform: " << cxtransform;


		// Try to use equipmentId from OpenIGTLink meta data. If not present use deviceName.
		// Having equipmentId in OpenIGTLink meta data is something we would like to have a part of the OpenIGTLinkIO standard,
		// and added to the messages from Plus.
		std::string openigtlinktransformid;
		bool gotTransformId = receivedDevice->GetMetaDataElement("equipmentId", openigtlinktransformid);
		QString transformId = gotTransformId ? qstring_cast(openigtlinktransformid) : deviceName;

		TransformStatus status = readTransformStatus(receivedDevice);
		this->reportInvalidMetadata(transformId, status.invalidMetadata);
		emit transformWithStatus(transformId, cxtransform, timestampMS, status);
	}
	else if(device_type == igtlioStatusConverter::GetIGTLTypeName())
	{
		igtlioStatusDevicePointer status = igtlioStatusDevice::SafeDownCast(receivedDevice);

		igtlioStatusConverter::ContentData content = status->GetContent();

		CX_LOG_DEBUG() << "STATUS: "	<< " code: " << content.code
										<< " subcode: " << content.subcode
										<< " errorname: " << content.errorname
										<< " statusstring: " << content.statusstring;

	}
	else if(device_type == igtlioStringConverter::GetIGTLTypeName())
	{
		igtlioStringDevicePointer string = igtlioStringDevice::SafeDownCast(receivedDevice);

		igtlioStringConverter::ContentData content = string->GetContent();

//		CX_LOG_DEBUG() << "STRING: "	<< " equipmentId: " << header.equipmentId
//										<< " encoding: " << content.encoding
//										<< " string: " << content.string_msg;

		QString message(content.string_msg.c_str());

		ThreadResult result = createThreadResultObject(deviceName);
		//Allow string messages to modify probe definition, as well as meta info.
		result.probeDefinitionFromStringMessages->parseStringMessage(header, message);

		emit string_message(message);
	}
	else
	{
		CX_LOG_WARNING() << "Found unhandled devicetype: " << device_type;
	}
}

ThreadResult NetworkHandler::createThreadResultObject(QString deviceName, ImagePtr image)
{
	ThreadResult result = mDevices[deviceName];
	if(result.deviceName.isEmpty())
	{
		result.deviceName = deviceName;
		result.probeDefinitionFromStringMessages = ProbeDefinitionFromStringMessagesPtr(new ProbeDefinitionFromStringMessages);
		mDevices[deviceName].deviceName = deviceName;
		mDevices[deviceName].probeDefinitionFromStringMessages = result.probeDefinitionFromStringMessages;
	}
	if(image)
	{
		result.image = image;
		result.probeDefinitionFromStringMessages->setImage(image);
	}
	return result;
}

void NetworkHandler::resendProbedefinition()
{
	std::map<QString, ThreadResult>::iterator it = mDevices.begin();
	for( ; it != mDevices.end(); ++it)
	{
		it->second.sentNumProbeDefinitions = 0;
	}
}

/** Replaces the field data of the image with the metadata of the message. */
void NetworkHandler::addMetaData(vtkImageDataPtr image, igtlioDevicePointer device)
{
	if (image)
	{
		vtkSmartPointer<vtkFieldData> fieldData = vtkSmartPointer<vtkFieldData>::New();
		const igtl::MessageBase::MetaDataMap& metaData = device->GetMetaData();
		for (igtl::MessageBase::MetaDataMap::const_iterator iter = metaData.begin(); iter != metaData.end(); ++iter)
		{
			vtkSmartPointer<vtkStringArray> value = vtkSmartPointer<vtkStringArray>::New();
			value->SetName(iter->first.c_str());
			value->InsertNextValue(iter->second.second);
			fieldData->AddArray(value);
		}
		image->SetFieldData(fieldData);
	}
}

/** Emits the processed images in the order they were received, stopping at the first one still being processed */
void NetworkHandler::futureImageFinished()
{
	while (!mSaveImageThreads.empty() && mSaveImageThreads.front()->isFinished())
	{
		QFutureWatcher<ThreadResult>* watcher = mSaveImageThreads.front();
		mSaveImageThreads.pop_front();
		ThreadResult threadResult = watcher->future().result();
		watcher->deleteLater();

		this->emitProbeDefinitionIfNeeded(threadResult);
		emit image(threadResult.image);
		saveThreadResult(threadResult);
	}
	 // CX_LOG_DEBUG() << "Threads: " << mSaveImageThreads.size();
}

void NetworkHandler::reportDroppedImage(const QString& deviceName)
{
	if (!mDroppedImagesReported)
	{
		CX_LOG_WARNING() << "NetworkHandler: Dropping images from " << deviceName << ", as the image processing doesn't keep up";
		mDroppedImagesReported = true;
	}
}

/** On the main thread: keeps the zero conversion state of a result from the current probe sector */
void NetworkHandler::saveThreadResult(ThreadResult &threadResult)
{
	ThreadResult& stored = mDevices[threadResult.deviceName];
	if (threadResult.sectorGeneration == stored.sectorGeneration)
	{
		stored.zeroesInImage = threadResult.zeroesInImage;
		stored.skippedImages = threadResult.skippedImages;
	}
}

/** On the main thread: a new probe definition and sector mask when the received probe values change.
 *  The image threads only read them, and never use the probe definition parser.
 */
void NetworkHandler::updateProbeSector(ThreadResult& result)
{
	ThreadResult& stored = mDevices[result.deviceName];
	bool changed = result.probeDefinitionFromStringMessages->takeChanged();
	if (changed)
	{
		stored.probeDefinition = result.probeDefinitionFromStringMessages->createProbeDefintion(result.deviceName);
		stored.USMask = vtkImageDataPtr();
		this->createMask(stored);
		++stored.sectorGeneration;
		stored.zeroesInImage = true;
		stored.skippedImages = 0;
		stored.sentNumProbeDefinitions = 0;
	}
	result.probeDefinitionHaveChanged = changed;
	result.probeDefinition = stored.probeDefinition;
	result.USMask = stored.USMask;
	result.sectorGeneration = stored.sectorGeneration;
	result.zeroesInImage = stored.zeroesInImage;
	result.skippedImages = stored.skippedImages;
}

/** On the main thread: emitting probe definitions for every image slows down the frame rate, so only when needed */
void NetworkHandler::emitProbeDefinitionIfNeeded(const ThreadResult& result)
{
	ThreadResult& stored = mDevices[result.deviceName];
	stored.probeDefinitionHaveChanged = result.probeDefinitionHaveChanged;
	if (result.probeDefinition && stored.shouldEmitProbeDefinition())
	{
		emit probedefinition(result.deviceName, result.probeDefinition);
	}
}

void NetworkHandler::onConnectionEvent(vtkObject* caller, void* connector, unsigned long event , void*)
{
	Q_UNUSED(caller);
	igtlioConnector* changed = reinterpret_cast<igtlioConnector*>(connector);
	if ((event==igtlioLogic::ConnectionAddedEvent) && changed)
	{
		// connected()/disconnected() follow the connector's own events
		foreach(int eventId, QList<int>() << igtlioConnector::ConnectedEvent << igtlioConnector::DisconnectedEvent << igtlioConnector::DeactivatedEvent)
		{
			qvtkConnect(changed, eventId, this, SLOT(onConnectorEvent(vtkObject*, void*, unsigned long, void*)));
		}
	}
	if ((event==igtlioLogic::ConnectionAboutToBeRemovedEvent) && changed)
	{
		this->connectorDisconnected(changed, true);
	}
}

void NetworkHandler::onConnectorEvent(vtkObject* caller, void* unused, unsigned long event, void*)
{
	Q_UNUSED(unused);
	if (event == igtlioConnector::ConnectedEvent)
	{
		this->connectorConnected(caller);
	}
	else if (event == igtlioConnector::DisconnectedEvent)
	{
		this->connectorDisconnected(caller, false);
	}
	else if (event == igtlioConnector::DeactivatedEvent)
	{
		this->connectorDisconnected(caller, true);
	}
}

void NetworkHandler::connectorConnected(vtkObject* connector)
{
	// Before the data of the new connection is used
	this->clearTimestampSynchronization();
	this->resetConnectionReports();
	bool reconnect = mConnectorIsConnected.contains(connector);
	mConnectorIsConnected[connector] = true;
	this->emitQueued(reconnect ? &NetworkHandler::reconnected : &NetworkHandler::connected, connector);
}

void NetworkHandler::connectorDisconnected(vtkObject* connector, bool stopped)
{
	if (mConnectorIsConnected.value(connector, false))
	{
		this->emitQueued(&NetworkHandler::disconnected);
	}
	if (stopped)
	{
		mConnectorIsConnected.remove(connector); // a new start is a first connect again
	}
	else if (mConnectorIsConnected.contains(connector))
	{
		mConnectorIsConnected[connector] = false;
	}
}

void NetworkHandler::emitQueued(void (NetworkHandler::*signal)(), vtkObject* connectedConnector)
{
	QMetaObject::invokeMethod(this, [this, signal, connectedConnector]()
	{
		// A connect is not reported if the connection was lost or released before this is run
		if (!connectedConnector || mConnectorIsConnected.value(connectedConnector, false))
		{
			emit (this->*signal)();
		}
	}, Qt::QueuedConnection);
}

void NetworkHandler::onDeviceAddedOrRemoved(vtkObject* caller, void* void_device, unsigned long event, void* callData)
{
	Q_UNUSED(caller);
	Q_UNUSED(callData);
	if (event==igtlioLogic::NewDeviceEvent)
	{
		igtlioDevicePointer device(reinterpret_cast<igtlioDevice*>(void_device));
		if(device)
		{
			CX_LOG_DEBUG() << " NetworkHandler is listening to " << device->GetDeviceName();
			qvtkReconnect(NULL, device, igtlioDevice::ReceiveEvent, this, SLOT(onDeviceReceived(vtkObject*, void*, unsigned long, void*)));
		}
	}
	if (event==igtlioLogic::RemovedDeviceEvent)
	{
		CX_LOG_WARNING() << "TODO: on remove device event, not implemented";
	}
}

void NetworkHandler::periodicProcess()
{
	mLogic->PeriodicProcess();
}

void NetworkHandler::connectToConnectionEvents()
{
	foreach(int eventId, QList<int>()
			<< igtlioLogic::ConnectionAddedEvent
			<< igtlioLogic::ConnectionAboutToBeRemovedEvent
			)
	{
		qvtkReconnect(NULL, mLogic, eventId,
					  this, SLOT(onConnectionEvent(vtkObject*, void*, unsigned long, void*)));
	}
}

void NetworkHandler::connectToDeviceEvents()
{
	foreach(int eventId, QList<int>()
			<< igtlioLogic::NewDeviceEvent
			<< igtlioLogic::RemovedDeviceEvent
			)
	{
		qvtkReconnect(NULL, mLogic, eventId,
					this, SLOT(onDeviceAddedOrRemoved(vtkObject*, void*, unsigned long, void*)));
	}
}

TransformStatus NetworkHandler::readTransformStatus(igtlioDevicePointer device)
{
	TransformStatus retval;
	std::string value;
	if (device->GetMetaDataElement("TransformStatus", value))
	{
		retval.valid = qstring_cast(value).compare("INVALID", Qt::CaseInsensitive) != 0;
	}
	retval.quality.visible = retval.valid;
	bool ok = false;
	if (device->GetMetaDataElement("PortStatus", value))
	{
		QString text = qstring_cast(value);
		retval.quality.portStatus = text.toInt(&ok, text.startsWith("0x", Qt::CaseInsensitive) ? 16 : 10);
		ok = ok && retval.quality.portStatus >= 0;
		retval.hasQuality = retval.hasQuality || ok;
		retval.invalidMetadata += ok ? "" : QString(" PortStatus=%1").arg(qstring_cast(value));
	}
	if (device->GetMetaDataElement("errorRMS_mm", value))
	{
		retval.quality.errorRMS_mm = qstring_cast(value).toDouble(&ok);
		retval.hasQuality = retval.hasQuality || ok;
		retval.invalidMetadata += ok ? "" : QString(" errorRMS_mm=%1").arg(qstring_cast(value));
	}
	retval.invalidMetadata = retval.invalidMetadata.trimmed();
	return retval;
}

void NetworkHandler::reportInvalidMetadata(QString devicename, QString invalidMetadata)
{
	if (!invalidMetadata.isEmpty() && !mInvalidMetadataReported.contains(devicename))
	{
		CX_LOG_WARNING() << "OpenIGTLink: Can't read the metadata of transform " << devicename << ": " << invalidMetadata;
		mInvalidMetadataReported.insert(devicename);
	}
}

/** On an image thread: converts zero pixels inside the sector, using the mask from updateProbeSector() */
ThreadResult NetworkHandler::processImage(ThreadResult result)
{
	// Turn off zero conversion if we get a frame without zeroes. Recheck for zeroes every 30 images
	if(result.zeroesInImage || (result.skippedImages > 30))
	{
		// CX_LOG_DEBUG() << "*** Removing zeroes from US image ***";
		result.zeroesInImage = convertZeroesInsideSectorToOnes(result);
		result.skippedImages = 0;
	}
	else
	{
		++result.skippedImages;
		//			CX_LOG_DEBUG() << "No zeroes in incoming US image";
	}

	return result;
}

/** All the components of the pixel are at most the threshold */
bool NetworkHandler::isAtMost(const unsigned char* pixel, unsigned components, int threshold)
{
	bool retval = true;
	for (unsigned i = 0; retval && i < components; ++i)
	{
		retval = pixel[i] <= threshold;
	}
	return retval;
}

bool NetworkHandler::convertZeroesInsideSectorToOnes(ThreadResult &result, int threshold, int newValue)
{
	bool retval = false;
	if(result.USMask && result.USMask->GetNumberOfPoints() == result.image->getBaseVtkImageData()->GetNumberOfPoints())
	{
		Eigen::Array3i maskDims(result.USMask->GetDimensions());
		unsigned char* maskPtr = static_cast<unsigned char*> (result.USMask->GetScalarPointer());
		unsigned char* imagePtr = static_cast<unsigned char*> (result.image->getBaseVtkImageData()->GetScalarPointer());
		unsigned components = result.image->getBaseVtkImageData()->GetNumberOfScalarComponents();
		unsigned colorComponents = std::min(components, 3u); //Only RGB components, not Alpha
		unsigned size = maskDims[0] * maskDims[1];
		for (unsigned pos = 0; pos < size; pos++)
		{
			unsigned char* pixel = imagePtr + pos*components;
			if (maskPtr[pos] != 0 && isAtMost(pixel, colorComponents, threshold))
			{
				std::fill(pixel, pixel + colorComponents, newValue);
				retval = true;
			}
		}
	}
	return retval;
}

bool NetworkHandler::createMask(ThreadResult &result)
{
	if(!result.probeDefinition)
	{
		CX_LOG_WARNING() << "No ProbeDefinition";
		return false;
	}
	ProbeSector probeSector;
	probeSector.setData(*result.probeDefinition.get());

	result.USMask = probeSector.getMask();
	return true;
}

} // namespace cx
