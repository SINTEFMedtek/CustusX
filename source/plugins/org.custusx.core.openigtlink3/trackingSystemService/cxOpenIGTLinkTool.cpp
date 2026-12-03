/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxOpenIGTLinkTool.h"
#include "cxSettings.h"

#include <QDateTime>

#include "cxTrackingPositionFilter.h"
#include "cxLogger.h"
#include "cxProbeImpl.h"

namespace cx
{
OpenIGTLinkTool::OpenIGTLinkTool(ConfigurationFileParser::ToolStructure configFileToolStructure, ToolFileParser::ToolInternalStructurePtr toolFileToolStructure) :
	ToolImpl(toolFileToolStructure->mUid, toolFileToolStructure->mUid),
	mTimestamp(0),
	mVisible(false),
	mLastReceivedPositionTime(0),
	mConfigFileToolStructure(configFileToolStructure),
	mToolFileToolStructure(toolFileToolStructure),
	mPrintedWarningAboutTimeStampMismatch(false)

{
//	CX_LOG_DEBUG() << "OpenIGTLinkTool constr mInstrumentId: " << mToolFileToolStructure.mInstrumentId << " mInstrumentScannerId: " << mToolFileToolStructure.mInstrumentScannerId;
//	CX_LOG_DEBUG() << "OpenIGTLinkTool constr mOpenIGTLinkTransformId: " << mConfigFileToolStructure.mOpenIGTLinkTransformId << " mOpenIGTLinkImageId: " << mConfigFileToolStructure.mOpenIGTLinkImageId;
	connect(&mTpsTimer, &QTimer::timeout, this, &OpenIGTLinkTool::calculateTpsSlot);
	connect(&mVisibleTimer, &QTimer::timeout, this, &OpenIGTLinkTool::calculateVisible);
	double maxErrorRMS_mm = settings()->value("ndiTrackingMaxErrorRMS", 0.0).toDouble();
	mQuality.setMaxErrorRMS(maxErrorRMS_mm > 0.0 ? maxErrorRMS_mm : PositionQuality::getDefaultMaxErrorRMS(toolFileToolStructure->mTrackerType));

	if(toolFileToolStructure->mIsProbe)
	{
//		CX_LOG_DEBUG() << "OpenIGTLinkTool is probe mInstrumentId: " << mToolFileToolStructure.mInstrumentId << " mInstrumentScannerId: " << mToolFileToolStructure.mInstrumentScannerId;
//		CX_LOG_DEBUG() << "OpenIGTLinkTool is probe";
//		mProbe = ProbeImpl::New(mConfigFileToolStructure.mOpenIGTLinkTransformId, mConfigFileToolStructure.mOpenIGTLinkImageId);
//		mProbe = ProbeImpl::New(mToolFileToolStructure.mInstrumentId, mToolFileToolStructure.mInstrumentScannerId);
		// See ProbeCalibsConfigs.xml
		// PlusDeviceSet_OpenIGTLinkCommandsTest - needs to be the same as <USScanner><Name>
		// ProbeToReference - needs to be the same as <USProbe><Name>
		ProbeImplPtr probe = ProbeImpl::New("ProbeToReference", "PlusDeviceSet_OpenIGTLinkCommandsTest");
		probe->setCalibrationReference(ProbeDefinition::calibrationReferenceFromString(toolFileToolStructure->mProbeCalibrationReference));
		mProbe = probe;
		connect(mProbe.get(), SIGNAL(sectorChanged()), this, SIGNAL(toolProbeSector()));
	}

	this->createToolGraphic();
	this->toolVisibleSlot(true);
}

QString OpenIGTLinkTool::getOpenIGTLinkImageId() const
{
	QString retval = mConfigFileToolStructure.mOpenIGTLinkImageId;
	if (retval.isEmpty())
	{
		retval = ToolImpl::getOpenIGTLinkImageId();
	}
	return retval;
}

QString OpenIGTLinkTool::getOpenIGTLinkTransformId() const
{
	QString retval = mConfigFileToolStructure.mOpenIGTLinkTransformId;
	if (retval.isEmpty())
	{
		retval = ToolImpl::getOpenIGTLinkTransformId();
	}
	return retval;
}

bool OpenIGTLinkTool::doIdCorrespondToTool(QString openIGTLinkId)
{
	bool retval = false;
	if(openIGTLinkId.compare(this->mConfigFileToolStructure.mOpenIGTLinkTransformId, Qt::CaseInsensitive) == 0)
		retval = true;
	else if(openIGTLinkId.compare(this->mConfigFileToolStructure.mOpenIGTLinkImageId, Qt::CaseInsensitive) == 0)
		retval = true;
	else if(isOpenIGTLinkIdAuroraPortNumber(openIGTLinkId))
		retval = true;
	return retval;
}

bool OpenIGTLinkTool::isOpenIGTLinkIdAuroraPortNumber(QString openIGTLinkId)
{
	if(this->mToolFileToolStructure->mTrackerType != tsAURORA)
		return false;

	//For Aurora ports, openIGTLinkId can be like this: port_0, port_1, ...
	QStringList list = openIGTLinkId.split('_');
	if(list.size() < 2)
		return false;
	if(QString::compare(list[0], "port", Qt::CaseInsensitive) != 0)
		return false;

	bool ok;
	int portNumber = list[1].toInt(&ok);
	if(ok && portNumber == this->mToolFileToolStructure->mPortNumber)
		return true;
	return false;
}

OpenIGTLinkTool::~OpenIGTLinkTool()
{
}

ProbePtr OpenIGTLinkTool::getProbe() const
{
	return mProbe;
}

double OpenIGTLinkTool::getTimestamp() const
{
	return mTimestamp;
}

bool OpenIGTLinkTool::getVisible() const
{
	return mVisible;
}

bool OpenIGTLinkTool::isInitialized() const
{
	//TODO when is a tool initialized? when it is connected to the tracker?
	return true;
}

QString OpenIGTLinkTool::getUid() const
{
	return Tool::mUid;
}

QString OpenIGTLinkTool::getName() const
{
	return Tool::mName;
}

double OpenIGTLinkTool::getTooltipOffset() const
{
	double retval = ToolImpl::getTooltipOffset();
	if (this->getProbe() && !this->hasType(Tool::TOOL_SCOPE))
	{
		// The array face, from the origin of t space: depthStart, or 0 for a probe calibrated to the array
		// center (CustusX#78)
		ProbeDefinition definition = this->getProbe()->getProbeDefinition();
		retval = definition.getDepthStart() - definition.getCalibrationReferenceDepth();
	}
	return retval;
}

void OpenIGTLinkTool::setTooltipOffset(double val)
{
	if(this->getProbe() && !this->hasType(Tool::TOOL_SCOPE))
		return;
	ToolImpl::setTooltipOffset(val);
}

bool OpenIGTLinkTool::isCalibrated() const
{
	Transform3D identity = Transform3D::Identity();

		Transform3D sMt = this->getCalibration_sMt();
		bool calibrated = !similar(sMt, identity);
		CX_LOG_DEBUG() << "Checking if openiglink tool is calibratated: " << calibrated;
		return calibrated;
}

Transform3D OpenIGTLinkTool::getCalibration_sMt() const
{
	return mToolFileToolStructure->getCalibrationAsSSC();
}

void OpenIGTLinkTool::setCalibration_sMt(Transform3D sMt)
{
	CX_LOG_INFO() << mName << " got an updated calibration";
	CX_LOG_WARNING() << "OpenIGTLinkTool::setCalibration_sMt() Receiving calibration. Should file be updated, or should it be discarded and use calibration from file instead?";
	CX_LOG_WARNING() << "Current implementation discards this received calibration. sMt: " << sMt;
//	mToolFileToolStructure.mCalibration = sMt;
	//write to file
//	mInternalStructure.saveCalibrationToFile();
}

void OpenIGTLinkTool::toolTransformAndTimestampSlot(Transform3D prMs, double timestampMS)
{
	mTimestamp = timestampMS;
	this->checkTimestampMismatch();

	//Only use reference transform if this is to be applied to the other tools
	if(!isReference() || applyReference())
	{
		this->updatePosition(prMs);
	}
	this->calculateVisible();
	if (mVisible && !mVisibleTimer.isActive())
	{
		mVisibleTimer.start(kVisibleCheckInterval_ms);
	}
}

void OpenIGTLinkTool::updatePosition(Transform3D prMs)
{
	// Ref sensor pos is applied to tools in OpenIGTLinkTrackingSystemService::receiveTransform()
	Transform3D prMt = prMs * this->getCalibration_sMt();
	Transform3D prMt_filtered = prMt;

	if (mTrackingPositionFilter)
	{
		mTrackingPositionFilter->addPosition(prMt, mTimestamp);
		prMt_filtered = mTrackingPositionFilter->getFilteredPosition();
	}

	(*mPositionHistory)[mTimestamp] = prMt; // store original in history
	m_prMt = prMt_filtered;
	emit toolTransformAndTimestamp(m_prMt, mTimestamp);
}

bool OpenIGTLinkTool::applyReference()
{
	return mConfigFileToolStructure.mApplyRefToTool;
}

void OpenIGTLinkTool::checkTimestampMismatch()
{
	mLastReceivedPositionTime = QDateTime::currentMSecsSinceEpoch();
	double diff = mLastReceivedPositionTime - mTimestamp;

	//Use system time if time difference is more than a second
	if(fabs(diff) > 1000)
	{
		this->printWarningAboutTimestampMismatch(diff);
		mTimestamp = mLastReceivedPositionTime;
	}
}

void OpenIGTLinkTool::printWarningAboutTimestampMismatch(double diff)
{
	if (mPrintedWarningAboutTimeStampMismatch) // Only print warning once to avoid spamming output
		return;

	CX_LOG_WARNING() << "Difference between system time and received tool timestamp: " << diff
									 << " The reason for this may be incompatible timestamps. "
									 << " System time will be used instead of received timestamp.";
	mPrintedWarningAboutTimeStampMismatch = true;
}

void OpenIGTLinkTool::calculateTpsSlot()
{
	int tpsNr = 0;
	size_t numberOfTransformsToCheck = ((mPositionHistory->size() >= 10) ? 10 : mPositionHistory->size());
	if (numberOfTransformsToCheck <= 1)
	{
		emit tps(0);
		return;
	}

	TimedTransformMap::reverse_iterator rit = mPositionHistory->rbegin();
	double lastTransform = rit->first;
	for (size_t i = 0; i < numberOfTransformsToCheck-1; ++i)
	{
		++rit;
	}
	double firstTransform = rit->first;
	double secondsPassed = (lastTransform - firstTransform) / 1000;

	if (!similar(secondsPassed, 0))
		tpsNr = int(numberOfTransformsToCheck / secondsPassed);
	emit tps(tpsNr);
}

void OpenIGTLinkTool::calculateVisible()
{
	//Compare only timestamps from this computer, and not the received timestamps
	//(as this computer man not be in sync with the one creating the messages)
	qint64 currentTime = QDateTime::currentMSecsSinceEpoch();
	double diff = currentTime - mLastReceivedPositionTime;
	bool visible = diff <= kMaxPositionAge_ms;
	if (visible != mVisible)
	{
		this->setVisible(visible);
	}
}

void OpenIGTLinkTool::setMissing()
{
	mLastReceivedPositionTime = 0;
	this->calculateVisible();
}

void OpenIGTLinkTool::updatePositionQuality(const PositionQualitySample& sample)
{
	mQuality.update(sample);
}

QString OpenIGTLinkTool::getOwnPositionWarning() const
{
	return mQuality.getWarning();
}

void OpenIGTLinkTool::toolVisibleSlot(bool on)
{
	if (on)
		mTpsTimer.start(1000); //calculate tps every 1 seconds
	else
		mTpsTimer.stop();
}

void OpenIGTLinkTool::setVisible(bool vis)
{
	mVisible = vis;
	if (!vis)
	{
		mVisibleTimer.stop();
		mQuality.reset();
		this->setPositionWarning(QString());
	}
	emit toolVisible(vis);
}

ToolFileParser::ToolInternalStructurePtr OpenIGTLinkTool::getToolFileToolStructure() const
{
	return mToolFileToolStructure;
}

bool OpenIGTLinkTool::isReference()
{
	return getToolFileToolStructure()->mIsReference;
}


}//namespace cx
