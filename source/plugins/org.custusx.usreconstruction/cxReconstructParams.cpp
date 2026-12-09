/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxReconstructParams.h"

#include "cxStringProperty.h"
#include "cxDoubleProperty.h"
#include "cxBoolProperty.h"
#include "cxTransferFunctions3DPresets.h"
#include "cxColorPixels.h"
#include "cxDoubleRange.h"
#include "cxPatientModelService.h"
#include "cxLogger.h"
#include "cxTypeConversions.h"

//Windows fix
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace cx
{

ReconstructParams::ReconstructParams(PatientModelServicePtr patientModelService, XmlOptionFile settings) :
	mPatientModelService(patientModelService),
	mSettings(settings)
{
	connect(mPatientModelService.get(), &PatientModelService::patientChanged, this, &ReconstructParams::onPatientChanged);
}

QString ReconstructParams::getPreset(QString preset, bool angio)
{
	QString retval = preset;
	if (angio && preset == "US B-Mode")
	{
		retval = "US Angio";
	}
	else if (!angio && preset == "US Angio")
	{
		retval = "US B-Mode";
	}
	return retval;
}

ReconstructParams::~ReconstructParams()
{
	mSettings.save();
}

void ReconstructParams::onPatientChanged()
{
	if (mParameters.empty())
		return;

	PresetTransferFunctions3DPtr presets = mPatientModelService->getPresetTransferFunctions3D();
	QStringList presetList;
	if (presets)
	{
		presetList = presets->getPresetList(imUS);
		mPresetTFAdapter->setValueRange(presetList);
	}
}

void ReconstructParams::createParameters()
{
	if (!mParameters.empty())
		return;

	mSettings.getElement("algorithms");

	mOrientationAdapter = StringProperty::initialize("Orientation", "",
		"Algorithm to use for output volume orientation", "MiddleFrame",
		QString("PatientReference MiddleFrame").split(" "),
		mSettings.getElement());
	connect(mOrientationAdapter.get(), &StringProperty::valueWasSet, this, &ReconstructParams::changedInputSettings);
	this->add(mOrientationAdapter);

	mFlipImages = BoolProperty::initialize("Flip images", "Flip images L/R",
		"Mirror the images laterally (left to right) before they are used, both in the reconstruction and in any image based correction by the algorithm. "
		"For acquisitions where the scanner image was flipped. Not saved, and turned off when another recording is selected.", false,
		QDomElement());
	connect(mFlipImages.get(), SIGNAL(valueWasSet()), this, SIGNAL(changedInputSettings()));
	this->add(mFlipImages);

	// note: value range initialized by onPatientChanged()
	mPresetTFAdapter = StringProperty::initialize("Preset", "",
		"Preset transfer function to apply to the reconstructed volume", "US B-Mode", QStringList(),
		mSettings.getElement());
	connect(mPresetTFAdapter.get(), &StringProperty::valueWasSet, this, &ReconstructParams::transferFunctionChangedSlot);
	this->add(mPresetTFAdapter);

	mMaskReduce = StringProperty::initialize("Reduce mask (% in 1D)", "",
		"Speedup by reducing mask size", "3",
		QString("0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15").split(" "),
		mSettings.getElement());
	connect(mMaskReduce.get(), &StringProperty::valueWasSet, this, &ReconstructParams::changedInputSettings);
	this->add(mMaskReduce);

	mPosFilterType = StringProperty::initialize("Position Filter", "",
		"Filter for the position (tracking) data. Off: no filtering. Moving average: centered moving average, with length set by Position Filter Strength. "
		"Holt: Holt's exponential smoothing with level and trend, set by the Holt parameters.", "Moving average",
		QString("Off,Moving average,Holt").split(","),
		mSettings.getElement());
	connect(mPosFilterType.get(), &StringProperty::valueWasSet, this, &ReconstructParams::changedInputSettings);
	this->add(mPosFilterType);

    mPosFilterStrength = StringProperty::initialize("Position Filter Strength", "",
        "Strength of the moving average position filter (half window length in tracker samples) - 0 means off", "2",
        QString("0 1 2 3 4 5 6 7").split(" "),
        mSettings.getElement());
    connect(mPosFilterStrength.get(), &StringProperty::valueWasSet, this, &ReconstructParams::changedInputSettings);
    this->add(mPosFilterStrength);

	mHoltAlpha = DoubleProperty::initialize("Holt alpha", "",
		"Holt position filter: Smoothing of the level, from 0 to 1. A high value follows the tracking data closely (1 = no smoothing), a low value smooths more", 0.5,
		DoubleRange(0.01, 1, 0.01), 2,
		mSettings.getElement());
	connect(mHoltAlpha.get(), SIGNAL(valueWasSet()), this, SIGNAL(changedInputSettings()));
	this->add(mHoltAlpha);

	mHoltBeta = DoubleProperty::initialize("Holt beta", "",
		"Holt position filter: Smoothing of the trend (the rate of change), from 0 to 1. A high value adapts quickly to changes in the speed, a low value gives a more stable trend", 0.3,
		DoubleRange(0, 1, 0.01), 2,
		mSettings.getElement());
	connect(mHoltBeta.get(), SIGNAL(valueWasSet()), this, SIGNAL(changedInputSettings()));
	this->add(mHoltBeta);

	mHoltBothDirections = BoolProperty::initialize("Holt both directions", "",
		"Holt position filter: Filter forward and backward in time and use the mean. The Holt filter alone is delayed compared to the tracking data, this removes the delay.", true,
		mSettings.getElement());
	connect(mHoltBothDirections.get(), SIGNAL(valueWasSet()), this, SIGNAL(changedInputSettings()));
	this->add(mHoltBothDirections);

	mHoltAddTrend = BoolProperty::initialize("Holt add trend", "",
		"Holt position filter: Use level + trend as the filtered value (as in the description of the filter), instead of the level. The result is ahead of the level by one sample and has more noise.", false,
		mSettings.getElement());
	connect(mHoltAddTrend.get(), SIGNAL(valueWasSet()), this, SIGNAL(changedInputSettings()));
	this->add(mHoltAddTrend);

	mWriteProcessedPositions = BoolProperty::initialize("Save processed positions", "",
		"Save the positions used by the reconstruction, after filtering, time calibration and any correction by the algorithm, "
		"next to the input data as .tp.corr and .tts.corr.", false,
		mSettings.getElement());
	this->add(mWriteProcessedPositions);

    mAlignTimestamps = BoolProperty::initialize("Align timestamps", "",
		"Align the first of tracker and frame timestamps, ignoring lags.", false,
		mSettings.getElement());
	connect(mAlignTimestamps.get(), SIGNAL(valueWasSet()), this, SIGNAL(changedInputSettings()));
	this->add(mAlignTimestamps);

    mPositionThinning = BoolProperty::initialize("Position Thinning", "",
        "If 'on', tracking positions that deviate greatly from neighbours will be replaced with an interpolated value", false,
        mSettings.getElement());
    connect(mPositionThinning.get(), SIGNAL(valueWasSet()), this, SIGNAL(changedInputSettings()));
    this->add(mPositionThinning);

	mTimeCalibration = DoubleProperty::initialize("Extra Temporal Calib", "",
		"Set an offset in ms to subtract from the frame timestamps, in addition to the one used in acquisition", 0.0,
		DoubleRange(-1000, 1000, 10), 0,
		mSettings.getElement());
	connect(mTimeCalibration.get(), SIGNAL(valueWasSet()), this, SIGNAL(changedInputSettings()));
	this->add(mTimeCalibration);

	double maxVolumeSizeFactor = 1024*1024;
	mMaxVolumeSize = DoubleProperty::initialize("Volume Size", "",
		"Output Volume Size (Mb)", 32*maxVolumeSizeFactor,
		DoubleRange(maxVolumeSizeFactor, maxVolumeSizeFactor*500, maxVolumeSizeFactor), 0,
		mSettings.getElement());
	mMaxVolumeSize->setInternal2Display(1.0/maxVolumeSizeFactor);
	connect(mMaxVolumeSize.get(), SIGNAL(valueWasSet()), this, SIGNAL(changedInputSettings()));
	this->add(mMaxVolumeSize);

	mAngioAdapter = BoolProperty::initialize("Angio data", "",
		"Ultrasound angio data is used as input", false,
		mSettings.getElement());
	connect(mAngioAdapter.get(), SIGNAL(valueWasSet()), this, SIGNAL(changedInputSettings()));
	this->add(mAngioAdapter);

	mCreateBModeWhenAngio = BoolProperty::initialize("Dual Angio", "",
		"If angio requested, also create a B-mode reconstruction based on the same data set.", true,
		mSettings.getElement());
	connect(mCreateBModeWhenAngio.get(), SIGNAL(valueWasSet()), this, SIGNAL(changedInputSettings()));
	this->add(mCreateBModeWhenAngio);

	DoublePropertyPtr angioMeshThreshold = DoubleProperty::initialize("Angio mesh threshold", "",
		"The angio mesh is the surface where the angio volume has this value (0-255)", 20,
		DoubleRange(1, 255, 1), 0,
		mSettings.getElement());
	this->add(angioMeshThreshold);

	DoublePropertyPtr angioColorDifference = DoubleProperty::initialize("Angio color difference", "",
		"Pixels whose color channels differ by more than this share of the 0-255 range are angio (e.g. Doppler). "
		"Raise it if gray values with a tint are taken as angio, lower it to keep faint colors", cDefaultMinColorDifference,
		DoubleRange(0, 1, 0.01), 2,
		mSettings.getElement());
	connect(angioColorDifference.get(), SIGNAL(valueWasSet()), this, SIGNAL(changedInputSettings()));
	this->add(angioColorDifference);

	mAlgorithmAdapter = StringProperty::initialize("Algorithm", "", "Choose algorithm to use for reconstruction",
			QString(), QStringList(), mSettings.getElement());
	connect(mAlgorithmAdapter.get(), &StringProperty::valueWasSet, this, &ReconstructParams::changedInputSettings);
	this->add(mAlgorithmAdapter);

	this->onPatientChanged();
}

void ReconstructParams::add(PropertyPtr param)
{
	mParameters[param->getUid()] = param;
}

PropertyPtr ReconstructParams::getParameter(QString uid)
{
	if (mParameters.empty())
		this->createParameters();
	if (mParameters.count(uid))
			return mParameters[uid];
	return PropertyPtr();
}

QStringList ReconstructParams::getParameterUids() const
{
	QStringList retval;
	for (std::map<QString, PropertyPtr>::const_iterator iter=mParameters.begin(); iter!=mParameters.end(); ++iter)
		retval << iter->first;
	return retval;
}

void ReconstructParams::transferFunctionChangedSlot()
{
	//Use angio reconstruction also if only transfer function is set to angio
	if(mPresetTFAdapter->getValue() == "US Angio")
	{
		reportDebug("Reconstructing angio (Because of angio transfer function)");
		mAngioAdapter->setValue(true);
	}
	else if(mPresetTFAdapter->getValue() == "US B-Mode" && mAngioAdapter->getValue())
	{
		reportDebug("Not reconstructing angio (Because of B-Mode transfer function)");
		mAngioAdapter->setValue(false);
	}
}



}
