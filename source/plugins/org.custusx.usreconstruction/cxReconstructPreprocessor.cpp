/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/


#include "cxReconstructPreprocessor.h"

#include "cxLogger.h"
#include "cxReconstructCore.h"
#include <vtkImageData.h>
#include <cstring>
#include <vtkPolyData.h>
#include <QFileInfo>
#include "cxTime.h"
#include "cxTypeConversions.h"
#include "cxRegistrationTransform.h"
#include "cxVolumeHelpers.h"
#include "cxTransferFunctions3DPresets.h"
#include "cxTimeKeeper.h"
#include "cxUSFrameData.h"

#include "cxUSReconstructInputDataAlgoritms.h"
#include "cxPatientModelService.h"
#include "cxMathUtils.h"
#include "cxPositionFilter.h"

#include <algorithm>
#include <QThread>
#include <memory>
#include "cxReconstructionMethodService.h"

namespace cx
{

namespace
{
/** A copy of the image, mirrored laterally (along x). The input image is not changed, as it may be kept for reuse. */
vtkImageDataPtr flipImageLaterally(vtkImageDataPtr image)
{
	vtkImageDataPtr retval = vtkImageDataPtr::New();
	retval->DeepCopy(image);
	int dims[3];
	image->GetDimensions(dims);
	size_t pixelSize = size_t(image->GetScalarSize()) * size_t(image->GetNumberOfScalarComponents());
	const unsigned char* source = static_cast<const unsigned char*>(image->GetScalarPointer());
	unsigned char* target = static_cast<unsigned char*>(retval->GetScalarPointer());
	for (int row = 0; row < dims[1]*dims[2]; ++row) //All rows (lines of constant y and z)
	{
		size_t rowStart = size_t(row) * size_t(dims[0]);
		for (int x = 0; x < dims[0]; ++x)
		{
			std::memcpy(target + (rowStart + x)*pixelSize, source + (rowStart + dims[0] - 1 - x)*pixelSize, pixelSize);
		}
	}
	retval->Modified();
	return retval;
}
}

ReconstructPreprocessor::ReconstructPreprocessor(PatientModelServicePtr patientModelService) :
	mInput(ReconstructCore::InputParams()),
	mPatientModelService(patientModelService)
{
    mPrMd = Transform3D::Identity();
    mMaxTimeDiff = 250; // TODO: Change default value for max allowed time difference between tracking and image time tags
    // TODO Legg inn andre rekonstruksjonsparametre?
    //
    //
}

ReconstructPreprocessor::~ReconstructPreprocessor()
{
}

std::vector<ProcessedUSInputDataPtr> ReconstructPreprocessor::createProcessedInput(std::vector<bool> angio)
{

	mFileData.mUsRaw->setMinColorDifference(mInput.mAngioColorDifference);
	std::vector<std::vector<vtkImageDataPtr> > frames = mFileData.mUsRaw->initializeFrames(angio, this->createColorFrameFilter());

	if (mInput.mFlipImages) // The probe geometry is mirrored in flipProbeDefinitionLaterally(), so the mask and the frame positions match
	{
		for (unsigned i=0; i<frames.size(); ++i)
			for (unsigned j=0; j<frames[i].size(); ++j)
				frames[i][j] = flipImageLaterally(frames[i][j]);
	}

	std::vector<ProcessedUSInputDataPtr> retval;
	vtkImageDataPtr mask = mFileData.getMask();

	for (unsigned i=0; i<angio.size(); ++i)
	{
		std::vector<TimedPosition> positions = mFileData.mFrames;
		this->selectFrames(&frames[i], &positions, mask, angio[i] && !mFileData.is8bit());
		ProcessedUSInputDataPtr input;
		input.reset(new ProcessedUSInputData(frames[i],
											 positions,
											 mFileData.getMask(),
											 mFileData.mFilename,
											 QFileInfo(mFileData.mFilename).completeBaseName() ));
		if(!mFileData.getMask())
		{
			CX_LOG_ERROR() << "ReconstructPreprocessor::createProcessedInput: No US mask";
			return retval;
		}
		// Lets the frame positions be converted back to tracking positions (prMt)
		input->setTrackingTransforms(mPrMd, mFileData.mProbeDefinition.get_tMu() * mFileData.mProbeDefinition.get_uMv());
		input->setImagesFlipped(mInput.mFlipImages);
		CX_ASSERT(Eigen::Array3i(frames[i][0]->GetDimensions()).isApprox(Eigen::Array3i(mFileData.getMask()->GetDimensions())));
		retval.push_back(input);
	}
	return retval;
}

/** The color frame filters of the extensions, one after the other, with the mask of the frames before they are flipped. Empty without filters or colors. */
std::function<vtkImageDataPtr(vtkImageDataPtr)> ReconstructPreprocessor::createColorFrameFilter() const
{
	std::function<vtkImageDataPtr(vtkImageDataPtr)> retval;
	std::vector<USColorFrameFilter> filters = mInput.mColorFrameFilters;
	vtkImageDataPtr mask = mUnflippedMask;
	if (!filters.empty() && !mFileData.is8bit())
	{
		retval = [filters, mask](vtkImageDataPtr frame)
		{
			for (unsigned i = 0; i < filters.size(); ++i)
			{
				frame = filters[i](frame, mask);
			}
			return frame;
		};
	}
	return retval;
}

/** The frames that all the frame selectors of the extensions select, unless none would be left. */
void ReconstructPreprocessor::selectFrames(std::vector<vtkImageDataPtr>* frames, std::vector<TimedPosition>* positions, vtkImageDataPtr mask, bool angio)
{
	std::vector<bool> selected(frames->size(), true);
	for (unsigned i = 0; i < mInput.mFrameSelectors.size(); ++i)
	{
		std::vector<bool> bySelector = mInput.mFrameSelectors[i](*frames, mask, angio);
		bool valid = bySelector.size() == selected.size();
		for (unsigned j = 0; valid && j < selected.size(); ++j)
		{
			selected[j] = selected[j] && bySelector[j];
		}
		if (!valid)
		{
			reportWarning(QString("A frame selection of a reconstruction extension is not used: it has %1 values for %2 frames").arg(bySelector.size()).arg(selected.size()));
		}
	}
	unsigned removed = std::count(selected.begin(), selected.end(), false);
	if (removed > 0 && removed < selected.size() && frames->size() == positions->size())
	{
		std::vector<vtkImageDataPtr> keptFrames;
		std::vector<TimedPosition> keptPositions;
		for (unsigned i = 0; i < selected.size(); ++i)
		{
			if (selected[i])
			{
				keptFrames.push_back(frames->at(i));
				keptPositions.push_back(positions->at(i));
			}
		}
		report(QString("Left out %1 of %2 %3 frames, as selected by a reconstruction extension").arg(removed).arg(frames->size()).arg(angio ? "angio" : "B-mode"));
		*frames = keptFrames;
		*positions = keptPositions;
	}
	else if (removed > 0)
	{
		reportWarning(QString("All %1 frames are used: the frame selection would leave none, or the frames do not match the %2 positions").arg(frames->size()).arg(positions->size()));
	}
}

/**
 * Apply time calibration function y = ax + b, where
 *  y = calibrated(new) position timestamp
 *  x = old position timestamp
 *  a = input scale
 *  b = input offset
 * \param offset Offset between images and positions.
 * \param scale Scale between images and positions.
 */
void ReconstructPreprocessor::calibrateTimeStamps(double offset, double scale)
{
	for (unsigned int i = 0; i < mFileData.mPositions.size(); i++)
	{
		mFileData.mPositions[i].mTime = scale * mFileData.mPositions[i].mTime + offset;
	}
}

/**
 * Calculate timestamp calibration in an adhoc way, by assuming that
 * images and positions start and stop at the exact same time.
 *
 * This is an option only - use with care!
 */
void ReconstructPreprocessor::alignTimeSeries()
{
	report("Generate time calibration based on input time stamps.");
	double framesSpan = mFileData.mFrames.back().mTime - mFileData.mFrames.front().mTime;
	double positionsSpan = mFileData.mPositions.back().mTime - mFileData.mPositions.front().mTime;
	double scale = framesSpan / positionsSpan;

	double offset = mFileData.mFrames.front().mTime - scale * mFileData.mPositions.front().mTime;

	this->calibrateTimeStamps(offset, scale);
}

/**Crop the input data with the image cliprect.
 * Update probe sector info accordingly
 */
/**
 * Mirror the lateral position of the probe origin and the clip rect (in pixels), for images that are flipped laterally
 * (left to right) by flipImageLaterally(). The sector (or linear) shape is symmetric about the origin.
 * Must be done after the cropping, as it uses the size of the cropped image.
 */
void ReconstructPreprocessor::flipProbeDefinitionLaterally()
{
	ProbeDefinition sector = mFileData.mProbeDefinition.mData;
	double lastColumn = sector.getSize().width() - 1;

	Vector3D origin_p = sector.getOrigin_p();
	origin_p[0] = lastColumn - origin_p[0];

	DoubleBoundingBox3D clipRect_p = sector.getClipRect_p();
	double xMin = clipRect_p[0];
	double xMax = clipRect_p[1];
	clipRect_p[0] = lastColumn - xMax;
	clipRect_p[1] = lastColumn - xMin;

	sector.setOrigin_p(origin_p);
	sector.setClipRect_p(clipRect_p);
	mFileData.mProbeDefinition.setData(sector);
}

void ReconstructPreprocessor::cropInputData()
{
	//IntBoundingBox3D
	ProbeDefinition sector = mFileData.mProbeDefinition.mData;
	IntBoundingBox3D cropbox(sector.getClipRect_p().data());
	cropbox = this->reduceCropboxToImageSize(cropbox, sector.getSize());
	Eigen::Vector3i shift = cropbox.corner(0,0,0).cast<int>();
	Eigen::Vector3i size = cropbox.range().cast<int>() + Eigen::Vector3i(1,1,0); // convert from extent format to size format by adding 1
	mFileData.mUsRaw->setCropBox(cropbox);

	DoubleBoundingBox3D clipRect_p = sector.getClipRect_p();
	Vector3D origin_p = sector.getOrigin_p();

	for (unsigned i=0; i<3; ++i)
	{
		clipRect_p[2*i] -= shift[i];
		clipRect_p[2*i+1] -= shift[i];
		origin_p[i] -= shift[i];
	}

	sector.setClipRect_p(clipRect_p);
	sector.setOrigin_p(origin_p);
	sector.setSize(QSize(size[0], size[1]));
	mFileData.mProbeDefinition.setData(sector);
}

IntBoundingBox3D ReconstructPreprocessor::reduceCropboxToImageSize(IntBoundingBox3D cropbox, QSize size)
{
	cropbox[0] = std::max(cropbox[0], 0);
	cropbox[2] = std::max(cropbox[2], 0);
	cropbox[4] = std::max(cropbox[4], 0);

	cropbox[1] = std::min(cropbox[1], size.width() - 1);
	cropbox[3] = std::min(cropbox[3], size.height() - 1);

	return cropbox;
}

/** Calibrate the input tracker and frame timestamps.
 *
 *  Add a  constant time shift if set. (this comes in addition to
 *  a time calibration set in the probe calibration file).
 *
 *  If set, ignore the relative positioning between time series
 *  and rather set the first tracker and frame time equal.
 *
 */
void ReconstructPreprocessor::applyTimeCalibration()
{
	double timeshift = mInput.mExtraTimeCalibration;
	// The shift is on frames. The calibrate function applies to tracker positions,
	// hence the positive sign. (real use: subtract from frame data)
	//  std::cout << "TIMESHIFT " << timeshift << std::endl;
	//  timeshift = -timeshift;
	if (!similar(0.0, timeshift))
		report("Applying reconstruction-time calibration to tracking data: " + qstring_cast(
																 timeshift) + "ms");
	this->calibrateTimeStamps(timeshift, 1.0);

	// ignore calibrations
	if (mInput.mAlignTimestamps)
	{
		this->alignTimeSeries();
	}
}


struct RemoveDataType
{
	RemoveDataType() : count(0), err(-1) {}
	void add(double _err) { ++count; err=((err<0)?_err:std::min(_err, err)); }
	unsigned count;
	double err;
};

void ReconstructPreprocessor::filterPositions()
{
	std::unique_ptr<PositionFilter> filter;
	if (mInput.mPosFilterType == "Holt")
	{
		CX_LOG_DEBUG() << QString("Position filter: Holt, alpha=%1, beta=%2%3%4")
						  .arg(mInput.mHoltAlpha).arg(mInput.mHoltBeta)
						  .arg(mInput.mHoltBothDirections ? ", forward and backward" : ", forward only")
						  .arg(mInput.mHoltAddTrend ? ", level + trend" : "");
		filter.reset(new HoltPositionFilter(mFileData.mPositions, mInput.mHoltAlpha, mInput.mHoltBeta, mInput.mHoltBothDirections, mInput.mHoltAddTrend));
	}
	else if (mInput.mPosFilterType != "Off")
	{
		// Moving average (default)
		unsigned filterStrength = mInput.mPosFilterStrength;
		CX_LOG_DEBUG() << "Filter length specified " << filterStrength;
		filter.reset(new PositionFilter(filterStrength, mFileData.mPositions));
	}
	if (filter)
	{
		filter->filterPositions();
	}
}

void ReconstructPreprocessor::positionThinning()
{
	// If enabled, try to remove "suspect" data (large jumps etc.)
	// Replace tracking positions that deviate greatly from neighbours with an interpolated value
}


/**
 * Find interpolated position values for each frame based on the input position
 * data.
 * Current implementation:
 * Linear interpolation
 */
void ReconstructPreprocessor::interpolatePositions(bool reportRemovedFrames)
{
	mFileData.mUsRaw->resetRemovedFrames();
	unsigned long startFrames = mFileData.mFrames.size();

	std::map<unsigned,RemoveDataType> removedData;

	for (unsigned i_frame = 0; i_frame < mFileData.mFrames.size();)
	{
		std::vector<TimedPosition>::iterator posIter;
		posIter = lower_bound(mFileData.mPositions.begin(), mFileData.mPositions.end(), mFileData.mFrames[i_frame]);

		unsigned i_pos = unsigned(distance(mFileData.mPositions.begin(), posIter));
		if (i_pos != 0)
			i_pos--;

		if (i_pos >= mFileData.mPositions.size() - 1)
			i_pos = unsigned(mFileData.mPositions.size()) - 2;

		// Remove frames too far from the positions
		// Don't increment frame index since the index now points to the next element
		double timeToPos1 = timeToPosition(i_frame, unsigned(i_pos));
		double timeToPos2 = timeToPosition(i_frame, i_pos+1);
		if ((timeToPos1 > mMaxTimeDiff) || (timeToPos2 > mMaxTimeDiff))
		{
			removedData[i_frame].add(std::max(timeToPos1, timeToPos2));

			mFileData.mFrames.erase(mFileData.mFrames.begin() + i_frame);
			mFileData.mUsRaw->removeFrame(i_frame);
		}
		else
		{
			double t_delta_tracking = mFileData.mPositions[i_pos + 1].mTime - mFileData.mPositions[i_pos].mTime;
			double t = 0;
			if (!similar(t_delta_tracking, 0))
				t = (mFileData.mFrames[i_frame].mTime - mFileData.mPositions[i_pos].mTime) / t_delta_tracking;
			//			mFileData.mFrames[i_frame].mPos = interpolate(mFileData.mPositions[i_pos].mPos, mFileData.mPositions[i_pos + 1].mPos, t);
			mFileData.mFrames[i_frame].mPos = cx::USReconstructInputDataAlgorithm::slerpInterpolate(mFileData.mPositions[i_pos].mPos, mFileData.mPositions[i_pos + 1].mPos, t);
			i_frame++;// Only increment if we didn't delete the frame
		}
	}

	if (reportRemovedFrames)
	{
		this->reportRemovedFrames(removedData, startFrames);
	}
}


double ReconstructPreprocessor::timeToPosition(unsigned i_frame, unsigned i_pos)
{
		return fabs(mFileData.mFrames[i_frame].mTime - mFileData.mPositions[i_pos].mTime);
}

void ReconstructPreprocessor::reportRemovedFrames(const std::map<unsigned, RemoveDataType>& removedData, unsigned startFrames)
{
	unsigned removeCount=0;
	for (std::map<unsigned,RemoveDataType>::const_iterator iter=removedData.begin(); iter!=removedData.end(); ++iter)
	{
		unsigned first = iter->first+removeCount;
		unsigned last = first + iter->second.count-1;
		report(QString("Removed input frame [%1-%2]. Time diff=%3").arg(first).arg(last).arg(iter->second.err, 0, 'f', 1));
		removeCount += iter->second.count;
	}

	double removed = double(startFrames - mFileData.mFrames.size()) / double(startFrames);
	if (removed > 0.02)
	{
		double percent = removed * 100;
		if (percent > 1)
		{
			reportWarning("Removed " + QString::number(percent, 'f', 1) + "% of the "+ qstring_cast(startFrames) + " frames.");
		}
		else
		{
			report("Removed " + QString::number(percent, 'f', 1) + "% of the " + qstring_cast(startFrames) + " frames.");
		}
	}
}

/**
 * Generate a rectangle (2D) defining ROI in input image space
 */
std::vector<Vector3D> ReconstructPreprocessor::generateInputRectangle()
{
	std::vector<Vector3D> retval(4);
	vtkImageDataPtr mask = mFileData.getMask();
	if (!mask)
	{
		reportError("Reconstructer::generateInputRectangle() + requires mask");
		return retval;
	}
	Eigen::Array3i dims = mFileData.mUsRaw->getDimensions();
	Vector3D spacing = mFileData.mUsRaw->getSpacing();

	Eigen::Array3i maskDims(mask->GetDimensions());

	if (( maskDims[0]<dims[0] )||( maskDims[1]<dims[1] ))
		reportError(QString("input data (%1) and mask (%2) dim mimatch")
								.arg(qstring_cast(dims))
								.arg(qstring_cast(maskDims)));

	int xmin = maskDims[0];
	int xmax = 0;
	int ymin = maskDims[1];
	int ymax = 0;

	unsigned char* ptr = static_cast<unsigned char*> (mask->GetScalarPointer());
	for (int x = 0; x < maskDims[0]; x++)
		for (int y = 0; y < maskDims[1]; y++)
		{
			unsigned char val = ptr[x + y * maskDims[0]];
			if (val != 0)
			{
				xmin = std::min(xmin, x);
				ymin = std::min(ymin, y);
				xmax = std::max(xmax, x);
				ymax = std::max(ymax, y);
			}
		}

	//Reduce the output volume by reducing the mask when determining output volume size
	double red = mInput.mMaskReduce;
	int reduceX = int((xmax - xmin) * (red / 100));
	int reduceY = int((ymax - ymin) * (red / 100));

	xmin += reduceX;
	xmax -= reduceX;
	ymin += reduceY;
	ymax -= reduceY;

	retval[0] = Vector3D(xmin * spacing[0], ymin * spacing[1], 0);
	retval[1] = Vector3D(xmax * spacing[0], ymin * spacing[1], 0);
	retval[2] = Vector3D(xmin * spacing[0], ymax * spacing[1], 0);
	retval[3] = Vector3D(xmax * spacing[0], ymax * spacing[1], 0);

	return retval;
}

/**Compute the orientation part of the transform prMd, denoted as prMdd.
 * /return the prMdd.
 *
 * Pre:  mFrames[i].mPos = prMu
 * Post: mFrames[i].mPos = d'Mu, where d' is an oriented but not translated data space.
 */
Transform3D ReconstructPreprocessor::applyOutputOrientation()
{
	Transform3D prMdd = Transform3D::Identity();

	if (mInput.mOrientation == "PatientReference")
	{
		// identity
	}
	else if (mInput.mOrientation == "MiddleFrame")
	{
		prMdd = mFileData.mFrames[mFileData.mFrames.size() / 2].mPos;
	}
	else
	{
		reportError("no orientation algorithm selected in reconstruction");
	}

	// apply the selected orientation to the frames.
	Transform3D ddMpr = prMdd.inv();
	for (unsigned i = 0; i < mFileData.mFrames.size(); i++)
	{
		// mPos = prMu
		mFileData.mFrames[i].mPos = ddMpr * mFileData.mFrames[i].mPos;
		// mPos = ddMu
	}

	return prMdd;
}

/**
 * Compute the transform from input to output space using the
 * orientation of the mid-frame and the point cloud from the mask.
 * mExtent is computed as a by-product
 *
 * Pre:  mFrames[i].mPos = prMu
 * Post: mFrames[i].mPos = dMu
 *       mExtent is defined
 */
void ReconstructPreprocessor::findExtentAndOutputTransform()
{
	if (mFileData.mFrames.empty())
		return;
	// A first guess for d'Mu with correct orientation
	Transform3D prMdd = this->applyOutputOrientation();
	//mFrames[i].mPos = d'Mu, d' = only rotation

	// Find extent of all frames as a point cloud
	std::vector<Vector3D> inputRect = this->generateInputRectangle();
	std::vector<Vector3D> outputRect;
	for (unsigned slice = 0; slice < mFileData.mFrames.size(); slice++)
	{
		Transform3D dMu = mFileData.mFrames[slice].mPos;
		for (unsigned i = 0; i < inputRect.size(); i++)
		{
			outputRect.push_back(dMu.coord(inputRect[i]));
		}
	}

	DoubleBoundingBox3D extent = DoubleBoundingBox3D::fromCloud(outputRect);

	// Translate dMu to output volume origo
	Transform3D T_origo = createTransformTranslate(extent.corner(0, 0, 0));
	Transform3D prMd = prMdd * T_origo; // transform from output space to patref, use when storing volume.
	for (unsigned i = 0; i < mFileData.mFrames.size(); i++)
	{
		mFileData.mFrames[i].mPos = T_origo.inv() * mFileData.mFrames[i].mPos;
	}

	// Calculate optimal output image spacing and dimensions based on US frame spacing
	double inputSpacing = std::min(mFileData.mUsRaw->getSpacing()[0], mFileData.mUsRaw->getSpacing()[1]);
	mOutputVolumeParams = OutputVolumeParams(extent, inputSpacing, mInput.mMaxOutputVolumeSize);

	mOutputVolumeParams.set_rMd((mPatientModelService->get_rMpr()) * prMd);
	mPrMd = prMd;
}

/**Use the mOriginalFileData structure to rebuild all internal data.
 * Useful when settings have changed or data is loaded.
 */
void ReconstructPreprocessor::updateFromOriginalFileData()
{
	// uncomment to test cropping of data before reconstructing
	this->cropInputData();
	mUnflippedMask = mInput.mColorFrameFilters.empty() ? vtkImageDataPtr() : mFileData.getMask();
	if (mInput.mFlipImages)
		this->flipProbeDefinitionLaterally();
	// Keep the cropped data, so that the position processing can be repeated with other time calibration
	mCroppedFileData = mFileData;

	this->processPositions(true);
}

/**
 * Time calibration, filtering and interpolation of the tracking positions, and calculation of the output volume.
 * Starts from the cropped input data, so it can be repeated with a changed time calibration.
 */
void ReconstructPreprocessor::processPositions(bool reportRemovedFrames)
{
	mFileData = mCroppedFileData;

	// Only use this if the time stamps have different formats
	// The function assumes that both lists of time stamps start at the same time,
	// and that is not completely correct.
	//this->calibrateTimeStamps();
	// Use the time calibration from the acquisition module
	//this->calibrateTimeStamps(0.0, 1.0);
	this->applyTimeCalibration();

	// Smooth tracking data before further processing
	// User preferences apply
	//this->positionThinning(); //Do thinning before filtering if enabled
	this->filterPositions();

	cx::USReconstructInputDataAlgorithm::transformTrackingPositionsTo_prMu(&mFileData);
	//mPos (in mPositions) is now prMu

	this->interpolatePositions(reportRemovedFrames);
	// mFrames: now mPos as prMu

	if (mFileData.mFrames.empty()) // if all positions are filtered out
	{
		mOutputVolumeParams = OutputVolumeParams();
		mPrMd = Transform3D::Identity();
	}
	else
	{
		this->findExtentAndOutputTransform();
	}
	//mPos in mFrames is now dMu
}

/**
 * Estimate the time lag between images and tracking data using the reconstruction algorithm (if it requests this),
 * and apply it if the algorithm asks for it.
 *
 * If the lag is applied, it replaces the user selections Extra Temporal Calib and Align timestamps, and all position
 * processing is redone (also the volume extent, as the lag changes the pose of each frame). This is done before the
 * algorithm starts, so any later image-based correction by the algorithm is done on top of the lagged tracking data.
 */
bool ReconstructPreprocessor::estimateAndApplyTimeLag(ReconstructionMethodService* algorithm)
{
	bool applied = false;
	if (algorithm && algorithm->isTimeLagEstimateRequested(mInput.mAlgoSettings))
	{
		TimeLagEstimate estimate = this->estimateTimeLag(algorithm);
		ReconstructCore::InputParams userInput = mInput;
		applied = estimate.valid && estimate.apply;
		if (applied)
		{
			mInput.mExtraTimeCalibration = estimate.lagMs;
			mInput.mAlignTimestamps = false;
			report(QString("Applying estimated time lag %1 ms to the tracking data. "
						   "The user selections 'Extra Temporal Calib' and 'Align timestamps' are not used.").arg(estimate.lagMs, 0, 'f', 1));
		}
		// Process the positions again with the lag or the user settings, as this also selects the frames used
		this->processPositions(applied);
		if (applied && mFileData.mFrames.empty())
		{
			reportWarning(QString("The estimated time lag %1 ms leaves no frames with tracking data. "
								  "Using the user selections 'Extra Temporal Calib' and 'Align timestamps' instead.").arg(estimate.lagMs, 0, 'f', 1));
			mInput = userInput;
			applied = false;
			this->processPositions(true);
		}
	}
	return applied;
}

/**
 * The estimate is made on data processed without any time calibration, so that it does not depend on the
 * user selections Extra Temporal Calib and Align timestamps. The user settings are restored afterwards, but the
 * positions must be processed again before they are used.
 * The grayscale frames are kept, so that the reconstruction does not load and convert them again.
 */
TimeLagEstimate ReconstructPreprocessor::estimateTimeLag(ReconstructionMethodService* algorithm)
{
	ReconstructCore::InputParams userInput = mInput;
	mInput.mExtraTimeCalibration = 0;
	mInput.mAlignTimestamps = false;
	this->processPositions(false);

	TimeLagEstimate retval;
	if (mFileData.mFrames.empty())
	{
		reportWarning("Cannot estimate the time lag: no frames have tracking data when no time calibration is used");
	}
	else
	{
		std::vector<bool> bmode(1, false);
		mFileData.mUsRaw->setKeepGrayscaleFrames(true);
		std::vector<ProcessedUSInputDataPtr> baseline = this->createProcessedInput(bmode);
		mFileData.mUsRaw->setKeepGrayscaleFrames(false);
		if (!baseline.empty())
		{
			retval = algorithm->estimateTimeLag(baseline[0], userInput.mAlgoSettings);
		}
	}

	mInput = userInput;
	return retval;
}

void ReconstructPreprocessor::initialize(ReconstructCore::InputParams input, USReconstructInputData fileData)
{
	mInput = input;
	mFileData = fileData;
	this->updateFromOriginalFileData();
}


} /* namespace cx */
