/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "catch.hpp"
#include "cxAirwayMucosaShader.h"
#include <QImage>

namespace cxtest
{

TEST_CASE("AirwayMucosaShader: The vessel texture is built in", "[unit][resource][visualization]")
{
	QImage image(cx::AirwayMucosaShaderParameters::builtInVideoTexture());
	CHECK(image.width() == 512);
	CHECK(image.height() == 512);

	if(qEnvironmentVariableIsEmpty("CX_VESSEL_VIDEO_TEXTURE"))
	{
		cx::AirwayMucosaShaderParameters parameters = cx::AirwayMucosaShaderParameters::withVideoTexture();
		CHECK(parameters.videoTexture == cx::AirwayMucosaShaderParameters::builtInVideoTexture());
		CHECK(parameters.videoTextureTileSize == Approx(5.0));
	}
}

} // namespace cxtest
