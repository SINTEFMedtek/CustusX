/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxDicomConverter.h"
#include "ctkDICOMDatabase.h"
#include "cxTypeConversions.h"
#include "cxTime.h"
#include "vtkImageData.h"
#include "cxRegistrationTransform.h"
#include <vtkImageAppend.h>
#include <vtkImageCast.h>
#include "cxReporter.h"

#include "cxLogger.h"
#include "ctkDICOMItem.h"
#include <dcmtk/dcmdata/dcfilefo.h> // DcmFileFormat
#include <dcmtk/dcmdata/dcdeftag.h> // defines all dcm tags
#include <dcmtk/dcmimgle/dcmimage.h>
#include <string.h>

#include "cxDicomImageReader.h"
#include "cxCustomMetaImage.h"

typedef vtkSmartPointer<vtkImageAppend> vtkImageAppendPtr;

namespace cx
{

namespace
{
QString noImagesReason()
{
	return "no readable images";
}
}


DicomConverter::DicomConverter() :
	mDatabase(NULL),
	mSkippedSeriesCount(0),
	mLocalizerCount(0)
{
}

DicomConverter::~DicomConverter()
{
}

void DicomConverter::setDicomDatabase(ctkDICOMDatabase* database)
{
	mDatabase = database;
}

void DicomConverter::setFileCallback(std::function<void()> callback)
{
	mFileCallback = callback;
}

int DicomConverter::getSkippedSeriesCount() const
{
	return mSkippedSeriesCount;
}

DicomConverter::SummaryLevel DicomConverter::getSummaryLevel(bool imported, QString failureReason, bool hasWarnings)
{
	SummaryLevel retval = slWARNING;
	if (imported && !hasWarnings)
	{
		retval = slNONE;
	}
	else if (!imported && !hasWarnings && (failureReason == noImagesReason()))
	{
		retval = slSKIPPED;
	}
	return retval;
}

QString DicomConverter::generateUid(DicomImageReaderPtr reader)
{
	QString seriesDescription = reader->item()->GetElementAsString(DCM_SeriesDescription);
	QString seriesNumber = reader->item()->GetElementAsString(DCM_SeriesNumber);

	// uid: uid _ <timestamp>
	// name: find something from series
	QString currentTimestamp = QDateTime::currentDateTime().toString(timestampSecondsFormat());
	QString uid = QString("%1_%2_%3").arg(seriesDescription).arg(seriesNumber).arg(currentTimestamp);
	uid = this->convertToValidName(uid);
	return uid;
}

QString DicomConverter::convertToValidName(QString text) const
{
	QStringList illegal;
	illegal << "\\s" << "\\." << ":" << ";" << "\\<" << "\\>" << "\\*"
			<< "\\^" << "," << "\\%";
	QRegExp regexp(QString("(%1)").arg(illegal.join("|")));
	text = text.replace(regexp, "_");
	return text;
}

QString DicomConverter::generateName(DicomImageReaderPtr reader)
{
	QString seriesDescription = reader->item()->GetElementAsString(DCM_SeriesDescription);//TODO Use DCM_CodeMeaning if DCM_SeriesDescription is missing?

	if (seriesDescription.isEmpty())
	{
		//Modified code from ctkDICOMItem::GetElementAsString, searcing sub parameters as well
		OFString s;
		if ( reader->item()->CheckCondition( reader->item()->findAndGetOFString(DCM_CodeMeaning, s, 0, OFTrue) ) )
			seriesDescription = reader->item()->Decode( DCM_CodeMeaning, s );
	}
	QString name = convertToValidName(seriesDescription);
	return name;
}

QString DicomConverter::getSeriesNumber(DicomImageReaderPtr reader)
{
	QString seriesNumber = reader->item()->GetElementAsString(DCM_SeriesNumber);
	return seriesNumber;
}

ImagePtr DicomConverter::createCxImageFromDicomFile(QString filename, bool ignoreLocalizerImages)
{
	DicomImageReaderPtr reader = DicomImageReader::createFromFile(filename);
	if (!reader)
	{
		this->countIssue(mWarningCounts, "file could not be read");
		return ImagePtr();
	}

	if (mSeriesLabel.isEmpty())
	{
		mSeriesLabel = QString("DICOM series %1 \"%2\"").arg(this->getSeriesNumber(reader)).arg(this->generateName(reader));
	}

	if(ignoreLocalizerImages && reader->isLocalizerImage())
	{
		++mLocalizerCount;
		return ImagePtr();
	}

	if (reader->getNumberOfFrames()==0)
	{
		this->countIssue(mNoteCounts, "no image frames, file skipped");
		return ImagePtr();
	}

	QString uid = this->generateUid(reader);
	QString name = this->generateName(reader);
	cx::ImagePtr image = cx::Image::create(uid, name);
	image->setDicomSeriesNumber(this->getSeriesNumber(reader));
	image->setDicomFrameOfReferenceUid(reader->getFrameOfReferenceUid());

	vtkImageDataPtr imageData = reader->createVtkImageData();
	if (!imageData)
	{
		this->countIssues(mWarningCounts, reader->getWarnings());
		this->countIssues(mNoteCounts, reader->getNotes());
		return ImagePtr();
	}
	image->setVtkImageData(imageData);

	QString modalityString = reader->item()->GetElementAsString(DCM_Modality);
	image->setModality(convertToModality(modalityString));

	DicomImageInfo info = reader->getDicomImageInfo();
	image->setDicomImageInfo(info);
	image->setImageType(DicomConverter::getImageSubtype(image->getModality(), info));

	DicomImageReader::WindowLevel windowLevel = reader->getWindowLevel();
	image->setInitialWindowLevel(windowLevel.width, windowLevel.center);

	Transform3D M = reader->getImageTransformPatient();
	image->get_rMd_History()->setRegistration(M);

	this->countIssues(mWarningCounts, reader->getWarnings());
	this->countIssues(mNoteCounts, reader->getNotes());
	return image;
}

IMAGE_SUBTYPE DicomConverter::getImageSubtype(IMAGE_MODALITY modality, DicomImageInfo info)
{
	IMAGE_SUBTYPE retval = istEMPTY;
	if (modality == imPET)
	{
		retval = istPET;
	}
	else if (modality == imMR)
	{
		retval = info.guessMRSubtype();
	}
	return retval;
}

void DicomConverter::countIssue(std::map<QString, int>& counts, QString issue)
{
	counts[issue] += 1;
}

void DicomConverter::countIssues(std::map<QString, int>& counts, QStringList issues)
{
	for (const QString& issue : issues)
	{
		this->countIssue(counts, issue);
	}
}

QString DicomConverter::formatIssues(const std::map<QString, int>& counts)
{
	QStringList parts;
	for (std::map<QString, int>::const_iterator iter = counts.begin(); iter != counts.end(); ++iter)
	{
		parts << QString("%1 (%2 files)").arg(iter->first).arg(iter->second);
	}
	return parts.join(", ");
}

QString DicomConverter::formatSeriesSummary(QString label, bool imported, QString failureReason, int localizerCount,
											std::map<QString, int> warningCounts, std::map<QString, int> noteCounts)
{
	QStringList parts;
	if (!imported)
	{
		parts << QString("not imported: %1").arg(failureReason);
	}
	if (localizerCount > 0)
	{
		parts << QString("%1 localizer images ignored").arg(localizerCount);
	}
	if (!warningCounts.empty())
	{
		parts << formatIssues(warningCounts);
	}
	if (!noteCounts.empty())
	{
		parts << formatIssues(noteCounts);
	}
	QString retval = label;
	if (!parts.empty())
	{
		retval += ": " + parts.join("; ");
	}
	return retval;
}

void DicomConverter::reportSeriesSummary(bool imported)
{
	QString label = mSeriesLabel.isEmpty() ? QString("DICOM series") : mSeriesLabel;
	SummaryLevel level = getSummaryLevel(imported, mFailureReason, !mWarningCounts.empty());
	if (level == slWARNING)
	{
		reportWarning(formatSeriesSummary(label, imported, mFailureReason, mLocalizerCount, mWarningCounts, mNoteCounts));
	}
	else if (level == slSKIPPED)
	{
		++mSkippedSeriesCount;
	}
}

void DicomConverter::resetSeriesSummary()
{
	mSeriesLabel = "";
	mFailureReason = "";
	mLocalizerCount = 0;
	mWarningCounts.clear();
	mNoteCounts.clear();
}

std::vector<ImagePtr> DicomConverter::createImages(QStringList files)
{
	std::vector<ImagePtr> retval;
	for (int i=0; i<files.size(); ++i)
	{
		bool ignoreSpesialImages = true;
		ImagePtr image = this->createCxImageFromDicomFile(files[i], ignoreSpesialImages);
		if (image)
			retval.push_back(image);
		if (mFileCallback)
		{
			mFileCallback();
		}
	}
	return retval;
}

std::map<double, ImagePtr> DicomConverter::sortImagesAlongDirection(std::vector<ImagePtr> images, Vector3D  e_sort)
{
	std::map<double, ImagePtr> sorted;
	for (unsigned i=0; i<images.size(); ++i)
	{
		Vector3D pos = images[i]->get_rMd().coord(Vector3D(0,0,0));
		double dist = dot(pos, e_sort);

		sorted[dist] = images[i];
	}
	return sorted;
}

bool DicomConverter::slicesFormRegularGrid(std::map<double, ImagePtr> sorted, Vector3D e_sort)
{
	std::vector<Vector3D> positions;
	std::vector<double> distances;
	for (std::map<double, ImagePtr>::iterator iter=sorted.begin(); iter!=sorted.end(); ++iter)
	{
		ImagePtr current = iter->second;

		Vector3D pos = current->get_rMd().coord(Vector3D(0,0,0));
		positions.push_back(pos);

		if (positions.size()>=2)
		{
			Vector3D p0 = positions[positions.size()-2];
			Vector3D p1 = positions[positions.size()-1];
			double dist = dot(p1-p0, e_sort);
			distances.push_back(dist);

			Vector3D tilt = cross(p1-p0, e_sort);
			double sliceGantryTiltTolerance = 0.01;
			if (!similar(tilt.length(), 0.0, sliceGantryTiltTolerance))
			{
				mFailureReason = QString("gantry tilt %1").arg(tilt.length());
				return false;
			}
		}

		if (distances.size()>=2)
		{
			double d0 = distances[distances.size()-2];
			double d1 = distances[distances.size()-1];
			double sliceSpacingTolerance = 0.01;
			if (!similar(d0, d1, sliceSpacingTolerance))
			{
				mFailureReason = QString("uneven slice spacing, %1 mm and %2 mm").arg(d0).arg(d1);
				return false;
			}
		}
	}

	return true;
}

double DicomConverter::getMeanSliceDistance(std::map<double, ImagePtr> sorted) const
{
	if (sorted.size()==0)
		return 0;

	// check for multislice image
	vtkImageDataPtr first = sorted.begin()->second->getBaseVtkImageData();
	if (first->GetDimensions()[2]>1)
		return first->GetSpacing()[2];

	if (sorted.size()<2)
		return 0;

	// use average of all slices
	double zValueLastImage = sorted.rbegin()->first;
	double zValueFirstImage = sorted.begin()->first;
	unsigned long numHolesBetweenImages = sorted.size() - 1;
	return (zValueLastImage-zValueFirstImage)/numHolesBetweenImages;
}

ImagePtr DicomConverter::mergeSlices(std::map<double, ImagePtr> sorted) const
{
	vtkImageAppendPtr appender = vtkImageAppendPtr::New();
	appender->SetAppendAxis(2);

	ImagePtr retval = sorted.begin()->second;

	int i = 0;

	for (std::map<double, ImagePtr>::iterator iter=sorted.begin(); iter!=sorted.end(); ++iter)
	{
		ImagePtr current = iter->second;

		// Set window width and level to the values of the middle frame
		if (i == sorted.size() / 2)
			retval->setInitialWindowLevel(current->getInitialWindowWidth(), current->getInitialWindowLevel());
		++i;

		//Convert all slices to same format
		vtkImageCastPtr imageCast = vtkImageCastPtr::New();
		imageCast->SetInputData(current->getBaseVtkImageData());
		imageCast->SetOutputScalarTypeToShort();
		imageCast->Update();

		appender->AddInputData(imageCast->GetOutput());
	}
	appender->Update();

	vtkImageDataPtr wholeImage = appender->GetOutput();
	Eigen::Array3d spacing(wholeImage->GetSpacing());
	spacing[2] = this->getMeanSliceDistance(sorted);
	wholeImage->SetSpacing(spacing.data());

	retval->setVtkImageData(wholeImage);

	return retval;
}

ImagePtr DicomConverter::convertToImage(QString series)
{
	this->resetSeriesSummary();
	QStringList files = mDatabase->filesForSeries(series);
	std::vector<ImagePtr> images = this->createImages(files);

	ImagePtr retval;
	if (images.empty())
	{
		mFailureReason = noImagesReason();
	}
	else if (images.size()==1)
	{
		retval = images.front();
	}
	else
	{
		Vector3D e_sort = images.front()->get_rMd().vector(Vector3D(0,0,1));
		std::map<double, ImagePtr> sorted = this->sortImagesAlongDirection(images, e_sort);
		if (this->slicesFormRegularGrid(sorted, e_sort))
		{
			retval = this->mergeSlices(sorted);
		}
	}

	this->reportSeriesSummary(retval != ImagePtr());
	return retval;
}

} /* namespace cx */
