/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "catch.hpp"
#include <algorithm>
#include <array>
#include <vector>
#include <vtkImageAlgorithm.h>
#include <vtkImageData.h>
#include "cxSlicedImageProxy.h"
#include "cxImage.h"
#include "cxImageLUT2D.h"
#include "cxRegistrationTransform.h"
#include "cxtestUtilities.h"

namespace cxtest
{

TEST_CASE("SlicedImageProxy: an unchanged slice plane doesn't slice again", "[unit][resource][core]")
{
	cx::ImagePtr image = cxtest::Utilities::create3DImage(Eigen::Array3i(20, 20, 20));
	cx::SlicedImageProxy proxy;
	proxy.setImage(image);
	proxy.setOutputFormat(cx::Vector3D(0, 0, 0), Eigen::Array3i(10, 10, 1), cx::Vector3D(1, 1, 1));

	vtkImageAlgorithmPtr output = proxy.getOutputPortWithoutLUT();
	output->Update();
	vtkMTimeType sliced = output->GetOutput()->GetMTime();

	proxy.update(); // e.g. the image and the plane moved together
	output->Update();
	CHECK(output->GetOutput()->GetMTime() == sliced);

	image->get_rMd_History()->setRegistration(cx::createTransformTranslate(cx::Vector3D(5, 0, 0)));
	output->Update();
	CHECK(output->GetOutput()->GetMTime() > sliced);
}

TEST_CASE("SlicedImageProxy: slices the new image data when it is replaced", "[unit][resource][core]")
{
	cx::ImagePtr image = cxtest::Utilities::create3DImage(Eigen::Array3i(20, 20, 20), 100);
	cx::SlicedImageProxy proxy;
	proxy.setImage(image);
	proxy.setOutputFormat(cx::Vector3D(0, 0, 0), Eigen::Array3i(10, 10, 1), cx::Vector3D(1, 1, 1));
	vtkImageAlgorithmPtr output = proxy.getOutputPortWithoutLUT();
	output->Update();
	CHECK(output->GetOutput()->GetScalarRange()[1] == Approx(100));

	// e.g. a video stream that reconnects gives a new image data object
	image->setVtkImageData(cxtest::Utilities::create3DImage(Eigen::Array3i(20, 20, 20), 200)->getBaseVtkImageData(), false);
	output->Update();
	CHECK(output->GetOutput()->GetScalarRange()[1] == Approx(200));
}

namespace
{
vtkImageDataPtr createRGBImage(const std::vector<std::array<unsigned char, 3>>& pixels)
{
	vtkImageDataPtr retval = vtkImageDataPtr::New();
	retval->SetDimensions(int(pixels.size()), 1, 1);
	retval->AllocateScalars(VTK_UNSIGNED_CHAR, 3);
	for (unsigned i = 0; i < pixels.size(); ++i)
	{
		unsigned char* pixel = static_cast<unsigned char*>(retval->GetScalarPointer(i, 0, 0));
		std::copy(pixels[i].begin(), pixels[i].end(), pixel);
	}
	return retval;
}

int getComponent(vtkImageDataPtr image, int x, int component)
{
	return static_cast<unsigned char*>(image->GetScalarPointer(x, 0, 0))[component];
}
}

TEST_CASE("ApplyLUTToImage2DProxy: RGB pixels are opaque when any channel is above the LLR", "[unit][resource][core]")
{
	vtkImageDataPtr rgb = createRGBImage({{0, 0, 0}, {255, 0, 0}, {0, 200, 0}, {0, 0, 150}, {90, 90, 90}});
	cx::ImagePtr image(new cx::Image("rgb", rgb));
	image->getLookupTable2D()->setFullRangeWinLevel(rgb);
	image->getLookupTable2D()->setLLR(1);

	cx::ApplyLUTToImage2DProxy proxy;
	proxy.setInputData(rgb, image->getLookupTable2D()->getOutputLookupTable());
	vtkImageDataPtr output = proxy.getOutput();
	REQUIRE(output->GetNumberOfScalarComponents() == 4);
	CHECK(getComponent(output, 0, 3) == 0);
	for (int x = 1; x < 5; ++x)
	{
		CHECK(getComponent(output, x, 3) == 255);
	}
	CHECK(getComponent(output, 1, 0) > getComponent(output, 1, 1));
	CHECK(getComponent(output, 3, 2) > getComponent(output, 3, 0));

	proxy.setInput(vtkImageAlgorithmPtr(), vtkLookupTablePtr());
	CHECK(proxy.getOutput()->GetDimensions()[0] == 1);
}

} // namespace cxtest
