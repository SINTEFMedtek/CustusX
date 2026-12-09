/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#ifndef CX_NETWORKHANDLER_H_
#define CX_NETWORKHANDLER_H_

#include "org_custusx_core_openigtlink3_Export.h"
#include <memory>
#include <QMap>
#include <QSet>
#include "qfuturewatcher.h"
#include "igtlioLogic.h"
#include "igtlioSession.h"

#include "cxTransform3D.h"
#include "cxImage.h"
#include "cxMesh.h"
#include "cxProbeDefinitionFromStringMessages.h"
#include "cxSenderClockSynchronizer.h"
#include "cxPositionQuality.h"

#include "ctkVTKObject.h"

namespace cx
{

typedef std::shared_ptr<class NetworkHandler> NetworkHandlerPtr;

struct ThreadResult
{
	QString deviceName;
	ImagePtr image;
	ProbeDefinitionPtr probeDefinition;
	bool probeDefinitionHaveChanged;
	vtkImageDataPtr USMask;
	ProbeDefinitionFromStringMessagesPtr probeDefinitionFromStringMessages;
	bool zeroesInImage;
	int skippedImages;
	int sentNumProbeDefinitions = 0;
	int sectorGeneration = 0; ///< Increased by the main thread each time the probe sector changes
	bool shouldEmitProbeDefinition()
	{
		bool retval = probeDefinitionHaveChanged;
		if(sentNumProbeDefinitions < 2)
		{
			sentNumProbeDefinitions++;
			retval = true;
		}
		return retval;
	}
};

/** The status of a TRANSFORM message, from its metadata. Missing metadata gives a valid transform without quality. */
struct TransformStatus
{
	bool valid = true; ///< false: TransformStatus=INVALID, the tool is missing and the matrix is its last known position
	bool hasQuality = false; ///< PortStatus or errorRMS_mm was sent
	PositionQualitySample quality;
	QString invalidMetadata; ///< Metadata values that could not be read, empty if all were OK
};

class org_custusx_core_openigtlink3_EXPORT NetworkHandler : public QObject
{
	Q_OBJECT
	QVTK_OBJECT

public:
	NetworkHandler(igtlioLogicPointer logic);
	~NetworkHandler();

	virtual igtlioSessionPointer requestConnectToServer(std::string serverHost, int serverPort=-1, IGTLIO_SYNCHRONIZATION_TYPE sync=IGTLIO_BLOCKING, double timeout_s=5);
	virtual void disconnectFromServer();
	virtual bool isConnected() const;
	bool isConnecting(QString serverHost, int serverPort) const; ///< A connector for this server is running, but not connected yet

	/** Shared connection: connect for user (e.g. video or tracking) unless already connected. */
	void acquireConnection(QString user, QString serverHost, int serverPort);
	/** The connection is closed when the last user releases it. */
	void releaseConnection(QString user);

signals:
	void connected(); ///< The first connect of a connector
	void reconnected(); ///< The same connector connected again, e.g. after the server was restarted
	void disconnected();

	void transformWithStatus(QString devicename, Transform3D transform, double timestamp, TransformStatus status);
	void image(ImagePtr image);
	void commandRespons(QString devicename, QString xml);
	void string_message(QString message);
	void probedefinition(QString devicename, ProbeDefinitionPtr definition);

public slots:
	void resendProbedefinition();

protected slots:
	void onConnectionEvent(vtkObject* caller, void* connector, unsigned long event, void*);
	void onConnectorEvent(vtkObject* caller, void* unused, unsigned long event, void*);
	void onDeviceAddedOrRemoved(vtkObject* caller, void* connector, unsigned long event, void*callData);
	void onDeviceReceived(vtkObject * caller_device, void * unknown, unsigned long event, void *);
	void periodicProcess();
	void futureImageFinished();

protected:
	void connectToConnectionEvents();
	void connectToDeviceEvents();
	static TransformStatus readTransformStatus(igtlioDevicePointer device);
	static void addMetaData(vtkImageDataPtr image, igtlioDevicePointer device); ///< The metadata of the message as string arrays in the field data of the image, e.g. LabelName
	void reportInvalidMetadata(QString devicename, QString invalidMetadata); ///< Once per device
	ThreadResult processImage(ThreadResult result);
	bool convertZeroesInsideSectorToOnes(ThreadResult &result, int threshold = 0, int newValue = 1);
	static bool isAtMost(const unsigned char* pixel, unsigned components, int threshold);
	bool createMask(ThreadResult &result);
	double synchronizedTimestamp(QString clockId, double sentTimestampSec, double received_ms); ///< The sender's timestamp converted to the system clock, with an offset estimated per clockId
	void clearTimestampSynchronization(); ///< A new connection may have another sender clock
	void resetConnectionReports();
	void emitQueued(void (NetworkHandler::*signal)(), vtkObject* connectedConnector = NULL); ///< Not while OpenIGTLinkIO invokes its events, as a slot may stop the connector
	void connectorConnected(vtkObject* connector);
	void connectorDisconnected(vtkObject* connector, bool stopped);
	bool isOtherServer(QString serverHost, int serverPort) const; ///< Than the server of the last connection attempt
	void warnIfReplacingConnection(QString user, QString serverHost, int serverPort);
	void warnIfSharingConnectionToOtherServer(QString user, QString serverHost, int serverPort); ///< Once per user and connection attempt
	void warnIfNoServerAnswers(int attempt);
	void saveThreadResult(ThreadResult &threadResult);
	void reportDroppedImage(const QString& deviceName); ///< Once per connection
	void updateProbeSector(ThreadResult& result);
	void emitProbeDefinitionIfNeeded(const ThreadResult& result);
	ThreadResult createThreadResultObject(QString deviceName, ImagePtr image = ImagePtr());

	igtlioLogicPointer mLogic;
	igtlioSessionPointer mSession;//, mSession2;
	QSet<QString> mConnectionUsers;
	QString mServerHost;
	int mServerPort = -1;
	int mConnectionAttempt = 0;
	QSet<QString> mSharedConnectionReported;
	const int mNoServerWarningDelay_ms = 5000;
	QMap<vtkObject*, bool> mConnectorIsConnected; ///< The connectors that have connected since they were started
	QTimer *mTimer;

	std::map<QString, SenderClockSynchronizer> mClockSynchronizers; ///< Per message type and device, as they may use different clocks
	QSet<QString> mClockProblemsReported;
	QSet<QString> mInvalidMetadataReported;

	std::list<QFutureWatcher<ThreadResult>*> mSaveImageThreads; ///< In the order the images were received
	const unsigned mMaxImageThreads = 20; ///< Four times the messages OpenIGTLinkIO keeps per device (5), so bursts of queued images from up to two devices aren't dropped
	bool mDroppedImagesReported = false;
	std::map<QString, ThreadResult> mDevices;
};

} // namespace cx

Q_DECLARE_METATYPE(cx::TransformStatus)

#endif /* CX_NETWORKHANDLER_H_ */
