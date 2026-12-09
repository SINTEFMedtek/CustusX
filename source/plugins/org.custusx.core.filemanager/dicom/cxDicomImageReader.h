/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#ifndef CXDICOMIMAGEREADER_H
#define CXDICOMIMAGEREADER_H

#include "org_custusx_core_filemanager_Export.h"
#include <memory>
#include <QStringList>
#include <QVector>

#include "ctkDICOMDatabase.h"
#include "cxTypeConversions.h"
#include "cxTime.h"
#include "vtkImageData.h"
#include "cxRegistrationTransform.h"
#include "cxDicomImageInfo.h"
#include <vtkImageAppend.h>


#include "ctkDICOMItem.h"
#include <dcmtk/dcmdata/dcfilefo.h> // DcmFileFormat
#include <dcmtk/dcmdata/dcdeftag.h> // defines all dcm tags
#include <dcmtk/dcmimgle/dcmimage.h>
#include <string.h>
#include "cxForwardDeclarations.h"

typedef std::shared_ptr<class ctkDICOMItem> ctkDICOMItemPtr;

namespace cx
{
typedef std::shared_ptr<class DicomImageReader> DicomImageReaderPtr;

/** Utility for reading dicom images
 *
 *
 * \ingroup org.custusx.dicom
 * \date 2014-05-13
 * \author christiana
 */
class org_custusx_core_filemanager_EXPORT DicomImageReader
{
public:
	struct WindowLevel
	{
		double center;
		double width;
	};

public:
	static DicomImageReaderPtr createFromFile(QString filename);
	Transform3D getImageTransformPatient() const;
	vtkImageDataPtr createVtkImageData();
	ctkDICOMItemPtr item() const;
	WindowLevel getWindowLevel() const;
	int getNumberOfFrames() const;
	QString getPatientName() const;
	bool isLocalizerImage() const;
	QString getFrameOfReferenceUid() const;
	DicomImageInfo getDicomImageInfo() const; ///< Fields that don't identify the patient
	QStringList getWarnings() const; ///< problems that may give a wrong image
	QStringList getNotes() const; ///< harmless problems, like a missing window level
	static double distanceBetweenFrames(const QVector<double>& xPos, const QVector<double>& yPos, const QVector<double>& zPos, int frameIndex);

private:
	DcmFileFormat mFileFormat;
	DcmDataset *mDataset;
	QString mFilename;
	mutable QStringList mWarnings;
	mutable QStringList mNotes;

	DicomImageReader();
	bool loadFile(QString filename);
	Eigen::Array3d getSpacing() const;
	Eigen::Array3i getDim(const DicomImage& dicomImage) const;
	void addWarning(QString issue) const;
	void addNote(QString issue) const;
	double getDouble(const DcmTagKey& tag, const unsigned long pos=0, const OFBool searchIntoSub = OFFalse) const;
	QString getOptionalString(const DcmTagKey& tag) const; ///< All values, separated by backslashes. Empty if missing, without a warning
	double getOptionalDouble(const DcmTagKey& tag) const; ///< 0 if missing, without a warning
	QString formatPatientName(QString rawName) const;

	ctkDICOMItemPtr wrapInCTK(DcmItem* item) const;
	double getSliceSpacing() const;
	QVector<double> getPositions(int cIndex) const;
	bool isMultiFrameImage() const;
};


} // namespace cx


#endif // CXDICOMIMAGEREADER_H
