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
#include "cxProbeSector.h"
#include "cxTypeConversions.h"
#include <QDomDocument>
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
// put (bkinterface#37)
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
			CHECK_FALSE(cx::similar(sector.get_tMu(), reference.get_tMu()));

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

}
