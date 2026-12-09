/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxDicomImageReader.h"

#include "cxVolumeHelpers.h"
#include <dcmtk/dcmdata/dcvrpn.h>
#include "cxLogger.h"

namespace cx
{

DicomImageReaderPtr DicomImageReader::createFromFile(QString filename)
{
	DicomImageReaderPtr retval(new DicomImageReader);
	if (retval->loadFile(filename))
		return retval;
	else
		return DicomImageReaderPtr();
}

DicomImageReader::DicomImageReader() :
	mDataset(NULL)
{
}

bool DicomImageReader::loadFile(QString filename)
{
	mFilename = filename;
	OFCondition status = mFileFormat.loadFile(filename.toLatin1().data());
	if( !status.good() )
	{
		return false;
	}

	mDataset = mFileFormat.getDataset();
	return true;
}

ctkDICOMItemPtr DicomImageReader::item() const
{
	return this->wrapInCTK(mDataset);
}

double DicomImageReader::getDouble(const DcmTagKey& tag, const unsigned long pos, const OFBool searchIntoSub) const
{
	double retval = 0;
	OFCondition condition;
	condition = mDataset->findAndGetFloat64(tag, retval, pos, searchIntoSub);
	if (!condition.good())
	{
		QString issue = QString("missing %1").arg(this->item()->TagDescription(tag));
		bool optional = (tag == DCM_WindowCenter) || (tag == DCM_WindowWidth);
		if (optional)
		{
			this->addNote(issue);
		}
		else
		{
			this->addWarning(issue);
		}
	}
	return retval;
}

void DicomImageReader::addWarning(QString issue) const
{
	if (!mWarnings.contains(issue))
	{
		mWarnings << issue;
	}
}

void DicomImageReader::addNote(QString issue) const
{
	if (!mNotes.contains(issue))
	{
		mNotes << issue;
	}
}

QStringList DicomImageReader::getWarnings() const
{
	return mWarnings;
}

QStringList DicomImageReader::getNotes() const
{
	return mNotes;
}

QString DicomImageReader::getFrameOfReferenceUid() const
{
	return this->item()->GetElementAsString(DCM_FrameOfReferenceUID);
}

DicomImageReader::WindowLevel DicomImageReader::getWindowLevel() const
{
	WindowLevel retval;
	retval.center = this->getDouble(DCM_WindowCenter, 0, OFTrue);
	retval.width = this->getDouble(DCM_WindowWidth, 0, OFTrue);
	return retval;
}

DicomImageInfo DicomImageReader::getDicomImageInfo() const
{
	DicomImageInfo retval;
	QString imageType = this->getOptionalString(DCM_ImageType);
	retval.imageType = imageType.isEmpty() ? QStringList() : imageType.split("\\");
	retval.bodyPart = this->getOptionalString(DCM_BodyPartExamined);
	retval.contrastAgent = this->getOptionalString(DCM_ContrastBolusAgent);
	retval.kernel = this->getOptionalString(DCM_ConvolutionKernel);
	retval.sliceThickness = this->getOptionalDouble(DCM_SliceThickness);
	retval.repetitionTime = this->getOptionalDouble(DCM_RepetitionTime);
	retval.echoTime = this->getOptionalDouble(DCM_EchoTime);
	retval.inversionTime = this->getOptionalDouble(DCM_InversionTime);
	retval.scanningSequence = this->getOptionalString(DCM_ScanningSequence);
	retval.radiopharmaceutical = this->getOptionalString(DCM_Radiopharmaceutical);
	return retval;
}

QString DicomImageReader::getOptionalString(const DcmTagKey& tag) const
{
	OFString value;
	OFCondition condition = mDataset->findAndGetOFStringArray(tag, value, OFTrue);
	return condition.good() ? QString(value.c_str()).trimmed() : QString();
}

double DicomImageReader::getOptionalDouble(const DcmTagKey& tag) const
{
	double retval = 0;
	OFCondition condition = mDataset->findAndGetFloat64(tag, retval, 0, OFTrue);
	return condition.good() ? retval : 0;
}

bool DicomImageReader::isLocalizerImage() const
{
	//DICOM standard PS3.3 section C.7.6.1.1.2 Image Type
	//http://dicom.nema.org/medical/dicom/current/output/html/part03.html#sect_C.7.6.1.1.2
	bool retval = false;

	OFCondition condition;
	OFString value;
	condition = mDataset->findAndGetOFString(DCM_ImageType, value, 2, OFTrue);
	if (condition.good())
	{
		QString imageSpesialization(value.c_str());
		if (imageSpesialization.compare("LOCALIZER", Qt::CaseSensitive) == 0)
			retval = true;
	}
	return retval;
}

int DicomImageReader::getNumberOfFrames() const
{
	int numberOfFrames = this->item()->GetElementAsInteger(DCM_NumberOfFrames);
	if (numberOfFrames==0)
	{
		unsigned short rows = 0;
		unsigned short columns = 0;
		mDataset->findAndGetUint16(DCM_Rows, rows, 0, OFTrue);
		mDataset->findAndGetUint16(DCM_Columns, columns, 0, OFTrue);
		if (rows*columns > 0)
			numberOfFrames = 1; // seems like we have a 2D image
	}
	return numberOfFrames;
}

Transform3D DicomImageReader::getImageTransformPatient() const
{
	Vector3D pos;
	Vector3D e_x;
	Vector3D e_y;

	for (int i=0; i<3; ++i)
	{
		e_x[i] = this->getDouble(DCM_ImageOrientationPatient, i, OFTrue);
		e_y[i] = this->getDouble(DCM_ImageOrientationPatient, i+3, OFTrue);
		pos[i] = this->getDouble(DCM_ImagePositionPatient, i, OFTrue);
	}

	Vector3D zero_vec(0,0,0);
	if( similar(e_x,zero_vec) && similar(e_y,zero_vec)) // Zero matrix
	{
		this->addWarning("missing image orientation, identity orientation used");
		e_x[0]=1;
		e_y[1]=1;
	}

	Transform3D retval = cx::createTransformIJC(e_x, e_y, pos);
	return retval;
}
ctkDICOMItemPtr DicomImageReader::wrapInCTK(DcmItem* item) const
{
	if (!item)
		return ctkDICOMItemPtr();
	ctkDICOMItemPtr retval(new ctkDICOMItem);
	retval->InitializeFromItem(item);
	return retval;
}

vtkImageDataPtr DicomImageReader::createVtkImageData()
{
	DicomImage dicomImage(mFilename.toLatin1().data()); //, CIF_MayDetachPixelData );
	const DiPixel *pixels = dicomImage.getInterData();
	if (!pixels)
	{
		this->addNote("no pixel data");
		return vtkImageDataPtr();
	}

	vtkImageDataPtr data = vtkImageDataPtr::New();

	data->SetSpacing(this->getSpacing().data());

	Eigen::Array3i dim = this->getDim(dicomImage);
	data->SetExtent(0, dim[0]-1, 0, dim[1]-1, 0, dim[2]-1);

	int samplesPerPixel = pixels->getPlanes();
	int scalarSize = dim.prod() * samplesPerPixel;
	int pixelDepth = dicomImage.getDepth();

	switch (pixels->getRepresentation())
	{
	case EPR_Uint8:
		data->AllocateScalars(VTK_UNSIGNED_CHAR, samplesPerPixel);
		break;
	case EPR_Uint16:
		data->AllocateScalars(VTK_UNSIGNED_SHORT, samplesPerPixel);
		break;
	case EPR_Uint32:
		data->AllocateScalars(VTK_UNSIGNED_INT, samplesPerPixel);
		break;
	case EPR_Sint8:
		data->AllocateScalars(VTK_CHAR, samplesPerPixel);
		break;
	case EPR_Sint16:
		data->AllocateScalars(VTK_SHORT, samplesPerPixel);
		break;
	case EPR_Sint32:
		data->AllocateScalars(VTK_INT, samplesPerPixel);
		break;
	default:
		this->addWarning(QString("unknown pixel format %1").arg(pixels->getRepresentation()));
		return vtkImageDataPtr();
		break;
	}

	int bytesPerPixel = data->GetScalarSize() * samplesPerPixel;

	if (pixels->getCount()!=scalarSize)
	{
		this->addWarning(QString("pixel count %1 does not match image size %2").arg(pixels->getCount()).arg(scalarSize));
		return vtkImageDataPtr();//Prevent seg.fault. in memcopy line below
	}
	memcpy(data->GetScalarPointer(), pixels->getData(), pixels->getCount()*bytesPerPixel);
	setDeepModified(data);
	return data;
}

Eigen::Array3d DicomImageReader::getSpacing() const
{
	Eigen::Array3d spacing;
	spacing[0] = this->getDouble(DCM_PixelSpacing, 0, OFTrue);
	spacing[1] = this->getDouble(DCM_PixelSpacing, 1, OFTrue);
	spacing[2] = 0;

	if(this->isMultiFrameImage())
	{
		double sliceSpacing = this->getSliceSpacing();
		if(similar(sliceSpacing, 0))
			this->addWarning("cannot find the slice spacing, spacing set to 0");
		else
			spacing[2] = sliceSpacing;
	}

	return spacing;
}

bool DicomImageReader::isMultiFrameImage() const
{
	//For now, just use number of z positions as indicator
	QVector<double> zPos = this->getPositions(2);
	if(zPos.size() < 2)
		return false;
	return true;
}

double DicomImageReader::distanceBetweenFrames(const QVector<double>& xPos, const QVector<double>& yPos, const QVector<double>& zPos, int frameIndex)
{
	double retval = 0;
	bool valid = (frameIndex >= 1) && (frameIndex < zPos.size()) && (xPos.size() == zPos.size()) && (yPos.size() == zPos.size());
	if (valid)
	{
		retval = std::sqrt( pow(xPos[frameIndex] - xPos[frameIndex-1],2)
				+ pow(yPos[frameIndex] - yPos[frameIndex-1],2)  + pow(zPos[frameIndex] - zPos[frameIndex-1],2) );
	}
	return retval;
}

double DicomImageReader::getSliceSpacing() const
{
	QVector<double> xPos = this->getPositions(0);
	QVector<double> yPos = this->getPositions(1);
	QVector<double> zPos = this->getPositions(2);

	double retval = 0;
	if (zPos.size() >= 2)
	{
		retval = distanceBetweenFrames(xPos, yPos, zPos, 1);
		double tolerance = retval/10000;
		for(int i = 2; i < zPos.size(); ++i)
		{
			double dist = distanceBetweenFrames(xPos, yPos, zPos, i);
			if(!similar(dist, retval,tolerance))
			{
				this->addWarning(QString("uneven frame spacing, %1 mm used").arg(retval));
			}
		}
	}
	return retval;
}

QVector<double> DicomImageReader::getPositions(int cIndex) const
{
	QVector<double> retval;
	DcmStack cleanStack;
	DcmElement* stackElement;
	OFCondition condition;
	int i = 0;
	do
	{
		do
			condition = mDataset->nextObject(cleanStack, OFTrue);
		while(condition.good() && cleanStack.top()->getTag() != DCM_ImagePositionPatient);

		++i;
		if(condition.good())
		{
			stackElement = dynamic_cast<DcmElement*>(cleanStack.top());
			double val;
			condition = stackElement->getFloat64(val, cIndex);
			if(condition.bad())
			{
				this->addWarning(QString("cannot read the position of frame %1").arg(i));
				return retval;
			}
			retval << val;
		}
	}
	while(condition.good());
	return retval;
}

Eigen::Array3i DicomImageReader::getDim(const DicomImage& dicomImage) const
{
	Eigen::Array3i dim;
	dim[0] = dicomImage.getWidth();
	dim[1] = dicomImage.getHeight();
	dim[2] = dicomImage.getFrameCount();
	return dim;
}

QString DicomImageReader::getPatientName() const
{
	QString rawName = this->item()->GetElementAsString(DCM_PatientName);
	return this->formatPatientName(rawName);
}

QString DicomImageReader::formatPatientName(QString rawName) const
{
	// ripped from ctkDICOMModel

	OFString dicomName = rawName.toStdString().c_str();
	OFString formattedName;
	OFString lastName, firstName, middleName, namePrefix, nameSuffix;
	OFCondition l_error = DcmPersonName::getNameComponentsFromString(dicomName,
																	 lastName, firstName, middleName, namePrefix, nameSuffix);
	if (l_error.good())
	{
		formattedName.clear();
		/* concatenate name components per this convention
   * Last, First Middle, Suffix (Prefix)
   * */
		if (!lastName.empty())
		{
			formattedName += lastName;
			if ( !(firstName.empty() && middleName.empty()) )
			{
				formattedName += ",";
			}
		}
		if (!firstName.empty())
		{
			formattedName += " ";
			formattedName += firstName;
		}
		if (!middleName.empty())
		{
			formattedName += " ";
			formattedName += middleName;
		}
		if (!nameSuffix.empty())
		{
			formattedName += ", ";
			formattedName += nameSuffix;
		}
		if (!namePrefix.empty())
		{
			formattedName += " (";
			formattedName += namePrefix;
			formattedName += ")";
		}
	}
	return QString(formattedName.c_str());
}


} // namespace cx

