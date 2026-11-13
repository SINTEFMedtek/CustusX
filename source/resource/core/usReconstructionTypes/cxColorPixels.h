/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#ifndef CXCOLORPIXELS_H
#define CXCOLORPIXELS_H

#include "cxResourceExport.h"
#include "vtkForwardDeclarations.h"

namespace cx
{

const double cDefaultMinColorDifference = 0.12; ///< About 30 of 255: above the tint of the gray values seen, e.g. 10% more blue or a blue offset of 20

/** True for a colored (e.g. Doppler) pixel: its channels differ by more than minDifference (0-1) of the 0-255 range.
 *  Ultrasound gray values can have a tint, which this leaves out.
 * \ingroup cx_resource_usreconstructiontypes
 */
cxResource_EXPORT bool isColorPixel(int r, int g, int b, double minDifference = cDefaultMinColorDifference);

/** The share (0-1) of colored pixels in an unsigned char RGB or RGBA frame, 0 for other frames. */
cxResource_EXPORT double getColorPixelShare(vtkImageDataPtr frame, double minDifference = cDefaultMinColorDifference);

/** True if an unsigned char RGB or RGBA frame has colored pixels, e.g. Doppler. Samples the pixels, and stops when enough are found. */
cxResource_EXPORT bool hasColorPixels(vtkImageDataPtr frame, double minDifference = cDefaultMinColorDifference, vtkImageDataPtr mask = vtkImageDataPtr()); ///< Only pixels inside the mask (nonzero) are checked, if it has the size of the frame

} // namespace cx

#endif // CXCOLORPIXELS_H
