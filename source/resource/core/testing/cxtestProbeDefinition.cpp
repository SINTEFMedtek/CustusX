/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "catch.hpp"
#include <QSize>
#include <memory>
#include "cxProbeDefinition.h"
#include "cxCreateProbeDefinitionFromConfiguration.h"
#include "cxProbeSector.h"
#include "cxTypeConversions.h"
#include <QDomDocument>
#include <vtkImageData.h>
#include <vtkPolyData.h>
#include <cmath>
#include "cxVector3D.h"
#include "cxBoundingBox3D.h"

namespace cxtest
{

TEST_CASE("ProbeDefinition can be constructed", "[unit][resource][core][ProbeDefinition]")
{
	cx::ProbeDefinitionPtr probeDefinition = cx::ProbeDefinitionPtr(new cx::ProbeDefinition());
	CHECK(probeDefinition.get());
	CHECK(probeDefinition->getType() == cx::ProbeDefinition::tNONE);
}

TEST_CASE("ProbeDefinition: Validating set/get", "[unit][resource][core][ProbeDefinition]")
{
	cx::ProbeDefinitionPtr probeDefinition(new cx::ProbeDefinition());
	CHECK(probeDefinition.get());

	cx::Vector3D origin_p = probeDefinition->getOrigin_p();
	probeDefinition->setOrigin_p(origin_p);
	CHECK(origin_p == probeDefinition->getOrigin_p());

	cx::Vector3D spacing = probeDefinition->getSpacing();
	probeDefinition->setSpacing(spacing);
	CHECK(spacing ==  probeDefinition->getSpacing());

	cx::DoubleBoundingBox3D clipRect_p = probeDefinition->getClipRect_p();
	probeDefinition->setClipRect_p(clipRect_p);
	CHECK(clipRect_p ==  probeDefinition->getClipRect_p());

	QSize size = probeDefinition->getSize();
	probeDefinition->setSize(size);
	CHECK(size ==  probeDefinition->getSize());

	double temporalCalibration = probeDefinition->getTemporalCalibration();
	probeDefinition->setTemporalCalibration(temporalCalibration);
	CHECK(temporalCalibration == probeDefinition->getTemporalCalibration());

	cx::ProbeDefinition::TYPE type = probeDefinition->getType();
	probeDefinition->setType(type);
	CHECK(type == probeDefinition->getType());

	double depthStart = probeDefinition->getDepthStart();
	double depthEnd = probeDefinition->getDepthEnd();
	double width = probeDefinition->getWidth();
	double centerOffset = probeDefinition->getCenterOffset();
	probeDefinition->setSector(depthStart, depthEnd, width, centerOffset);
	CHECK(depthStart == probeDefinition->getDepthStart());
	CHECK(depthEnd == probeDefinition->getDepthEnd());
	CHECK(width == probeDefinition->getWidth());
	CHECK(centerOffset == probeDefinition->getCenterOffset());
}

TEST_CASE("ProbeDefinition: Validating set/get with dummy values", "[unit][resource][core][ProbeDefinition]")
{
	cx::ProbeDefinitionPtr probeDefinition(new cx::ProbeDefinition());
	CHECK(probeDefinition.get());

	cx::Vector3D origin_p(10, 20, 30);
	probeDefinition->setOrigin_p(origin_p);
	CHECK(origin_p == probeDefinition->getOrigin_p());

	cx::Vector3D spacing(1, 2, 3);
	probeDefinition->setSpacing(spacing);
	CHECK(spacing ==  probeDefinition->getSpacing());

	cx::DoubleBoundingBox3D clipRect_p(10, 20, 5, 50);
	probeDefinition->setClipRect_p(clipRect_p);
	CHECK(clipRect_p ==  probeDefinition->getClipRect_p());

	QSize size(100, 200);
	probeDefinition->setSize(size);
	CHECK(size ==  probeDefinition->getSize());
}


namespace
{
// A BK sector probe: the sector origin is originAbove_mm above the image, and the array center 2.326 mm below
// its top edge. On the scanner the origin moves when the sector width changes, and the array center stays
// put (CustusX#78)
cx::ProbeDefinition createBKSector(double originAbove_mm, double width_rad)
{
	const double spacing = 0.25;
	cx::ProbeDefinition definition(cx::ProbeDefinition::tSECTOR);
	definition.setSpacing(cx::Vector3D(spacing, spacing, 1));
	definition.setSize(QSize(400, 300));
	definition.setOrigin_p(cx::Vector3D(200, -originAbove_mm / spacing, 0));
	definition.setSector(originAbove_mm + 2.326, originAbove_mm + 60, width_rad);
	definition.setClipRect_p(cx::DoubleBoundingBox3D(0, 399, 0, 299, 0, 0));
	return definition;
}

cx::ProbeDefinition parse(QString xml)
{
	QDomDocument doc;
	doc.setContent(xml);
	cx::ProbeDefinition retval;
	retval.parseXml(doc.documentElement());
	return retval;
}

QString toXml(const cx::ProbeDefinition& definition)
{
	QDomDocument doc;
	QDomElement root = doc.createElement("configuration");
	doc.appendChild(root);
	definition.addXml(root);
	return doc.toString();
}
}

TEST_CASE("ProbeDefinition: the array center is computed from the origin, or set", "[unit][resource][core][ProbeDefinition]")
{
	cx::ProbeDefinition definition = createBKSector(46.975, 1.0);
	CHECK_FALSE(definition.hasArrayCenter_p());
	CHECK(cx::similar(definition.getArrayCenter_p(), cx::Vector3D(200, 2.326 / 0.25, 0)));

	definition.setArrayCenter_p(cx::Vector3D(201, 10, 0));
	CHECK(definition.hasArrayCenter_p());
	CHECK(cx::similar(definition.getArrayCenter_p(), cx::Vector3D(201, 10, 0)));
	CHECK(cx::similar(definition.getOrigin_p(), cx::Vector3D(200, -46.975 / 0.25, 0)));

	// Resampling keeps it at the same place in mm
	definition.resample(QSize(200, 150));
	CHECK(cx::similar(definition.getArrayCenter_p(), cx::Vector3D(100.5, 5, 0)));
}

TEST_CASE("ProbeDefinition: the calibration reference is the origin of t space", "[unit][resource][core][ProbeDefinition]")
{
	cx::ProbeDefinition definition = createBKSector(46.975, 1.0);
	CHECK(definition.getCalibrationReference() == cx::ProbeDefinition::crSECTOR_ORIGIN);
	CHECK(cx::similar(definition.getCalibrationReference_u(), definition.getOrigin_u()));

	cx::ProbeSector sector;
	sector.setData(definition);
	CHECK(cx::similar(sector.get_tMu().coord(definition.getOrigin_u()), cx::Vector3D(0, 0, 0)));

	definition.setCalibrationReference(cx::ProbeDefinition::crARRAY_CENTER);
	sector.setData(definition);
	CHECK(cx::similar(definition.getCalibrationReference_u(), cx::Vector3D(200 * 0.25, (300 - 2.326 / 0.25 - 1) * 0.25, 0)));
	CHECK(cx::similar(sector.get_tMu().coord(definition.getCalibrationReference_u()), cx::Vector3D(0, 0, 0)));
}

TEST_CASE("ProbeDefinition: calibrated to the array center, t space doesn't move with the sector width", "[unit][resource][core][ProbeDefinition]")
{
	// The I14C5T on the BK scanner at 80%, 100%, 150% and 180% width
	std::vector<std::pair<double, double>> originAndWidth = {{46.975, 0.8}, {46.028, 1.0}, {28.380, 1.5}, {23.366, 1.8}};
	cx::ProbeSector reference;
	cx::ProbeDefinition first = createBKSector(originAndWidth[0].first, originAndWidth[0].second);
	first.setCalibrationReference(cx::ProbeDefinition::crARRAY_CENTER);
	reference.setData(first);
	for (const std::pair<double, double>& item : originAndWidth)
	{
		cx::ProbeDefinition definition = createBKSector(item.first, item.second);
		cx::ProbeSector sector;
		sector.setData(definition);
		// With the sector origin, the image moves in t space
		if (item != originAndWidth[0])
		{
			CHECK_FALSE(cx::similar(sector.get_tMu(), reference.get_tMu()));
		}

		definition.setCalibrationReference(cx::ProbeDefinition::crARRAY_CENTER);
		sector.setData(definition);
		CHECK(cx::similar(sector.get_tMu(), reference.get_tMu()));
	}
}

TEST_CASE("ProbeDefinition: xml with and without the array center", "[unit][resource][core][ProbeDefinition]")
{
	// Older files have neither arrayCenter_p nor calibrationReference
	cx::ProbeDefinition old = parse("<configuration type=\"1\" depthStart=\"40\" depthEnd=\"100\" width=\"1\" uid=\"BK\">"
									"<image origin_p=\"200 -160 0\" spacing=\"0.25 0.25 1\" clipRect_p=\"0 399 0 299 0 0\" width=\"400\" height=\"300\"/>"
									"</configuration>");
	CHECK(cx::similar(old.getOrigin_p(), cx::Vector3D(200, -160, 0)));
	CHECK_FALSE(old.hasArrayCenter_p());
	CHECK(old.getCalibrationReference() == cx::ProbeDefinition::crSECTOR_ORIGIN);
	CHECK(cx::similar(old.getArrayCenter_p(), cx::Vector3D(200, 0, 0)));
	// And they are written without them, so files for other scanners don't change
	CHECK_FALSE(toXml(old).contains("arrayCenter_p"));
	CHECK_FALSE(toXml(old).contains("calibrationReference"));

	cx::ProbeDefinition definition = createBKSector(46.975, 1.0);
	definition.setArrayCenter_p(cx::Vector3D(200, 9.304, 0));
	definition.setCalibrationReference(cx::ProbeDefinition::crARRAY_CENTER);
	cx::ProbeDefinition copy = parse(toXml(definition));
	CHECK(copy.hasArrayCenter_p());
	CHECK(cx::similar(copy.getArrayCenter_p(), cx::Vector3D(200, 9.304, 0)));
	CHECK(cx::similar(copy.getOrigin_p(), definition.getOrigin_p()));
	CHECK(copy.getCalibrationReference() == cx::ProbeDefinition::crARRAY_CENTER);
}

TEST_CASE("ProbeDefinition: calibration reference names", "[unit][resource][core][ProbeDefinition]")
{
	bool ok = false;
	CHECK(cx::ProbeDefinition::calibrationReferenceFromString("arrayCenter", &ok) == cx::ProbeDefinition::crARRAY_CENTER);
	CHECK(ok);
	CHECK(cx::ProbeDefinition::calibrationReferenceFromString("", &ok) == cx::ProbeDefinition::crSECTOR_ORIGIN);
	CHECK(ok);
	CHECK(cx::ProbeDefinition::calibrationReferenceFromString("sectorOrigin", &ok) == cx::ProbeDefinition::crSECTOR_ORIGIN);
	CHECK(ok);
	cx::ProbeDefinition::calibrationReferenceFromString("center", &ok);
	CHECK_FALSE(ok);
	CHECK(cx::ProbeDefinition::calibrationReferenceToString(cx::ProbeDefinition::crARRAY_CENTER) == "arrayCenter");
}

namespace
{
// The I14C5T at 170% width on the BK scanner (CustusX#78): steered lines that meet 34.90 mm above the image,
// start at the curved array face (radius 69.63 mm, 4.17 mm below the top of the image in the middle), and are
// 60.01 mm long. 794 x 596 pixels
cx::ProbeDefinition createBKSteeredSector()
{
	cx::ProbeDefinition definition(cx::ProbeDefinition::tSECTOR);
	cx::Vector3D spacing(85.5042 / 794, 64.18195 / 596, 1);
	definition.setSpacing(spacing);
	definition.setSize(QSize(794, 596));
	definition.setOrigin_p(cx::Vector3D(397, -34.90 / spacing[1], 0));
	definition.setSector(39.08, 39.08 + 60.01, 2.19005513 - 0.95153749);
	definition.setClipRect_p(cx::DoubleBoundingBox3D(0, 793, 0, 595, 0, 0));
	definition.setArrayRadius(69.63);
	return definition;
}

bool insideMask(cx::ProbeDefinition definition, int x, double mmBelowTop)
{
	cx::ProbeSector sector;
	sector.setData(definition);
	vtkImageDataPtr mask = sector.getMask();
	int y = int(std::lround(mmBelowTop / definition.getSpacing()[1]));
	return static_cast<unsigned char*>(mask->GetScalarPointer(x, y, 0))[0] != 0;
}
}

TEST_CASE("ProbeDefinition: the lines of a steered sector start at the curved array face", "[unit][resource][core][ProbeDefinition]")
{
	cx::ProbeDefinition definition = createBKSteeredSector();
	double half = definition.getWidth() / 2;
	CHECK(definition.getSectorLineStart(0) == Approx(39.08));
	CHECK(definition.getSectorLineEnd(0) == Approx(99.09));
	// The outermost lines start at the outermost elements, 42.45 mm from the origin
	CHECK(cx::similar(definition.getSectorLineStart(half), 42.45, 0.05));
	CHECK(cx::similar(definition.getSectorLineEnd(half), 42.45 + 60.01, 0.05));

	// Without the radius, or with the radius equal to depthStart: an ordinary sector
	definition.setArrayRadius(0);
	CHECK(definition.getSectorLineStart(half) == Approx(39.08));
	definition.setArrayRadius(39.08);
	CHECK(definition.getSectorLineStart(half) == Approx(39.08));
}

TEST_CASE("ProbeSector: the mask follows the curved array face", "[unit][resource][core][ProbeDefinition]")
{
	cx::ProbeDefinition definition = createBKSteeredSector();
	// Middle: from the array center to the bottom of the image
	CHECK_FALSE(insideMask(definition, 397, 3.9));
	CHECK(insideMask(definition, 397, 4.5));
	CHECK(insideMask(definition, 397, 63.9));
	// At the left edge of the image the image ends 56.3 mm below the top (as seen in CustusX), and an ordinary
	// sector would end at 54.5 mm
	CHECK(insideMask(definition, 0, 55.7));
	CHECK_FALSE(insideMask(definition, 0, 56.9));
	definition.setArrayRadius(0);
	CHECK_FALSE(insideMask(definition, 0, 55.7));
	CHECK(insideMask(definition, 0, 54.0));
}

TEST_CASE("ProbeSector: the sector is drawn at the same place whichever point the probe is calibrated to", "[unit][resource][core][ProbeDefinition]")
{
	cx::ProbeDefinition definition = createBKSteeredSector();
	cx::ProbeSector sectorOrigin;
	sectorOrigin.setData(definition);
	vtkPolyDataPtr expected = sectorOrigin.getSector();

	definition.setCalibrationReference(cx::ProbeDefinition::crARRAY_CENTER);
	cx::ProbeSector arrayCenter;
	arrayCenter.setData(definition);
	vtkPolyDataPtr actual = arrayCenter.getSector();

	// The points are in image space u, so they don't depend on the origin of t space
	REQUIRE(actual->GetNumberOfPoints() == expected->GetNumberOfPoints());
	REQUIRE(expected->GetNumberOfPoints() > 0);
	for (vtkIdType i = 0; i < expected->GetNumberOfPoints(); ++i)
	{
		CHECK(cx::similar(cx::Vector3D(actual->GetPoint(i)), cx::Vector3D(expected->GetPoint(i)), 1e-6));
	}

	// The first point is the start of the outermost line: at the outermost element, which is 0.33 mm above the
	// top of the image and 24.64 mm to the side (in u: y up from the bottom row)
	cx::Vector3D first(expected->GetPoint(0));
	double top_u = (596 - 1) * definition.getSpacing()[1];
	CHECK(cx::similar(std::fabs(first[0] - 397 * definition.getSpacing()[0]), 24.64, 0.05));
	CHECK(cx::similar(first[1] - top_u, 0.33, 0.05));
}

TEST_CASE("ProbeDefinition: xml with the array radius", "[unit][resource][core][ProbeDefinition]")
{
	cx::ProbeDefinition definition = createBKSteeredSector();
	cx::ProbeDefinition copy = parse(toXml(definition));
	CHECK(copy.getArrayRadius() == Approx(69.63));
	definition.setArrayRadius(0);
	CHECK_FALSE(toXml(definition).contains("arrayRadius"));
	CHECK(parse(toXml(definition)).getArrayRadius() == 0);
}

TEST_CASE("ProbeDefinition: depths from the origin of t space", "[unit][resource][core][ProbeDefinition]")
{
	// The sector center is a depth from the origin, minus where t space starts
	cx::ProbeDefinition definition = createBKSector(46.975, 1.0);
	CHECK(definition.getCalibrationReferenceDepth() == 0);
	definition.setCalibrationReference(cx::ProbeDefinition::crARRAY_CENTER);
	CHECK(cx::similar(definition.getCalibrationReferenceDepth(), definition.getDepthStart()));
	// A received array center
	definition.setArrayCenter_p(definition.getOrigin_p() + cx::Vector3D(0, 40.0 / definition.getSpacing()[1], 0));
	CHECK(cx::similar(definition.getCalibrationReferenceDepth(), 40.0));
}

TEST_CASE("ProbeDefinition: the tool tip is at the array face, also with a start depth", "[unit][resource][core][ProbeDefinition]")
{
	cx::ProbeDefinition definition = createBKSector(46.975, 1.0);
	CHECK(cx::similar(definition.getArrayFaceOffset(), definition.getDepthStart()));
	definition.setCalibrationReference(cx::ProbeDefinition::crARRAY_CENTER);
	CHECK(definition.getArrayFaceOffset() == 0);

	// A start depth of 5 mm on the scanner, with a received array center: the image starts 5 mm below the face
	definition.setArrayCenter_p(definition.getOrigin_p() + cx::Vector3D(0, 40.0 / definition.getSpacing()[1], 0));
	definition.setSector(45.0, 100.0, definition.getWidth());
	CHECK(cx::similar(definition.getArrayFaceDepth(), 40.0));
	CHECK(definition.getArrayFaceOffset() == 0);
	definition.setCalibrationReference(cx::ProbeDefinition::crSECTOR_ORIGIN);
	CHECK(cx::similar(definition.getArrayFaceOffset(), 40.0));
}

TEST_CASE("ProbeDefinition: a probe configuration keeps the array center and radius", "[unit][resource][core][ProbeDefinition]")
{
	cx::ProbeDefinition definition = createBKSteeredSector();
	definition.setArrayCenter_p(definition.getOrigin_p() + cx::Vector3D(1, 80, 0));
	ProbeXmlConfigParser::Configuration basis;
	basis.mImageWidth = definition.getSize().width();
	basis.mImageHeight = definition.getSize().height();
	basis.mEmpty = false;

	cx::ProbeDefinition copy = cx::createProbeDefinitionFromConfiguration(cx::createConfigurationFromProbeDefinition(basis, definition));
	REQUIRE(copy.hasArrayCenter_p());
	CHECK(cx::similar(copy.getArrayCenter_p(), definition.getArrayCenter_p()));
	CHECK(copy.getArrayRadius() == Approx(definition.getArrayRadius()));

	definition.clearArrayCenter_p();
	definition.setArrayRadius(0);
	copy = cx::createProbeDefinitionFromConfiguration(cx::createConfigurationFromProbeDefinition(basis, definition));
	CHECK_FALSE(copy.hasArrayCenter_p());
	CHECK(copy.getArrayRadius() == 0);
}

TEST_CASE("ProbeDefinition: a received array center moves with the origin", "[unit][resource][core][ProbeDefinition]")
{
	cx::ProbeDefinition definition = createBKSector(46.975, 1.0);
	cx::Vector3D computed = definition.getArrayCenter_p();
	definition.moveOrigin_p(definition.getOrigin_p() + cx::Vector3D(3, 4, 0));
	CHECK(cx::similar(definition.getArrayCenter_p(), computed + cx::Vector3D(3, 4, 0)));

	definition.setArrayCenter_p(cx::Vector3D(201, 10, 0));
	definition.moveOrigin_p(definition.getOrigin_p() + cx::Vector3D(-2, 5, 0));
	CHECK(cx::similar(definition.getArrayCenter_p(), cx::Vector3D(199, 15, 0)));
}

TEST_CASE("ProbeDefinition: the lines start as much beyond the array face as the image starts", "[unit][resource][core][ProbeDefinition]")
{
	// A start depth of 20 mm on the scanner: the array center is 20 mm closer to the origin than depthStart
	cx::ProbeDefinition definition = createBKSteeredSector();
	double half = definition.getWidth() / 2;
	double atFace = definition.getSectorLineStart(half);
	definition.setArrayCenter_p(definition.getOrigin_p() + cx::Vector3D(0, 39.08 / definition.getSpacing()[1], 0));
	definition.setSector(59.08, 119.09, definition.getWidth());
	CHECK(cx::similar(definition.getSectorLineStart(0), 59.08, 1e-6));
	CHECK(cx::similar(definition.getSectorLineStart(half), atFace + 20, 1e-6));
	CHECK(cx::similar(definition.getSectorLineEnd(half), atFace + 20 + 60.01, 1e-6));
}

}
