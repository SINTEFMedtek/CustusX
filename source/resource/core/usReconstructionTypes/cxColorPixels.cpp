/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "cxColorPixels.h"

#include <algorithm>
#include <vtkImageData.h>

namespace cx
{

namespace
{
const double kMinColorShare = 0.001;
const vtkIdType kSampleStep = 7;

bool isRgb(vtkImageDataPtr frame)
{
	return frame && frame->GetScalarType() == VTK_UNSIGNED_CHAR && frame->GetNumberOfScalarComponents() >= 3;
}

bool isMaskOf(vtkImageDataPtr mask, vtkImageDataPtr frame)
{
	return mask && mask->GetScalarType() == VTK_UNSIGNED_CHAR && mask->GetNumberOfPoints() == frame->GetNumberOfPoints();
}

/** Every step'th pixel inside the mask, or all of them without a mask. */
vtkIdType countSamples(vtkImageDataPtr frame, vtkImageDataPtr mask, vtkIdType step)
{
	vtkIdType size = frame->GetNumberOfPoints();
	const unsigned char* inside = mask ? static_cast<const unsigned char*>(mask->GetScalarPointer()) : nullptr;
	int maskComponents = mask ? mask->GetNumberOfScalarComponents() : 0;
	vtkIdType retval = 0;
	for (vtkIdType i = 0; i < size; i += step)
	{
		retval += !inside || inside[i*maskComponents] ? 1 : 0;
	}
	return retval;
}

/** The number of colored pixels in every step'th pixel inside the mask (if any), counting up to at most limit. */
vtkIdType countColorPixels(vtkImageDataPtr frame, vtkImageDataPtr mask, double minDifference, vtkIdType step, vtkIdType limit)
{
	int components = frame->GetNumberOfScalarComponents();
	vtkIdType size = frame->GetNumberOfPoints();
	const unsigned char* pixels = static_cast<const unsigned char*>(frame->GetScalarPointer());
	const unsigned char* inside = mask ? static_cast<const unsigned char*>(mask->GetScalarPointer()) : nullptr;
	int maskComponents = mask ? mask->GetNumberOfScalarComponents() : 0;
	vtkIdType retval = 0;
	for (vtkIdType i = 0; i < size && retval < limit; i += step)
	{
		const unsigned char* pixel = pixels + i*components;
		bool counted = !inside || inside[i*maskComponents];
		retval += counted && isColorPixel(pixel[0], pixel[1], pixel[2], minDifference) ? 1 : 0;
	}
	return retval;
}
}

bool isColorPixel(int r, int g, int b, double minDifference)
{
	return std::max(std::max(r, g), b) - std::min(std::min(r, g), b) > minDifference*255;
}

double getColorPixelShare(vtkImageDataPtr frame, double minDifference)
{
	vtkIdType size = isRgb(frame) ? frame->GetNumberOfPoints() : 0;
	vtkIdType colored = size > 0 ? countColorPixels(frame, vtkImageDataPtr(), minDifference, 1, size) : 0;
	return size > 0 ? double(colored) / double(size) : 0;
}

bool hasColorPixels(vtkImageDataPtr frame, double minDifference, vtkImageDataPtr mask)
{
	vtkImageDataPtr used = isRgb(frame) && isMaskOf(mask, frame) ? mask : vtkImageDataPtr();
	vtkIdType samples = isRgb(frame) ? countSamples(frame, used, kSampleStep) : 0;
	vtkIdType needed = vtkIdType(kMinColorShare*samples) + 1;
	return samples > 0 && countColorPixels(frame, used, minDifference, kSampleStep, needed) >= needed;
}

} // namespace cx
