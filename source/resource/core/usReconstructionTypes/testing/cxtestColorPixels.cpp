/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "catch.hpp"

#include <cstring>
#include <vector>
#include <vtkImageData.h>
#include "cxColorPixels.h"

namespace
{
vtkImageDataPtr createFrame(int width, int components, std::vector<unsigned char> pixels)
{
	vtkImageDataPtr retval = vtkImageDataPtr::New();
	retval->SetDimensions(width, 1, 1);
	retval->AllocateScalars(VTK_UNSIGNED_CHAR, components);
	std::memcpy(retval->GetScalarPointer(), pixels.data(), pixels.size());
	return retval;
}
}

TEST_CASE("ColorPixels: Doppler colors are color, gray with a blue tint is not", "[unit][usreconstruction]")
{
	CHECK_FALSE(cx::isColorPixel(100, 100, 100));
	CHECK_FALSE(cx::isColorPixel(61, 61, 67));
	CHECK_FALSE(cx::isColorPixel(126, 126, 139));
	CHECK_FALSE(cx::isColorPixel(200, 200, 220));
	CHECK_FALSE(cx::isColorPixel(0, 0, 20));
	CHECK_FALSE(cx::isColorPixel(15, 15, 34));
	CHECK(cx::isColorPixel(132, 0, 0));
	CHECK(cx::isColorPixel(54, 0, 0));
	CHECK(cx::isColorPixel(0, 0, 105));
	CHECK(cx::isColorPixel(0, 255, 255));
	CHECK(cx::isColorPixel(126, 126, 139, 0.04));
	CHECK_FALSE(cx::isColorPixel(132, 0, 0, 0.6));
}

TEST_CASE("ColorPixels: the share of colored pixels in RGB and RGBA frames", "[unit][usreconstruction]")
{
	vtkImageDataPtr rgb = createFrame(4, 3, {126, 126, 139,  132, 0, 0,  50, 50, 50,  0, 0, 20});
	CHECK(cx::getColorPixelShare(rgb) == Approx(0.25));
	CHECK(cx::getColorPixelShare(rgb, 0.04) == Approx(0.75));

	std::vector<unsigned char> tinted;
	for (int i = 0; i < 1000; ++i)
	{
		bool doppler = i % 10 == 0;
		std::vector<unsigned char> pixel = doppler ? std::vector<unsigned char>{132, 0, 0} : std::vector<unsigned char>{126, 126, 139};
		tinted.insert(tinted.end(), pixel.begin(), pixel.end());
	}
	CHECK(cx::hasColorPixels(createFrame(1000, 3, tinted)));
	std::vector<unsigned char> onlyTint;
	for (int i = 0; i < 1000; ++i)
	{
		onlyTint.insert(onlyTint.end(), {126, 126, 139});
	}
	CHECK_FALSE(cx::hasColorPixels(createFrame(1000, 3, onlyTint)));
	CHECK(cx::hasColorPixels(createFrame(1000, 3, onlyTint), 0.04));
	vtkImageDataPtr rgba = createFrame(2, 4, {126, 126, 139, 255,  200, 200, 220, 255});
	CHECK(cx::getColorPixelShare(rgba) == Approx(0));
	CHECK_FALSE(cx::hasColorPixels(rgba));
	CHECK_FALSE(cx::hasColorPixels(createFrame(2, 1, {10, 200})));
	CHECK_FALSE(cx::hasColorPixels(vtkImageDataPtr()));
}

TEST_CASE("ColorPixels: with a mask, colors outside it, e.g. at the sides of a grabbed video, are not counted", "[unit][usreconstruction]")
{
	std::vector<unsigned char> pixels;
	std::vector<unsigned char> inside;
	for (int i = 0; i < 1000; ++i)
	{
		bool side = i < 100;
		std::vector<unsigned char> pixel = side ? std::vector<unsigned char>{200, 0, 0} : std::vector<unsigned char>{126, 126, 139};
		pixels.insert(pixels.end(), pixel.begin(), pixel.end());
		inside.push_back(side ? 0 : 1);
	}
	vtkImageDataPtr frame = createFrame(1000, 3, pixels);
	vtkImageDataPtr mask = createFrame(1000, 1, inside);

	CHECK(cx::hasColorPixels(frame));
	CHECK_FALSE(cx::hasColorPixels(frame, cx::cDefaultMinColorDifference, mask));
	CHECK(cx::hasColorPixels(frame, cx::cDefaultMinColorDifference, createFrame(10, 1, std::vector<unsigned char>(10, 1))));
}
