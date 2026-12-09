/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#ifndef CXDICOMIMAGEINFO_H
#define CXDICOMIMAGEINFO_H

#include "cxResourceExport.h"
#include <QStringList>
#include "cxDefinitions.h"
class QDomNode;

namespace cx
{

/**
 * How a DICOM series was acquired, from DICOM fields that don't identify the patient.
 * Used to recommend series for import, and saved with the patient.
 *
 * \ingroup cx_resource_core_data
 */
struct cxResource_EXPORT DicomImageInfo
{
	QStringList imageType; ///< DICOM Image Type values, like ORIGINAL, PRIMARY, AXIAL
	QString bodyPart;
	QString contrastAgent;
	QString kernel; ///< CT reconstruction kernel
	double sliceThickness = 0; ///< mm
	double repetitionTime = 0; ///< ms
	double echoTime = 0; ///< ms
	double inversionTime = 0; ///< ms
	QString scanningSequence; ///< MR, like SE, GR, IR
	QString radiopharmaceutical;

	bool isEmpty() const;
	bool isDerived() const; ///< Not an original acquisition: derived, secondary, MIP, projection or reformatted
	bool isLocalizer() const;
	bool hasContrast() const;
	bool hasSharpKernel() const; ///< A lung or bone kernel, best for airways
	bool isChest() const;
	bool isAbdomen() const;
	IMAGE_SUBTYPE guessMRSubtype() const; ///< T1, T2 or FLAIR from the timing, else istEMPTY
	QString getSummary() const; ///< Short text for the import list

	void addXml(QDomNode& parentNode) const;
	void parseXml(QDomNode& parentNode);
};

} // namespace cx

#endif // CXDICOMIMAGEINFO_H
