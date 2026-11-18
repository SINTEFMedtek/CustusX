/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#ifndef CXIMPORTPREVIEW_H
#define CXIMPORTPREVIEW_H

#include "org_custusx_core_filemanager_Export.h"
#include <QImage>
#include "vtkForwardDeclarations.h"

namespace cx
{

/**
 * Fast grayscale preview of the middle slice of a volume, used when choosing series to import.
 *
 * \ingroup org_custusx_core_filemanager
 */
class org_custusx_core_filemanager_EXPORT ImportPreview
{
public:
	static QImage createMiddleSlice(vtkImageDataPtr image, double windowWidth, double windowLevel, int maxSize);

private:
	static void getSliceRange(vtkImageDataPtr image, int slice, double* range);
	static double getValue(vtkImageDataPtr image, int i, int j, int k); ///< Mean of the color components for RGB images
	static unsigned char toGray(double value, double windowWidth, double windowLevel);
};

} // namespace cx

#endif // CXIMPORTPREVIEW_H
