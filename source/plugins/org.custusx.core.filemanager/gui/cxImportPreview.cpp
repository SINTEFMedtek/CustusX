/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "cxImportPreview.h"

#include <algorithm>
#include <vtkImageData.h>
#include <QLabel>
#include <QPixmap>
#include "cxImage.h"

namespace cx
{

QImage ImportPreview::createMiddleSlice(vtkImageDataPtr image, double windowWidth, double windowLevel, int maxSize)
{
	QImage retval;
	int dims[3] = {0, 0, 0};
	if (image)
	{
		image->GetDimensions(dims);
	}
	if ((dims[0] > 0) && (dims[1] > 0) && (dims[2] > 0) && (maxSize > 0))
	{
		int* extent = image->GetExtent();
		int slice = extent[4] + dims[2]/2;
		if (windowWidth <= 0)
		{
			double range[2];
			getSliceRange(image, slice, range);
			windowWidth = std::max(range[1] - range[0], 1.0);
			windowLevel = (range[0] + range[1]) / 2;
		}

		double scale = std::min(1.0, double(maxSize) / double(std::max(dims[0], dims[1])));
		int width = std::max(1, int(dims[0] * scale));
		int height = std::max(1, int(dims[1] * scale));
		retval = QImage(width, height, QImage::Format_Grayscale8);
		for (int y = 0; y < height; ++y)
		{
			uchar* line = retval.scanLine(y);
			int j = extent[2] + (y * dims[1]) / height;
			for (int x = 0; x < width; ++x)
			{
				int i = extent[0] + (x * dims[0]) / width;
				line[x] = toGray(getValue(image, i, j, slice), windowWidth, windowLevel);
			}
		}
	}
	return retval;
}

void ImportPreview::showPreview(QLabel* label, DataPtr data)
{
	ImagePtr image = std::dynamic_pointer_cast<Image>(data);
	if (image)
	{
		int maxSize = 256;
		QImage preview = createMiddleSlice(image->getBaseVtkImageData(), image->getInitialWindowWidth(), image->getInitialWindowLevel(), maxSize);
		label->setPixmap(QPixmap::fromImage(preview));
	}
	else
	{
		label->clear();
	}
}

void ImportPreview::getSliceRange(vtkImageDataPtr image, int slice, double* range)
{
	int* extent = image->GetExtent();
	range[0] = getValue(image, extent[0], extent[2], slice);
	range[1] = range[0];
	for (int j = extent[2]; j <= extent[3]; ++j)
	{
		for (int i = extent[0]; i <= extent[1]; ++i)
		{
			double value = getValue(image, i, j, slice);
			range[0] = std::min(range[0], value);
			range[1] = std::max(range[1], value);
		}
	}
}

double ImportPreview::getValue(vtkImageDataPtr image, int i, int j, int k)
{
	double retval = image->GetScalarComponentAsDouble(i, j, k, 0);
	if (image->GetNumberOfScalarComponents() >= 3)
	{
		retval = (retval + image->GetScalarComponentAsDouble(i, j, k, 1) + image->GetScalarComponentAsDouble(i, j, k, 2)) / 3;
	}
	return retval;
}

unsigned char ImportPreview::toGray(double value, double windowWidth, double windowLevel)
{
	double normalized = (value - (windowLevel - windowWidth/2)) / windowWidth;
	normalized = std::min(1.0, std::max(0.0, normalized));
	return static_cast<unsigned char>(normalized * 255 + 0.5);
}

} // namespace cx
