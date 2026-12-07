/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "catch.hpp"
#include <cmath>
#include <vtkPolyData.h>
#include <vtkPointData.h>
#include <vtkPoints.h>
#include <vtkCellArray.h>
#include <vtkDataArray.h>
#include <vtkPolyDataWriter.h>
#include <vtkPolyDataReader.h>
#include <vtkFeatureEdges.h>
#include <vtkStaticPointLocator.h>
#include "cxAirwayWallDetail.h"
#include "cxBranchList.h"
#include "cxBranch.h"
#include <functional>
#include "cxVector3D.h"
#include "cxTransform3D.h"

namespace cxtest
{

namespace
{
const double tubeRadius = 8.0; //mm
const double tubeLength = 100.0; //mm

// Tube around the z axis from z=0 to z=tubeLength, in d-space. The radius can be corrugated along z.
vtkPolyDataPtr createTube_d(cx::Transform3D rMd, double corrugation = 0, double radius0 = tubeRadius, int numberOfSides = 72)
{
	const int numberOfRings = 401;
	cx::Transform3D dMr = rMd.inverse();
	vtkPointsPtr points = vtkPointsPtr::New();
	for(int i = 0; i < numberOfRings; ++i)
	{
		for(int j = 0; j < numberOfSides; ++j)
		{
			double angle = 2.0*M_PI*j/numberOfSides;
			double z = tubeLength*i/(numberOfRings - 1);
			double radius = radius0 + corrugation*std::sin(2.0*M_PI*z/2.0);
			cx::Vector3D p_r(radius*std::cos(angle), radius*std::sin(angle), z);
			points->InsertNextPoint(dMr.coord(p_r).data());
		}
	}
	vtkCellArrayPtr polys = vtkCellArrayPtr::New();
	for(int i = 0; i < numberOfRings - 1; ++i)
	{
		for(int j = 0; j < numberOfSides; ++j)
		{
			vtkIdType a = i*numberOfSides + j;
			vtkIdType b = i*numberOfSides + (j + 1)%numberOfSides;
			vtkIdType triangle1[3] = {a, b, a + numberOfSides};
			vtkIdType triangle2[3] = {b, b + numberOfSides, a + numberOfSides};
			polys->InsertNextCell(3, triangle1);
			polys->InsertNextCell(3, triangle2);
		}
	}
	vtkPolyDataPtr retval = vtkPolyDataPtr::New();
	retval->SetPoints(points);
	retval->SetPolys(polys);
	return retval;
}

// Trachea along the tube axis in r-space, starting at the top (superior, +z) and running inferior
cx::BranchListPtr createTrachea_r(double radius = tubeRadius)
{
	Eigen::MatrixXd positions(3, 101);
	for(int i = 0; i < positions.cols(); ++i)
	{
		positions.col(i) = Eigen::Vector3d(0, 0, tubeLength - i);
	}
	cx::BranchPtr trachea(new cx::Branch());
	trachea->setPositions(positions);
	trachea->setRadius(Eigen::VectorXd::Constant(positions.cols(), radius));
	cx::BranchListPtr retval(new cx::BranchList());
	retval->addBranch(trachea);
	return retval;
}

vtkIdType findClosestPoint(vtkPolyDataPtr polyData, cx::Vector3D position)
{
	vtkIdType retval = 0;
	double minDistance = std::numeric_limits<double>::max();
	for(vtkIdType i = 0; i < polyData->GetNumberOfPoints(); ++i)
	{
		double distance = (cx::Vector3D(polyData->GetPoint(i)) - position).length();
		if(distance < minDistance)
		{
			minDistance = distance;
			retval = i;
		}
	}
	return retval;
}

double arrayValue(vtkPolyDataPtr polyData, const char* name, vtkIdType id)
{
	vtkDataArray* array = polyData->GetPointData()->GetArray(name);
	REQUIRE(array);
	return array->GetTuple1(id);
}

// The trachea split into two branches at z = 50, where the parent has only one child: a joint that is not a division
cx::BranchListPtr createTracheaWithJoint_r()
{
	std::function<cx::BranchPtr(double, int)> createBranch = [](double zStart, int points)
	{
		Eigen::MatrixXd positions(3, points);
		for(int i = 0; i < points; ++i)
		{
			positions.col(i) = Eigen::Vector3d(0, 0, zStart - i);
		}
		cx::BranchPtr branch(new cx::Branch());
		branch->setPositions(positions);
		branch->setRadius(Eigen::VectorXd::Constant(points, tubeRadius));
		return branch;
	};
	cx::BranchPtr upper = createBranch(tubeLength, 51); // z 100 to 50
	cx::BranchPtr lower = createBranch(tubeLength - 50, 51); // z 50 to 0, starting where the upper ends
	upper->addChildBranch(lower);
	lower->setParentBranch(upper);
	cx::BranchListPtr retval(new cx::BranchList());
	retval->addBranch(upper);
	retval->addBranch(lower);
	return retval;
}

const double bifurcationAngle = 35.0*M_PI/180.0;

/** Parent (radius 6) along -z to a bifurcation at the origin, children (radius 4) bifurcationAngle to each side in the xz plane, in r-space */
cx::BranchListPtr createBifurcation_r()
{
	cx::Vector3D directionA(std::sin(bifurcationAngle), 0, -std::cos(bifurcationAngle));
	cx::Vector3D directionB(-std::sin(bifurcationAngle), 0, -std::cos(bifurcationAngle));
	Eigen::MatrixXd parentPositions(3, 61);
	for(int i = 0; i < parentPositions.cols(); ++i)
	{
		parentPositions.col(i) = Eigen::Vector3d(0, 0, 60 - i);
	}
	cx::BranchPtr parent(new cx::Branch());
	parent->setPositions(parentPositions);
	parent->setRadius(Eigen::VectorXd::Constant(parentPositions.cols(), 6.0));
	cx::BranchListPtr branches(new cx::BranchList());
	branches->addBranch(parent);
	for(cx::Vector3D direction : {directionA, directionB})
	{
		Eigen::MatrixXd positions(3, 41);
		for(int i = 0; i < positions.cols(); ++i)
		{
			positions.col(i) = Eigen::Vector3d(direction*(i + 1));
		}
		cx::BranchPtr child(new cx::Branch());
		child->setPositions(positions);
		child->setRadius(Eigen::VectorXd::Constant(positions.cols(), 4.0));
		child->setParentBranch(parent);
		parent->addChildBranch(child);
		branches->addBranch(child);
	}
	return branches;
}

/** Number of point coordinates and color components that differ between the two meshes */
int countDifferences(vtkPolyDataPtr a, vtkPolyDataPtr b)
{
	int retval = (a->GetNumberOfPoints() == b->GetNumberOfPoints()) ? 0 : 1;
	vtkDataArray* colorsA = a->GetPointData()->GetScalars();
	vtkDataArray* colorsB = b->GetPointData()->GetScalars();
	bool sameColorArrays = colorsA && colorsB && colorsA->GetNumberOfComponents() == colorsB->GetNumberOfComponents();
	retval += sameColorArrays ? 0 : 1;
	for(vtkIdType i = 0; retval == 0 && i < a->GetNumberOfPoints(); ++i)
	{
		for(int c = 0; c < 3; ++c)
		{
			retval += (a->GetPoint(i)[c] == b->GetPoint(i)[c]) ? 0 : 1;
		}
		for(int c = 0; c < colorsA->GetNumberOfComponents(); ++c)
		{
			retval += (colorsA->GetComponent(i, c) == colorsB->GetComponent(i, c)) ? 0 : 1;
		}
	}
	return retval;
}

void checkTracheaParametrization(cx::Transform3D rMd)
{
	vtkPolyDataPtr tube_d = createTube_d(rMd);
	cx::AirwayWallDetail::addParametrization(tube_d, rMd, createTrachea_r());
	cx::Transform3D dMr = rMd.inverse();

	vtkIdType posterior = findClosestPoint(tube_d, dMr.coord(cx::Vector3D(0, tubeRadius, 50)));
	vtkIdType left = findClosestPoint(tube_d, dMr.coord(cx::Vector3D(tubeRadius, 0, 50)));
	vtkIdType anterior = findClosestPoint(tube_d, dMr.coord(cx::Vector3D(0, -tubeRadius, 50)));

	CHECK(std::abs(arrayValue(tube_d, cx::AirwayWallDetail::thetaArrayName(), posterior) - (0)) < 1e-4); // vtkPoints are single precision
	CHECK(std::abs(arrayValue(tube_d, cx::AirwayWallDetail::thetaArrayName(), left) - (M_PI/2)) < 1e-4); // vtkPoints are single precision
	CHECK(std::abs(std::abs(arrayValue(tube_d, cx::AirwayWallDetail::thetaArrayName(), anterior)) - (M_PI)) < 1e-4); // vtkPoints are single precision
	CHECK(std::abs(arrayValue(tube_d, cx::AirwayWallDetail::sArrayName(), posterior) - (50)) < 1e-4); // vtkPoints are single precision
	CHECK(std::abs(arrayValue(tube_d, cx::AirwayWallDetail::rLocalArrayName(), posterior) - (tubeRadius)) < 1e-4); // vtkPoints are single precision
	CHECK(arrayValue(tube_d, cx::AirwayWallDetail::generationArrayName(), posterior) == 1);
	CHECK(arrayValue(tube_d, cx::AirwayWallDetail::branchIdArrayName(), posterior) == 0);
	CHECK(arrayValue(tube_d, cx::AirwayWallDetail::bifurcationWeightArrayName(), posterior) == Approx(1));
}
} // namespace

TEST_CASE("AirwayWallDetail: generation weight is full in trachea and main bronchi and none from generation 6", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	CHECK(cx::AirwayWallDetail::generationWeight(1) == Approx(1));
	CHECK(cx::AirwayWallDetail::generationWeight(2) == Approx(1));
	CHECK(cx::AirwayWallDetail::generationWeight(3) == Approx(0.75));
	CHECK(cx::AirwayWallDetail::generationWeight(4) == Approx(0.5));
	CHECK(cx::AirwayWallDetail::generationWeight(5) == Approx(0.25));
	CHECK(cx::AirwayWallDetail::generationWeight(6) == Approx(0));
	CHECK(cx::AirwayWallDetail::generationWeight(0) == Approx(0));
}

TEST_CASE("AirwayWallDetail: no cartilage in the posterior membranous sector", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	cx::AirwayWallDetailParameters parameters;
	CHECK(cx::AirwayWallDetail::cartilageMask(0, parameters) == Approx(0));
	CHECK(cx::AirwayWallDetail::cartilageMask(M_PI/4, parameters) == Approx(0));
	CHECK(cx::AirwayWallDetail::cartilageMask(-M_PI/4, parameters) == Approx(0));
	CHECK(cx::AirwayWallDetail::cartilageMask(parameters.membranousAngle/2, parameters) == Approx(0.5));
	CHECK(cx::AirwayWallDetail::cartilageMask(M_PI/2, parameters) == Approx(1));
	CHECK(cx::AirwayWallDetail::cartilageMask(M_PI, parameters) == Approx(1));
	CHECK(cx::AirwayWallDetail::cartilageMask(3*M_PI, parameters) == Approx(1));
}

TEST_CASE("AirwayWallDetail: bifurcation weight is zero at bifurcations only", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	cx::AirwayWallDetailParameters parameters;
	double radius = 4;
	double fade = parameters.bifurcationDistance*radius;
	CHECK(cx::AirwayWallDetail::bifurcationWeight(0, 50, radius, true, true, parameters) == Approx(0));
	CHECK(cx::AirwayWallDetail::bifurcationWeight(50, 50, radius, true, true, parameters) == Approx(0));
	CHECK(cx::AirwayWallDetail::bifurcationWeight(25, 50, radius, true, true, parameters) == Approx(1));
	CHECK(cx::AirwayWallDetail::bifurcationWeight(fade/2, 50, radius, true, true, parameters) == Approx(0.5));
	CHECK(cx::AirwayWallDetail::bifurcationWeight(0, 50, radius, false, true, parameters) == Approx(1)); // top of trachea
	CHECK(cx::AirwayWallDetail::bifurcationWeight(50, 50, radius, true, false, parameters) == Approx(1)); // end of a terminal branch
}

TEST_CASE("AirwayWallDetail: rings are deterministic and cover the branch with the given pitch", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	cx::AirwayWallDetailParameters parameters;
	std::vector<cx::AirwayRing> rings = cx::AirwayWallDetail::createRings(100, 1, 7, parameters);
	std::vector<cx::AirwayRing> again = cx::AirwayWallDetail::createRings(100, 1, 7, parameters);
	std::vector<cx::AirwayRing> otherSeed = cx::AirwayWallDetail::createRings(100, 1, 8, parameters);

	REQUIRE(rings.size() == again.size());
	REQUIRE(rings.size() > 15);
	CHECK(rings.front().center <= 0);
	double coveredLength = rings.back().center + parameters.ringPitch*(1 + parameters.ringPitchVariation);
	CHECK(coveredLength >= 100);
	CHECK(rings[3].center != Approx(otherSeed[3].center));
	for(size_t i = 0; i < rings.size(); ++i)
	{
		CHECK(rings[i].center == again[i].center);
		CHECK(rings[i].width >= parameters.ringWidth*(1 - parameters.ringWidthVariation));
		CHECK(rings[i].width <= parameters.ringWidth*(1 + parameters.ringWidthVariation));
		if(i > 0)
		{
			double pitch = rings[i].center - rings[i-1].center;
			CHECK(pitch >= parameters.ringPitch*(1 - parameters.ringPitchVariation) - 1e-9);
			CHECK(pitch <= parameters.ringPitch*(1 + parameters.ringPitchVariation) + 1e-9);
		}
	}
}

TEST_CASE("AirwayWallDetail: ring profile is a raised cosine ridge with breaks", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	cx::AirwayRing ring;
	ring.center = 10;
	ring.width = 3;
	std::vector<cx::AirwayRing> rings(1, ring);
	CHECK(cx::AirwayWallDetail::ringProfile(10, 1, rings) == Approx(1));
	CHECK(cx::AirwayWallDetail::ringProfile(10.75, 1, rings) == Approx(0.5));
	CHECK(cx::AirwayWallDetail::ringProfile(11.6, 1, rings) == Approx(0));
	CHECK(cx::AirwayWallDetail::ringProfile(5, 1, rings) == Approx(0));

	rings[0].hasBreak = true;
	rings[0].breakTheta = 2;
	rings[0].breakHalfWidth = 0.3;
	CHECK(cx::AirwayWallDetail::ringProfile(10, 2, rings) == Approx(0));
	CHECK(cx::AirwayWallDetail::ringProfile(10, 2.5, rings) == Approx(1));
}

TEST_CASE("AirwayWallDetail: membranous wall only in trachea and main bronchi", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	CHECK(cx::AirwayWallDetail::hasMembranousWall(1));
	CHECK(cx::AirwayWallDetail::hasMembranousWall(2));
	CHECK_FALSE(cx::AirwayWallDetail::hasMembranousWall(3));
	CHECK_FALSE(cx::AirwayWallDetail::hasMembranousWall(0));
}

TEST_CASE("AirwayWallDetail: membranous folds only in the posterior sector", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	cx::AirwayWallDetailParameters parameters;
	CHECK(cx::AirwayWallDetail::membranousFolds(0, 8, parameters) == Approx(parameters.foldAmplitude));
	CHECK(std::abs(cx::AirwayWallDetail::membranousFolds(parameters.foldSpacing/2/8, 8, parameters) - (0)) < 1e-9);
	CHECK(cx::AirwayWallDetail::membranousFolds(M_PI, 8, parameters) == Approx(0));
}

TEST_CASE("AirwayWallDetail: theta is zero posterior and positive to the patient's left in the trachea", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	SECTION("Mesh in reference space")
	{
		checkTracheaParametrization(cx::Transform3D::Identity());
	}
	SECTION("Mesh in a rotated and translated data space")
	{
		cx::Transform3D rMd = cx::createTransformTranslate(cx::Vector3D(-166, -292, -250))*cx::createTransformRotateZ(M_PI/3)*cx::createTransformRotateX(0.4);
		checkTracheaParametrization(rMd);
	}
}

TEST_CASE("AirwayWallDetail: detailed mesh has rings anteriorly, a smooth membranous wall posteriorly and point colors", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	cx::Transform3D rMd = cx::Transform3D::Identity();
	vtkPolyDataPtr tube = createTube_d(rMd);
	cx::AirwayWallDetailParameters parameters;
	parameters.surfaceSmoothing = 0;

	vtkPolyDataPtr detailed = cx::AirwayWallDetail::createDetailedMesh(tube, rMd, createTrachea_r(), parameters);
	vtkPolyDataPtr again = cx::AirwayWallDetail::createDetailedMesh(tube, rMd, createTrachea_r(), parameters);

	REQUIRE(detailed->GetNumberOfPoints() == tube->GetNumberOfPoints());
	REQUIRE(detailed->GetPointData()->GetScalars());
	CHECK(detailed->GetPointData()->GetScalars()->GetNumberOfComponents() == 3);
	CHECK(detailed->GetPointData()->GetNormals());
	vtkDataArray* carinaHighlight = detailed->GetPointData()->GetArray(cx::AirwayWallDetail::carinaHighlightArrayName());
	REQUIRE(carinaHighlight);
	CHECK(carinaHighlight->GetRange()[1] == 0); // a trachea without bifurcations has no carina

	double maxAnteriorDepth = 0;
	double maxPosteriorDepth = 0;
	for(vtkIdType i = 0; i < detailed->GetNumberOfPoints(); ++i)
	{
		cx::Vector3D p(detailed->GetPoint(i));
		double depth = tubeRadius - std::sqrt(p[0]*p[0] + p[1]*p[1]); // inward displacement
		CHECK(depth >= -1e-5); // vtkPoints are single precision
		double theta = std::atan2(p[0], p[1]);
		if(std::abs(theta) > 2.5)
		{
			maxAnteriorDepth = std::max(maxAnteriorDepth, depth);
		}
		if(std::abs(theta) < 0.5)
		{
			maxPosteriorDepth = std::max(maxPosteriorDepth, depth);
		}
	}
	CHECK(countDifferences(detailed, again) == 0);
	CHECK(maxAnteriorDepth == Approx(parameters.ringAmplitude).epsilon(0.05));
	CHECK(maxPosteriorDepth <= parameters.foldAmplitude + 1e-5);
	CHECK(maxPosteriorDepth > 0);
}

namespace
{
cx::BranchPtr createStraightBranch_r(cx::Vector3D start, cx::Vector3D direction, int points)
{
	Eigen::MatrixXd positions(3, points);
	for(int i = 0; i < points; ++i)
		positions.col(i) = Eigen::Vector3d(start + direction*i);
	cx::BranchPtr branch(new cx::Branch());
	branch->setPositions(positions);
	branch->setRadius(Eigen::VectorXd::Constant(points, tubeRadius));
	return branch;
}

void addChild(cx::BranchListPtr branches, cx::BranchPtr parent, cx::BranchPtr child)
{
	parent->addChildBranch(child);
	child->setParentBranch(parent);
	branches->addBranch(child);
}

/** The tube's centerline in three generations, from divisions with short side branches going out of the tube along +x */
cx::BranchListPtr createThreeGenerations_r()
{
	cx::BranchListPtr branches(new cx::BranchList());
	cx::BranchPtr generation1 = createStraightBranch_r(cx::Vector3D(0, 0, tubeLength), cx::Vector3D(0, 0, -1), 34); // z 100 to 67
	branches->addBranch(generation1);
	cx::BranchPtr generation2 = createStraightBranch_r(cx::Vector3D(0, 0, 66), cx::Vector3D(0, 0, -1), 33); // z 66 to 34
	addChild(branches, generation1, generation2);
	addChild(branches, generation1, createStraightBranch_r(cx::Vector3D(1, 0, 67), cx::Vector3D(1, 0, 0), 30));
	cx::BranchPtr generation3 = createStraightBranch_r(cx::Vector3D(0, 0, 33), cx::Vector3D(0, 0, -1), 34); // z 33 to 0
	addChild(branches, generation2, generation3);
	addChild(branches, generation2, createStraightBranch_r(cx::Vector3D(1, 0, 34), cx::Vector3D(1, 0, 0), 30));
	return branches;
}
}

TEST_CASE("AirwayWallDetail: beyond the main bronchi the rings go all around the airway", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	cx::Transform3D rMd = cx::Transform3D::Identity();
	vtkPolyDataPtr tube = createTube_d(rMd);
	cx::AirwayWallDetailParameters parameters;
	parameters.surfaceSmoothing = 0;
	parameters.carinaSharpening = 0;

	vtkPolyDataPtr detailed = cx::AirwayWallDetail::createDetailedMesh(tube, rMd, createThreeGenerations_r(), parameters);

	REQUIRE(detailed->GetNumberOfPoints() == tube->GetNumberOfPoints());
	double maxPosteriorDepth = 0;
	int posteriorPoints = 0;
	for(vtkIdType i = 0; i < detailed->GetNumberOfPoints(); ++i)
	{
		cx::Vector3D p(detailed->GetPoint(i));
		double theta = std::atan2(p[0], p[1]);
		if(p[2] > 5 && p[2] < 25 && std::abs(theta) < 0.5) // posterior, in generation 3 away from the division
		{
			CHECK(arrayValue(detailed, cx::AirwayWallDetail::generationArrayName(), i) == 3);
			maxPosteriorDepth = std::max(maxPosteriorDepth, tubeRadius - std::sqrt(p[0]*p[0] + p[1]*p[1]));
			++posteriorPoints;
		}
	}
	REQUIRE(posteriorPoints > 0);
	CHECK(maxPosteriorDepth == Approx(cx::AirwayWallDetail::generationWeight(3)*parameters.ringAmplitude).epsilon(0.1));
}

TEST_CASE("AirwayWallDetail: an empty airway wall mesh gives an empty detailed mesh", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	vtkPolyDataPtr empty = vtkPolyDataPtr::New();
	vtkPolyDataPtr detailed = cx::AirwayWallDetail::createDetailedMesh(empty, cx::Transform3D::Identity(), createTrachea_r(), cx::AirwayWallDetailParameters());
	REQUIRE(detailed);
	CHECK(detailed->GetNumberOfPoints() == 0);
}

namespace
{
const double bendRadius = 40.0;
const double bendAngle = 2.0*M_PI/3.0;
const double bendTop = 100.0;

/** Centerline that starts going inferior (-z) and bends towards posterior (+y), through the anterior-posterior direction at 90 degrees */
cx::Vector3D bendPosition(double phi)
{
	return cx::Vector3D(0, bendRadius*(1.0 - std::cos(phi)), bendTop - bendRadius*std::sin(phi));
}
cx::Vector3D bendTangent(double phi)
{
	return cx::Vector3D(0, std::sin(phi), -std::cos(phi));
}
cx::Vector3D bendNormal(double phi)
{
	return cx::Vector3D(0, std::cos(phi), std::sin(phi));
}

/** Tube around the bent centerline. The first point of each ring is on the +x side, which is perpendicular to the bend all along. */
vtkPolyDataPtr createBentTube_d(int numberOfRings, int numberOfSides)
{
	vtkPointsPtr points = vtkPointsPtr::New();
	for(int i = 0; i < numberOfRings; ++i)
	{
		double phi = bendAngle*i/(numberOfRings - 1);
		for(int j = 0; j < numberOfSides; ++j)
		{
			double angle = 2.0*M_PI*j/numberOfSides;
			cx::Vector3D p = bendPosition(phi) + tubeRadius*(std::cos(angle)*cx::Vector3D::UnitX() + std::sin(angle)*bendNormal(phi));
			points->InsertNextPoint(p.data());
		}
	}
	vtkCellArrayPtr polys = vtkCellArrayPtr::New();
	for(int i = 0; i < numberOfRings - 1; ++i)
	{
		for(int j = 0; j < numberOfSides; ++j)
		{
			vtkIdType a = i*numberOfSides + j;
			vtkIdType b = i*numberOfSides + (j + 1)%numberOfSides;
			vtkIdType triangle1[3] = {a, b, a + numberOfSides};
			vtkIdType triangle2[3] = {b, b + numberOfSides, a + numberOfSides};
			polys->InsertNextCell(3, triangle1);
			polys->InsertNextCell(3, triangle2);
		}
	}
	vtkPolyDataPtr retval = vtkPolyDataPtr::New();
	retval->SetPoints(points);
	retval->SetPolys(polys);
	return retval;
}

cx::BranchListPtr createBentBranch_r()
{
	const int samples = 85;
	Eigen::MatrixXd positions(3, samples);
	Eigen::MatrixXd orientations(3, samples);
	for(int i = 0; i < samples; ++i)
	{
		double phi = bendAngle*i/(samples - 1);
		positions.col(i) = Eigen::Vector3d(bendPosition(phi));
		orientations.col(i) = Eigen::Vector3d(bendTangent(phi));
	}
	cx::BranchPtr branch(new cx::Branch());
	branch->setPositions(positions);
	branch->setOrientations(orientations);
	branch->setRadius(Eigen::VectorXd::Constant(samples, tubeRadius));
	cx::BranchListPtr retval(new cx::BranchList());
	retval->addBranch(branch);
	return retval;
}
}

TEST_CASE("AirwayWallDetail: theta turns smoothly where an airway turns through the anterior-posterior direction", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	const int numberOfRings = 241;
	const int numberOfSides = 36;
	cx::Transform3D rMd = cx::Transform3D::Identity();
	cx::AirwayWallDetailParameters parameters;
	parameters.surfaceSmoothing = 0;
	parameters.ringAmplitude = 0;
	vtkPolyDataPtr detailed = cx::AirwayWallDetail::createDetailedMesh(createBentTube_d(numberOfRings, numberOfSides), rMd, createBentBranch_r(), parameters);
	REQUIRE(detailed->GetNumberOfPoints() == numberOfRings*numberOfSides);

	// The +x side, perpendicular to the bend all along
	std::vector<double> thetas;
	for(int i = 0; i < numberOfRings; ++i)
	{
		double phi = bendAngle*i/(numberOfRings - 1);
		vtkIdType id = findClosestPoint(detailed, bendPosition(phi) + tubeRadius*cx::Vector3D::UnitX());
		thetas.push_back(arrayValue(detailed, cx::AirwayWallDetail::thetaArrayName(), id));
	}
	double maxJump = 0;
	for(size_t i = 1; i < thetas.size(); ++i)
	{
		maxJump = std::max(maxJump, std::abs(std::remainder(thetas[i] - thetas[i-1], 2.0*M_PI)));
	}
	// Posterior is on the other side after the turn through anterior-posterior: half a round, spread over the part where
	// posterior is poorly defined. A jump of a quarter round where posterior was replaced by left was visible as a seam.
	CHECK(maxJump < 0.5);
	CHECK(std::abs(std::remainder(thetas.back() - thetas.front(), 2.0*M_PI)) == Approx(M_PI).epsilon(0.03));

	// Posterior is theta = 0 at the start, where the airway runs inferior: the +x side, the patient's left, is at +90 degrees
	CHECK(thetas.front() == Approx(M_PI/2).epsilon(0.03));
}

TEST_CASE("AirwayWallDetail: corrugations of the segmented surface are smoothed", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	cx::Transform3D rMd = cx::Transform3D::Identity();
	double corrugation = 0.3;
	vtkPolyDataPtr tube = createTube_d(rMd, corrugation);
	cx::AirwayWallDetailParameters parameters;
	parameters.ringAmplitude = 0;
	parameters.foldAmplitude = 0;

	vtkPolyDataPtr detailed = cx::AirwayWallDetail::createDetailedMesh(tube, rMd, createTrachea_r(), parameters);

	double minRadius = std::numeric_limits<double>::max();
	double maxRadius = 0;
	for(vtkIdType i = 0; i < detailed->GetNumberOfPoints(); ++i)
	{
		cx::Vector3D p(detailed->GetPoint(i));
		if(p[2] > 20 && p[2] < 80)
		{
			double radius = std::sqrt(p[0]*p[0] + p[1]*p[1]);
			minRadius = std::min(minRadius, radius);
			maxRadius = std::max(maxRadius, radius);
		}
	}
	double remainingCorrugation = maxRadius - minRadius;
	double meanRadius = (maxRadius + minRadius)/2;
	CHECK(remainingCorrugation < 0.2*2*corrugation);
	CHECK(meanRadius == Approx(tubeRadius).epsilon(0.01));
}

TEST_CASE("AirwayWallDetail: detailed mesh stores the version that made it, also after save and load", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	cx::Transform3D rMd = cx::Transform3D::Identity();
	vtkPolyDataPtr tube = createTube_d(rMd);
	vtkPolyDataPtr detailed = cx::AirwayWallDetail::createDetailedMesh(tube, rMd, createTrachea_r());

	vtkSmartPointer<vtkPolyDataWriter> writer = vtkSmartPointer<vtkPolyDataWriter>::New();
	writer->SetInputData(detailed);
	writer->WriteToOutputStringOn();
	writer->Write();
	vtkSmartPointer<vtkPolyDataReader> reader = vtkSmartPointer<vtkPolyDataReader>::New();
	reader->ReadFromInputStringOn();
	reader->SetInputString(writer->GetOutputStdString());
	reader->Update();

	CHECK(cx::AirwayWallDetail::getVersion(tube) == 0);
	CHECK(cx::AirwayWallDetail::getVersion(detailed) == cx::AirwayWallDetail::currentVersion());
	CHECK(cx::AirwayWallDetail::getVersion(reader->GetOutput()) == cx::AirwayWallDetail::currentVersion());
	CHECK(cx::AirwayWallDetail::currentVersion() > 0);
}

TEST_CASE("AirwayWallDetail: smoothing does not shrink thin peripheral airways", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	cx::Transform3D rMd = cx::Transform3D::Identity();
	double radius = 1.0;
	double corrugation = 0.1;
	vtkPolyDataPtr tube = createTube_d(rMd, corrugation, radius, 16); // about the 0.4 mm resolution of the airway wall mesh

	cx::AirwayWallDetailParameters parameters;
	parameters.ringAmplitude = 0;
	parameters.foldAmplitude = 0;

	vtkPolyDataPtr detailed = cx::AirwayWallDetail::createDetailedMesh(tube, rMd, createTrachea_r(radius), parameters);

	double sum = 0;
	int count = 0;
	for(vtkIdType i = 0; i < detailed->GetNumberOfPoints(); ++i)
	{
		cx::Vector3D p(detailed->GetPoint(i));
		if(p[2] > 20 && p[2] < 80)
		{
			sum += std::sqrt(p[0]*p[0] + p[1]*p[1]);
			++count;
		}
	}
	REQUIRE(count > 0);
	double meanRadius = sum/count;
	CHECK(meanRadius == Approx(radius).epsilon(0.03));
}

namespace
{
/** Thin tube along z from 100 to 0, flared where it leaves a division at z = 66, as a child airway leaving its parent */
vtkPolyDataPtr createFlaredTube_d(double radius, double flare, double flareLength)
{
	const int numberOfRings = 401;
	const int numberOfSides = 16;
	vtkPointsPtr points = vtkPointsPtr::New();
	for(int i = 0; i < numberOfRings; ++i)
	{
		double z = tubeLength*i/(numberOfRings - 1);
		double fromDivision = 66.0 - z;
		double r = radius*(1.0 + ((fromDivision >= 0) ? flare*std::exp(-fromDivision/flareLength) : flare));
		for(int j = 0; j < numberOfSides; ++j)
		{
			double angle = 2.0*M_PI*j/numberOfSides;
			points->InsertNextPoint(r*std::cos(angle), r*std::sin(angle), z);
		}
	}
	vtkCellArrayPtr polys = vtkCellArrayPtr::New();
	for(int i = 0; i < numberOfRings - 1; ++i)
	{
		for(int j = 0; j < numberOfSides; ++j)
		{
			vtkIdType a = i*numberOfSides + j;
			vtkIdType b = i*numberOfSides + (j + 1)%numberOfSides;
			vtkIdType triangle1[3] = {a, b, a + numberOfSides};
			vtkIdType triangle2[3] = {b, b + numberOfSides, a + numberOfSides};
			polys->InsertNextCell(3, triangle1);
			polys->InsertNextCell(3, triangle2);
		}
	}
	vtkPolyDataPtr retval = vtkPolyDataPtr::New();
	retval->SetPoints(points);
	retval->SetPolys(polys);
	return retval;
}

/** Mean radius of the wall between z0 and z1 */
double meanRadius(vtkPolyDataPtr polyData, double z0, double z1)
{
	double sum = 0;
	int count = 0;
	for(vtkIdType i = 0; i < polyData->GetNumberOfPoints(); ++i)
	{
		cx::Vector3D p(polyData->GetPoint(i));
		if(p[2] > z0 && p[2] < z1)
		{
			sum += std::sqrt(p[0]*p[0] + p[1]*p[1]);
			++count;
		}
	}
	return count ? sum/count : 0.0;
}
}

TEST_CASE("AirwayWallDetail: thin airways keep an even radius where the centerline radius is too small in places", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	// In thin airways the centerline radius is often too small, so that the wall is beyond maxDistanceFactor times it in places
	cx::Transform3D rMd = cx::Transform3D::Identity();
	double radius = 1.0;
	vtkPolyDataPtr tube = createTube_d(rMd, 0.1, radius, 16);
	cx::AirwayWallDetailParameters parameters;
	parameters.ringAmplitude = 0;
	parameters.foldAmplitude = 0;
	cx::BranchListPtr branches = createTrachea_r(radius);
	cx::BranchPtr branch = branches->getBranches()[0];
	Eigen::VectorXd centerlineRadius = branch->getRadius();
	for(int i = 0; i < centerlineRadius.size(); ++i)
		centerlineRadius(i) = ((i/3) % 2) ? radius : 0.6*radius/parameters.maxDistanceFactor; // too small every other 3 mm
	branch->setRadius(centerlineRadius);

	vtkPolyDataPtr detailed = cx::AirwayWallDetail::createDetailedMesh(tube, rMd, branches, parameters);

	// Mean radius of each mm along the airway
	std::map<int, std::pair<double, int> > rings;
	for(vtkIdType i = 0; i < detailed->GetNumberOfPoints(); ++i)
	{
		cx::Vector3D p(detailed->GetPoint(i));
		if(p[2] > 20 && p[2] < 80)
		{
			std::pair<double, int>& ring = rings[int(p[2])];
			ring.first += std::sqrt(p[0]*p[0] + p[1]*p[1]);
			ring.second += 1;
		}
	}
	double minRadius = 1e6;
	double maxRadius = 0;
	for(std::map<int, std::pair<double, int> >::iterator iter = rings.begin(); iter != rings.end(); ++iter)
	{
		double mean = iter->second.first/iter->second.second;
		minRadius = std::min(minRadius, mean);
		maxRadius = std::max(maxRadius, mean);
	}
	double variation = maxRadius - minRadius;
	CHECK(variation < 0.03*radius);
	double meanDeviation = std::abs(meanRadius(detailed, 20, 80) - radius);
	CHECK(meanDeviation < 0.03*radius);
}

TEST_CASE("AirwayWallDetail: a thin flared airway after a division is not made wider than it is", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	double radius = 1.0;
	cx::AirwayWallDetailParameters parameters;
	parameters.ringAmplitude = 0;
	parameters.foldAmplitude = 0;
	parameters.carinaSharpening = 0;
	cx::BranchListPtr branches = createThreeGenerations_r();
	for(cx::BranchPtr branch : branches->getBranches())
		branch->setRadius(Eigen::VectorXd::Constant(branch->getPositions().cols(), radius));
	vtkPolyDataPtr tube = createFlaredTube_d(radius, 1.0, 1.0);
	vtkPolyDataPtr detailed = cx::AirwayWallDetail::createDetailedMesh(tube, cx::Transform3D::Identity(), branches, parameters);

	// The smoothing rounds the flare off, but the airway after it must not get wider than it is
	for(double distance : {1.0, 2.0, 3.0, 4.0, 5.0, 7.0, 10.0, 20.0})
	{
		CAPTURE(distance);
		double z = 66.0 - distance;
		double before = meanRadius(tube, z - 0.25, z + 0.25);
		double after = meanRadius(detailed, z - 0.25, z + 0.25);
		CHECK(after < before + 0.03*radius);
		if(distance >= 5.0)
		{
			double deviation = std::abs(after - before);
			CHECK(deviation < 0.03*radius);
		}
	}
}

TEST_CASE("AirwayWallDetail: thin airways don't shrink where the centerline radius is much too small all along", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	cx::Transform3D rMd = cx::Transform3D::Identity();
	double radius = 1.0;
	cx::AirwayWallDetailParameters parameters;
	parameters.ringAmplitude = 0;
	parameters.foldAmplitude = 0;
	for(double centerlineRadius : {0.3, 0.35, 0.4})
	{
		CAPTURE(centerlineRadius);
		vtkPolyDataPtr detailed = cx::AirwayWallDetail::createDetailedMesh(createTube_d(rMd, 0.1, radius, 16), rMd, createTrachea_r(centerlineRadius), parameters);
		double deviation = std::abs(meanRadius(detailed, 20, 80) - radius);
		CHECK(deviation < 0.03*radius);
	}
}

TEST_CASE("AirwayWallDetail: pits in the segmented wall are limited, the rest of the wall is kept", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	cx::Transform3D rMd = cx::Transform3D::Identity();
	vtkPolyDataPtr tube = createTube_d(rMd);
	double pitDepth = 3.0;
	vtkPoints* points = tube->GetPoints();
	for(vtkIdType i = 0; i < tube->GetNumberOfPoints(); ++i) // a pit about 1.5 mm wide, anteriorly at z = 50
	{
		cx::Vector3D p(points->GetPoint(i));
		double radius = std::sqrt(p[0]*p[0] + p[1]*p[1]);
		cx::Vector3D pitCenter(0, -tubeRadius, 50);
		if((p - pitCenter).length() < 0.8)
		{
			points->SetPoint(i, cx::Vector3D(p[0]*(radius + pitDepth)/radius, p[1]*(radius + pitDepth)/radius, p[2]).data());
		}
	}
	cx::AirwayWallDetailParameters parameters;
	parameters.ringAmplitude = 0;
	parameters.foldAmplitude = 0;
	parameters.surfaceSmoothing = 0;

	vtkPolyDataPtr detailed = cx::AirwayWallDetail::createDetailedMesh(tube, rMd, createTrachea_r(), parameters);

	double maxRadius = 0;
	double minRadius = std::numeric_limits<double>::max();
	for(vtkIdType i = 0; i < detailed->GetNumberOfPoints(); ++i)
	{
		cx::Vector3D p(detailed->GetPoint(i));
		double radius = std::sqrt(p[0]*p[0] + p[1]*p[1]);
		maxRadius = std::max(maxRadius, radius);
		minRadius = std::min(minRadius, radius);
	}
	double tolerance = std::max(parameters.radiusFilterTolerance, parameters.radiusFilterRelativeTolerance*tubeRadius);
	CHECK(maxRadius <= tubeRadius + tolerance + 1e-4);
	CHECK(minRadius == Approx(tubeRadius).epsilon(1e-4));
}

TEST_CASE("AirwayWallDetail: points split at sharp edges are merged, so the detailed wall has no seams", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	cx::Transform3D rMd = cx::Transform3D::Identity();
	vtkPolyDataPtr tube = createTube_d(rMd);
	// Split the tube along a seam, as vtkPolyDataNormals does at sharp edges
	const int numberOfSides = 72;
	vtkPointsPtr points = vtkPointsPtr::New();
	points->DeepCopy(tube->GetPoints());
	vtkCellArrayPtr polys = vtkCellArrayPtr::New();
	vtkIdType numberOfRings = tube->GetNumberOfPoints()/numberOfSides;
	for(vtkIdType i = 0; i < numberOfRings; ++i)
	{
		points->InsertNextPoint(tube->GetPoint(i*numberOfSides)); // duplicate of the first point of ring i
	}
	for(vtkIdType i = 0; i < numberOfRings - 1; ++i)
	{
		for(int j = 0; j < numberOfSides; ++j)
		{
			vtkIdType a = i*numberOfSides + j;
			bool seam = (j == numberOfSides - 1);
			vtkIdType b = seam ? tube->GetNumberOfPoints() + i : a + 1;
			vtkIdType c = seam ? tube->GetNumberOfPoints() + i + 1 : a + numberOfSides + 1;
			vtkIdType triangle1[3] = {a, b, a + numberOfSides};
			vtkIdType triangle2[3] = {b, c, a + numberOfSides};
			polys->InsertNextCell(3, triangle1);
			polys->InsertNextCell(3, triangle2);
		}
	}
	vtkPolyDataPtr splitTube = vtkPolyDataPtr::New();
	splitTube->SetPoints(points);
	splitTube->SetPolys(polys);

	vtkPolyDataPtr detailed = cx::AirwayWallDetail::createDetailedMesh(splitTube, rMd, createTrachea_r());

	vtkSmartPointer<vtkFeatureEdges> boundaries = vtkSmartPointer<vtkFeatureEdges>::New();
	boundaries->SetInputData(detailed);
	boundaries->BoundaryEdgesOn();
	boundaries->FeatureEdgesOff();
	boundaries->NonManifoldEdgesOff();
	boundaries->ManifoldEdgesOff();
	boundaries->Update();
	CHECK(boundaries->GetOutput()->GetNumberOfCells() == 2*numberOfSides); // only the two open ends of the tube
}

TEST_CASE("AirwayWallDetail: the blunt carina between two child airways is made sharp, the rest of the wall is kept", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	const double angle = bifurcationAngle;
	cx::BranchListPtr branches = createBifurcation_r();

	// Points on a blunt carina hump below the bifurcation (h distally, w towards child A), and on other walls
	cx::Transform3D rMd = cx::createTransformRotateZ(0.3)*cx::createTransformTranslate(cx::Vector3D(10, 20, 30));
	cx::Transform3D dMr = rMd.inverse();
	cx::Vector3D distal(0, 0, -1);
	cx::Vector3D across(1, 0, 0);
	vtkPointsPtr points = vtkPointsPtr::New();
	for(double w = -4; w <= 4.01; w += 0.5)
	{
		for(double z = -1; z <= 1.01; z += 1)
		{
			cx::Vector3D p_r = (12 + w*w/4)*distal + w*across + z*cx::Vector3D(0, 1, 0);
			points->InsertNextPoint(dMr.coord(p_r).data());
		}
	}
	cx::Vector3D tip_r = 12*distal;
	cx::Vector3D flank_r = 13*distal + 2*across;
	cx::Vector3D outerWall_r = 13*distal + (13*std::tan(angle) + 3)*across;
	cx::Vector3D farDistal_r = 30*distal + 1*across;
	cx::Vector3D parentWall_r = cx::Vector3D(0, 0, 20) + 6*across;
	vtkIdType tip = points->InsertNextPoint(dMr.coord(tip_r).data());
	vtkIdType flank = points->InsertNextPoint(dMr.coord(flank_r).data());
	vtkIdType outerWall = points->InsertNextPoint(dMr.coord(outerWall_r).data());
	vtkIdType farDistal = points->InsertNextPoint(dMr.coord(farDistal_r).data());
	vtkIdType parentWall = points->InsertNextPoint(dMr.coord(parentWall_r).data());
	vtkPolyDataPtr polyData_d = vtkPolyDataPtr::New();
	polyData_d->SetPoints(points);

	cx::AirwayWallDetail::sharpenCarinas(polyData_d, rMd, branches);

	cx::Vector3D sharpenedFlank_r = rMd.coord(cx::Vector3D(polyData_d->GetPoint(flank)));
	CHECK(cx::dot(sharpenedFlank_r, across) > 0);
	CHECK(cx::dot(sharpenedFlank_r, across) < 0.7*cx::dot(flank_r, across)); // compressed towards the middle of the carina
	CHECK(cx::dot(sharpenedFlank_r - flank_r, distal) < 0); // the carina is extended proximally
	cx::Vector3D sharpenedTip_r = rMd.coord(cx::Vector3D(polyData_d->GetPoint(tip)));
	CHECK(std::abs(cx::dot(sharpenedTip_r - tip_r, distal) - (-0.3*4.0)) < 1e-4); // by carinaExtension times the child radius
	CHECK((sharpenedTip_r - tip_r - cx::dot(sharpenedTip_r - tip_r, distal)*distal).length() < 1e-4);
	CHECK((rMd.coord(cx::Vector3D(polyData_d->GetPoint(outerWall))) - outerWall_r).length() < 1e-4);
	CHECK((rMd.coord(cx::Vector3D(polyData_d->GetPoint(farDistal))) - farDistal_r).length() < 1e-4);
	CHECK((rMd.coord(cx::Vector3D(polyData_d->GetPoint(parentWall))) - parentWall_r).length() < 1e-4);
}

TEST_CASE("AirwayWallDetail: the carina ridge is highlighted out to the outer wall, falling off fast across it and distally", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	cx::BranchListPtr branches = createBifurcation_r();
	cx::Transform3D rMd = cx::createTransformRotateZ(0.3)*cx::createTransformTranslate(cx::Vector3D(10, 20, 30));
	cx::Transform3D dMr = rMd.inverse();
	cx::Vector3D distal(0, 0, -1);
	cx::Vector3D across(1, 0, 0);
	vtkPointsPtr points = vtkPointsPtr::New();
	auto add = [&](cx::Vector3D p_r) { return points->InsertNextPoint(dMr.coord(p_r).data()); };
	// The carina tip 12 mm distal to the bifurcation. Child radius 4: the highlight fades out within 2 mm across and 6 mm distally.
	vtkIdType tip = add(12*distal);
	vtkIdType nearTip = add(12.06*distal + 0.5*across);
	vtkIdType halfway = add(12.25*distal + 1.0*across);
	vtkIdType flank = add(13*distal + 2.5*across);
	vtkIdType alongRidge = add(12*distal + 1.5*cx::Vector3D(0, 1, 0));
	vtkIdType ridgeEnd = add(9*distal + 3.2*cx::Vector3D(0, 1, 0)); // the ridge curves proximally towards the outer wall
	vtkIdType beyondRidgeEnd = add(9*distal + 4.5*cx::Vector3D(0, 1, 0));
	vtkIdType distalOnRidge = add(15*distal);
	vtkIdType farDistal = add(19*distal);
	vtkIdType parentWall = add(cx::Vector3D(0, 0, 20) + 6*across);
	vtkPolyDataPtr polyData_d = vtkPolyDataPtr::New();
	polyData_d->SetPoints(points);

	cx::AirwayWallDetail::addCarinaHighlight(polyData_d, rMd, branches);

	REQUIRE(polyData_d->GetPointData()->GetArray(cx::AirwayWallDetail::carinaHighlightArrayName()));
	auto highlight = [&](vtkIdType i) { return arrayValue(polyData_d, cx::AirwayWallDetail::carinaHighlightArrayName(), i); };
	CHECK(highlight(tip) == Approx(1.0));
	CHECK(highlight(alongRidge) == Approx(1.0));
	CHECK(highlight(nearTip) > 0.9);
	CHECK(highlight(nearTip) < 1.0);
	CHECK(highlight(halfway) > 0.4); // a gradual fade across the ridge
	CHECK(highlight(halfway) < 0.8);
	CHECK(highlight(flank) == 0);
	CHECK(highlight(ridgeEnd) > 0.5);
	CHECK(highlight(beyondRidgeEnd) == 0);
	CHECK(highlight(distalOnRidge) > 0.4);
	CHECK(highlight(distalOnRidge) < 0.9);
	CHECK(highlight(farDistal) == 0);
	CHECK(highlight(parentWall) == 0);
}

TEST_CASE("AirwayWallDetail: carinas are sharpened where an airway divides into three", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	// Parent along -z to the division at the origin, three children in the xz plane: 40 degrees to each side and straight on, in r-space
	const double angle = 40.0*M_PI/180.0;
	Eigen::MatrixXd parentPositions(3, 61);
	for(int i = 0; i < parentPositions.cols(); ++i)
	{
		parentPositions.col(i) = Eigen::Vector3d(0, 0, 60 - i);
	}
	cx::BranchPtr parent(new cx::Branch());
	parent->setPositions(parentPositions);
	parent->setRadius(Eigen::VectorXd::Constant(parentPositions.cols(), 6.0));
	cx::BranchListPtr branches(new cx::BranchList());
	branches->addBranch(parent);
	for(double childAngle : {-angle, 0.0, angle})
	{
		cx::Vector3D direction(std::sin(childAngle), 0, -std::cos(childAngle));
		Eigen::MatrixXd positions(3, 41);
		for(int i = 0; i < positions.cols(); ++i)
		{
			positions.col(i) = Eigen::Vector3d(direction*(i + 1));
		}
		cx::BranchPtr child(new cx::Branch());
		child->setPositions(positions);
		child->setRadius(Eigen::VectorXd::Constant(positions.cols(), 3.0));
		child->setParentBranch(parent);
		parent->addChildBranch(child);
		branches->addBranch(child);
	}

	// Points on a blunt carina hump between the middle child and the one to the +x side
	cx::Vector3D distal = cx::Vector3D(std::sin(angle/2), 0, -std::cos(angle/2));
	cx::Vector3D across = cx::Vector3D(std::cos(angle/2), 0, std::sin(angle/2)); // towards the +x child
	vtkPointsPtr points = vtkPointsPtr::New();
	for(double w = -2; w <= 2.01; w += 0.5)
	{
		for(double z = -1; z <= 1.01; z += 1)
		{
			cx::Vector3D p = (9 + w*w/4)*distal + w*across + z*cx::Vector3D(0, 1, 0);
			points->InsertNextPoint(p.data());
		}
	}
	cx::Vector3D flank = 10*distal + 1.5*across;
	vtkIdType flankId = points->InsertNextPoint(flank.data());
	vtkPolyDataPtr polyData = vtkPolyDataPtr::New();
	polyData->SetPoints(points);

	cx::AirwayWallDetail::sharpenCarinas(polyData, cx::Transform3D::Identity(), branches);

	cx::Vector3D sharpenedFlank(polyData->GetPoint(flankId));
	CHECK(cx::dot(sharpenedFlank, across) > 0);
	CHECK(cx::dot(sharpenedFlank, across) < 0.7*cx::dot(flank, across)); // compressed towards the middle of the carina
}

TEST_CASE("AirwayWallDetail: a joint where the parent has only one child is not a bifurcation", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	cx::Transform3D rMd = cx::Transform3D::Identity();
	vtkPolyDataPtr tube_d = createTube_d(rMd);
	cx::AirwayWallDetail::addParametrization(tube_d, rMd, createTracheaWithJoint_r());

	vtkIdType atJoint = findClosestPoint(tube_d, cx::Vector3D(0, tubeRadius, 50));
	vtkIdType belowJoint = findClosestPoint(tube_d, cx::Vector3D(0, tubeRadius, 30));
	CHECK(arrayValue(tube_d, cx::AirwayWallDetail::bifurcationWeightArrayName(), atJoint) == Approx(1));
	CHECK(arrayValue(tube_d, cx::AirwayWallDetail::bifurcationWeightArrayName(), belowJoint) == Approx(1));
	// The arc length continues through the joint, so the rings run on across it
	CHECK(arrayValue(tube_d, cx::AirwayWallDetail::branchIdArrayName(), belowJoint) == 1);
	CHECK(std::abs(arrayValue(tube_d, cx::AirwayWallDetail::sArrayName(), belowJoint) - 70) < 1e-3);
}

TEST_CASE("AirwayWallDetail: the radius filter sees the wall on both sides of a joint that is not a bifurcation", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	// A 1.5 mm long bulge in the wall just after the joint at z = 50, in the lower branch only. Seen from that branch alone,
	// half of the neighbourhood is the bulge itself and it would be kept. The wall above the joint shows that it is a bulge.
	cx::Transform3D rMd = cx::Transform3D::Identity();
	vtkPolyDataPtr tube = createTube_d(rMd);
	const double bulgeRadius = tubeRadius + 1.5;
	vtkPoints* points = tube->GetPoints();
	for(vtkIdType i = 0; i < tube->GetNumberOfPoints(); ++i)
	{
		cx::Vector3D p(points->GetPoint(i));
		if(p[2] > 48.3 && p[2] < 49.9)
		{
			double radius = std::sqrt(p[0]*p[0] + p[1]*p[1]);
			points->SetPoint(i, cx::Vector3D(p[0]*bulgeRadius/radius, p[1]*bulgeRadius/radius, p[2]).data());
		}
	}
	cx::AirwayWallDetailParameters parameters;
	parameters.ringAmplitude = 0;
	parameters.foldAmplitude = 0;
	parameters.surfaceSmoothing = 0;

	vtkPolyDataPtr detailed = cx::AirwayWallDetail::createDetailedMesh(tube, rMd, createTracheaWithJoint_r(), parameters);

	double maxRadius = 0;
	for(vtkIdType i = 0; i < detailed->GetNumberOfPoints(); ++i)
	{
		cx::Vector3D p(detailed->GetPoint(i));
		maxRadius = std::max(maxRadius, std::sqrt(p[0]*p[0] + p[1]*p[1]));
	}
	double tolerance = std::max(parameters.radiusFilterTolerance, parameters.radiusFilterRelativeTolerance*tubeRadius);
	CHECK(maxRadius <= tubeRadius + tolerance + 1e-4);
}

namespace
{
/** The tube of createTube_d, with quads or triangle strips instead of triangles */
vtkPolyDataPtr createTubeWithCells_d(bool strips)
{
	const int numberOfSides = 72;
	vtkPolyDataPtr tube = createTube_d(cx::Transform3D::Identity());
	int numberOfRings = int(tube->GetNumberOfPoints()/numberOfSides);
	vtkCellArrayPtr cells = vtkCellArrayPtr::New();
	for(int i = 0; i < numberOfRings - 1; ++i)
	{
		std::vector<vtkIdType> strip;
		for(int j = 0; j <= numberOfSides; ++j)
		{
			vtkIdType a = i*numberOfSides + j%numberOfSides;
			vtkIdType b = i*numberOfSides + (j + 1)%numberOfSides;
			vtkIdType quad[4] = {a, b, b + numberOfSides, a + numberOfSides};
			if(!strips && j < numberOfSides)
			{
				cells->InsertNextCell(4, quad);
			}
			strip.push_back(a);
			strip.push_back(a + numberOfSides);
		}
		if(strips)
		{
			cells->InsertNextCell(vtkIdType(strip.size()), strip.data());
		}
	}
	vtkPolyDataPtr retval = vtkPolyDataPtr::New();
	retval->SetPoints(tube->GetPoints());
	if(strips)
	{
		retval->SetStrips(cells);
	}
	else
	{
		retval->SetPolys(cells);
	}
	return retval;
}

/** The largest distance from a point of the mesh to the closest point of the reference. The detailed mesh has the points in another order. */
double maxDistanceToClosestPoint(vtkPolyDataPtr polyData, vtkPolyDataPtr reference)
{
	vtkSmartPointer<vtkStaticPointLocator> locator = vtkSmartPointer<vtkStaticPointLocator>::New();
	locator->SetDataSet(reference);
	locator->BuildLocator();
	double retval = 0;
	for(vtkIdType i = 0; i < polyData->GetNumberOfPoints(); ++i)
	{
		cx::Vector3D p(polyData->GetPoint(i));
		vtkIdType closest = locator->FindClosestPoint(p.data());
		retval = std::max(retval, (p - cx::Vector3D(reference->GetPoint(closest))).length());
	}
	return retval;
}

bool allPointsFinite(vtkPolyDataPtr polyData)
{
	bool retval = true;
	for(vtkIdType i = 0; i < polyData->GetNumberOfPoints(); ++i)
	{
		cx::Vector3D p(polyData->GetPoint(i));
		retval = retval && std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2]);
	}
	return retval;
}
}

