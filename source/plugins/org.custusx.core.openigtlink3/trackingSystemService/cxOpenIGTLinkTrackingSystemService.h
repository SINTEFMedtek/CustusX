/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#ifndef CXOPENIGTLINKTRACKINGSYSTEMSERVICE_H_
#define CXOPENIGTLINKTRACKINGSYSTEMSERVICE_H_

#include "org_custusx_core_openigtlink3_Export.h"
#include <memory>

#include <QThread>
#include <map>

#include "cxNetworkHandler.h"
#include "cxTrackingService.h"
#include "cxTrackingSystemService.h"

namespace cx
{
typedef std::shared_ptr<class NetworkHandler> NetworkHandlerPtr;
typedef std::shared_ptr<class OpenIGTLinkTool> OpenIGTLinkToolPtr;

/**
 * Tracking system service that gets tracking information from an OpenIGTLink source
 *
 * \ingroup org_custusx_core_openigtlink
 *
 * \date 2015-03-03
 * \author Janne Beate Bakeng
 */
class org_custusx_core_openigtlink3_EXPORT OpenIGTLinkTrackingSystemService : public TrackingSystemService
{
	Q_OBJECT
	Q_INTERFACES(cx::TrackingSystemService)

public:
	OpenIGTLinkTrackingSystemService(NetworkHandlerPtr networkHandler, TrackingServicePtr trackingService = TrackingServicePtr());
	virtual ~OpenIGTLinkTrackingSystemService();

	virtual QString getUid() const;
	virtual void setState(const Tool::State val); ///< asynchronously request a state. Wait for signal stateChanged()
	virtual std::vector<ToolPtr> getTools();
	virtual TrackerConfigurationPtr getConfiguration();
	virtual ToolPtr getReference(); ///< reference tool used by entire tracking service - NOTE: system fails if several TrackingSystemServices define this tool

	virtual void startFallbackTracking(QString configurationFile);

protected:
	void internalSetState(Tool::State val);
	void updateState();
	bool isServerConnected() const;
	void connectToServer();
	void disconnectFromServer();
	OpenIGTLinkToolPtr getTool(QString devicename);
	bool printTransformIdWarning(QString devicename);

	QStringList mTransformIdWarningPrinted;

protected slots:
	virtual void configure(); ///< sets up the software
	virtual void deconfigure(); ///< deconfigures the software
	virtual void receiveTransform(QString devicename, Transform3D transform, double timestampMS);
	void receiveTransformWithStatus(QString devicename, Transform3D transform, double timestampMS, TransformStatus status);

private slots:
	void serverIsConnected();
	void serverConnectionChanged();
	void globalConfigurationFileChangedSlot(QString key);

	void receiveCalibration(QString devicename, Transform3D calibration);
	void receiveProbedefinition(QString devicename, ProbeDefinitionPtr definition);
	void applyPendingProbeDefinitions();

private:
	void applyProbeDefinition(ToolPtr tool, ProbeDefinitionPtr definition);
	void hideToolsRelativeToReference();
	bool isWaitingForReference(OpenIGTLinkToolPtr tool) const; ///< The tool position can't be made relative to the reference
	void updatePositionWarnings(OpenIGTLinkToolPtr tool); ///< All tools for the reference, as they include its warning
	void updatePositionWarning(OpenIGTLinkToolPtr tool);
	void referenceVisibleChanged(bool visible); ///< The tools positioned relative to the reference are hidden with it

	std::map<QString, OpenIGTLinkToolPtr> mTools;
	OpenIGTLinkToolPtr mReference;
	NetworkHandlerPtr mNetworkHandler;
	TrackingServicePtr mTrackingService;
	std::map<QString, ProbeDefinitionPtr> mPendingProbeDefinitions;
	Tool::State mLastTrackingState;
	bool mConfigured; ///< The tool configuration is for OpenIGTLink, and the tools are created
	Tool::State mRequestedState; ///< The state asked for. The state is at most tsCONFIGURED while not connected
	bool mConnectionAcquired; ///< Tracking uses the shared OpenIGTLink connection
	bool mFallback; ///< Tracking the tools of another system's configuration, whose device is used by another application
	QString mFallbackConfigurationFile;
	Transform3D m_tsMref; ///< The last reference position from the server, in tracker space

signals:
	void setInternalState(const Tool::State val);
};
typedef std::shared_ptr<OpenIGTLinkTrackingSystemService> OpenIGTLinkTrackingSystemServicePtr;

} /* namespace cx */

#endif /* CXOPENIGTLINKTRACKINGSYSTEMSERVICE_H_ */

