/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "catch.hpp"
#include "cxVBcameraPath.h"
#include "cxProbeDefinition.h"

namespace
{
const double cSpacing = 0.25;
const double cFaceDepth = 20;
const double cRadius = 7.5;

// An EBUS sector probe with its array face cFaceDepth below the sector origin, and the image starting startDepth below the face
cx::ProbeDefinition createEBUSProbe(cx::ProbeDefinition::CALIBRATION_REFERENCE reference, bool receivedArrayCenter, double startDepth)
{
	cx::ProbeDefinition definition(cx::ProbeDefinition::tSECTOR);
	definition.setSpacing(cx::Vector3D(cSpacing, cSpacing, 1));
	definition.setSize(QSize(400, 400));
	definition.setOrigin_p(cx::Vector3D(200, 0, 0));
	definition.setSector(cFaceDepth + startDepth, cFaceDepth + 50, M_PI / 2);
	if (receivedArrayCenter)
	{
		definition.setArrayCenter_p(cx::Vector3D(200, cFaceDepth / cSpacing, 0));
	}
	definition.setCalibrationReference(reference);
	return definition;
}

void checkFaceAtWall(cx::ProbeDefinition definition, double expectedFaceOffset)
{
	cx::Transform3D prMt = cx::createTransformTranslate(cx::Vector3D(10, -20, 30)) * cx::createTransformRotateX(0.3) * cx::createTransformRotateY(-0.2);
	cx::Transform3D moved_prMt = cx::CXVBcameraPath::moveProbeFaceToAirwayWall(prMt, cRadius, definition);

	CHECK(definition.getArrayFaceOffset() == Approx(expectedFaceOffset));
	cx::Vector3D face_pr = moved_prMt.coord(cx::Vector3D(0, 0, definition.getArrayFaceOffset()));
	CHECK(cx::similar(face_pr, prMt.coord(cx::Vector3D(0, 0, cRadius))));
}
}

namespace cxtest
{

TEST_CASE("CXVBcameraPath: The probe face is at the airway wall, calibrated to the sector origin", "[unit][plugins][org.custusx.virtualbronchoscopy]")
{
	checkFaceAtWall(createEBUSProbe(cx::ProbeDefinition::crSECTOR_ORIGIN, false, 0), cFaceDepth);
	checkFaceAtWall(createEBUSProbe(cx::ProbeDefinition::crSECTOR_ORIGIN, true, 0), cFaceDepth);
	checkFaceAtWall(createEBUSProbe(cx::ProbeDefinition::crSECTOR_ORIGIN, true, 5), cFaceDepth);
}

TEST_CASE("CXVBcameraPath: Without a received array center, a start depth is taken as the probe face", "[unit][plugins][org.custusx.virtualbronchoscopy]")
{
	// A limitation, as before CustusX#78: the face can't be told from the image start, so the image start is put at the wall
	checkFaceAtWall(createEBUSProbe(cx::ProbeDefinition::crSECTOR_ORIGIN, false, 5), cFaceDepth + 5);
}

TEST_CASE("CXVBcameraPath: The probe face is at the airway wall, calibrated to the array center", "[unit][plugins][org.custusx.virtualbronchoscopy]")
{
	checkFaceAtWall(createEBUSProbe(cx::ProbeDefinition::crARRAY_CENTER, false, 0), 0);
	checkFaceAtWall(createEBUSProbe(cx::ProbeDefinition::crARRAY_CENTER, true, 0), 0);
	checkFaceAtWall(createEBUSProbe(cx::ProbeDefinition::crARRAY_CENTER, true, 5), 0);
}

} // namespace cxtest