TEST_CASE("AirwayWallDetail: a cancelled build gives an empty mesh, checked between the steps", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	cx::Transform3D rMd = cx::Transform3D::Identity();
	int checks = 0;
	std::function<bool()> cancelAfterTwoSteps = [&checks]() { return ++checks > 2; };
	vtkPolyDataPtr cancelled = cx::AirwayWallDetail::createDetailedMesh(createTube_d(rMd), rMd, createTrachea_r(), cx::AirwayWallDetailParameters(), cancelAfterTwoSteps);
	REQUIRE(cancelled);
	CHECK(cancelled->GetNumberOfPoints() == 0);
	CHECK(cx::AirwayWallDetail::getVersion(cancelled) == 0);
	CHECK(checks == 4); // before the first three steps, and once more after the build

	std::function<bool()> notCancelled = []() { return false; };
	vtkPolyDataPtr built = cx::AirwayWallDetail::createDetailedMesh(createTube_d(rMd), rMd, createTrachea_r(), cx::AirwayWallDetailParameters(), notCancelled);
	CHECK(built->GetNumberOfPoints() > 0);
	CHECK(cx::AirwayWallDetail::getVersion(built) == cx::AirwayWallDetail::currentVersion());
}

TEST_CASE("AirwayWallDetail: without branches the wall is kept, with colors and normals", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	cx::Transform3D rMd = cx::Transform3D::Identity();
	cx::AirwayWallDetailParameters parameters;
	parameters.surfaceSmoothing = 0;
	vtkPolyDataPtr tube = createTube_d(rMd);
	for(cx::BranchListPtr branches : {cx::BranchListPtr(), cx::BranchListPtr(new cx::BranchList())})
	{
		vtkPolyDataPtr detailed = cx::AirwayWallDetail::createDetailedMesh(tube, rMd, branches, parameters);
		REQUIRE(detailed->GetNumberOfPoints() == tube->GetNumberOfPoints());
		CHECK(detailed->GetPointData()->GetScalars());
		CHECK(detailed->GetPointData()->GetNormals());
		CHECK(maxDistanceToClosestPoint(detailed, tube) < 1e-5);
	}
}

TEST_CASE("AirwayWallDetail: a branch without radius gives a detailed mesh without coordinates that are not numbers", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	cx::Transform3D rMd = cx::Transform3D::Identity();
	cx::BranchListPtr branches = createTrachea_r();
	branches->getBranches()[0]->setRadius(Eigen::VectorXd());
	vtkPolyDataPtr detailed = cx::AirwayWallDetail::createDetailedMesh(createTube_d(rMd), rMd, branches);
	CHECK(detailed->GetNumberOfPoints() > 0);
	CHECK(allPointsFinite(detailed));
}

TEST_CASE("AirwayWallDetail: quads and triangle strips give the same detailed mesh as triangles", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	cx::Transform3D rMd = cx::Transform3D::Identity();
	cx::AirwayWallDetailParameters parameters;
	parameters.surfaceSmoothing = 0; // which depends on the triangles
	vtkPolyDataPtr fromTriangles = cx::AirwayWallDetail::createDetailedMesh(createTube_d(rMd), rMd, createTrachea_r(), parameters);
	for(bool strips : {false, true})
	{
		vtkPolyDataPtr detailed = cx::AirwayWallDetail::createDetailedMesh(createTubeWithCells_d(strips), rMd, createTrachea_r(), parameters);
		REQUIRE(detailed->GetNumberOfPoints() == fromTriangles->GetNumberOfPoints());
		CHECK(detailed->GetNumberOfPolys() == fromTriangles->GetNumberOfPolys());
		CHECK(detailed->GetNumberOfStrips() == 0);
		CHECK(maxDistanceToClosestPoint(detailed, fromTriangles) < 1e-5);
	}
}

TEST_CASE("AirwayWallDetail: no shrinkage compensation distance gives the medians, not coordinates that are not numbers", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	cx::Transform3D rMd = cx::Transform3D::Identity();
	cx::AirwayWallDetailParameters parameters;
	parameters.shrinkageCompensationDistance = 0;
	vtkPolyDataPtr detailed = cx::AirwayWallDetail::createDetailedMesh(createTube_d(rMd, 0.3), rMd, createTrachea_r(), parameters);
	CHECK(detailed->GetNumberOfPoints() > 0);
	CHECK(allPointsFinite(detailed));
}

TEST_CASE("AirwayWallDetail: theta turns smoothly across a joint that is not a division, where the airway runs anterior-posterior", "[unit][org.custusx.filter.airwaysfromcenterline]")
{
	// The bent airway of the test above, split into two branches just after it runs anterior-posterior
	cx::BranchPtr whole = createBentBranch_r()->getBranches()[0];
	const int split = 64;
	Eigen::MatrixXd positions = whole->getPositions();
	Eigen::MatrixXd orientations = whole->getOrientations();
	cx::BranchPtr upper(new cx::Branch());
	upper->setPositions(positions.leftCols(split));
	upper->setOrientations(orientations.leftCols(split));
	upper->setRadius(Eigen::VectorXd::Constant(split, tubeRadius));
	cx::BranchPtr lower(new cx::Branch());
	lower->setPositions(positions.rightCols(positions.cols() - split));
	lower->setOrientations(orientations.rightCols(positions.cols() - split));
	lower->setRadius(Eigen::VectorXd::Constant(positions.cols() - split, tubeRadius));
	upper->addChildBranch(lower);
	lower->setParentBranch(upper);
	cx::BranchListPtr branches(new cx::BranchList());
	branches->addBranch(upper);
	branches->addBranch(lower);

	const int numberOfRings = 241;
	vtkPolyDataPtr tube = createBentTube_d(numberOfRings, 36);
	cx::AirwayWallDetail::addParametrization(tube, cx::Transform3D::Identity(), branches);
	double maxJump = 0;
	double previous = 0;
	for(int i = 0; i < numberOfRings; ++i)
	{
		double phi = bendAngle*i/(numberOfRings - 1);
		double theta = arrayValue(tube, cx::AirwayWallDetail::thetaArrayName(), findClosestPoint(tube, bendPosition(phi) + tubeRadius*cx::Vector3D::UnitX()));
		maxJump = (i > 0) ? std::max(maxJump, std::abs(std::remainder(theta - previous, 2.0*M_PI))) : 0.0;
		previous = theta;
	}
	CHECK(maxJump < 0.5);
}

} // namespace cxtest
