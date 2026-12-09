/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "catch.hpp"
#include <random>
#include <cmath>
#include <vtkImageData.h>
#include <vtkPointData.h>
#include "cxLungAlignment.h"
#include "cxTypeConversions.h"
#include "vtkForwardDeclarations.h"

namespace
{
struct Chest
{
	cx::Vector3D size = cx::Vector3D(400, 300, 320); ///< mm covered
	cx::Vector3D spacing = cx::Vector3D(2, 2, 3);
	cx::Vector3D lungs_d = cx::Vector3D(200, 150, 160); ///< Center of the lungs in the volume
	cx::Vector3D lungRadii = cx::Vector3D(60, 80, 110);
	bool hasLungs = true;
	bool hasTable = true;
	double noise = 0; ///< HU
	bool isUnsigned = false; ///< Stored shifted by 1024
	bool shiftedAsSigned = false; ///< With isUnsigned: shifted by 1024, but stored as signed, like the Elastix output of unsigned data
	double secondLungsZ = -1; ///< z of a second pair of lungs, none if negative
};

bool insideEllipsoid(cx::Vector3D p, cx::Vector3D center, cx::Vector3D radii)
{
	cx::Vector3D d = (p - center).array() / radii.array();
	return d.squaredNorm() < 1;
}

double getValue(const Chest& chest, cx::Vector3D p)
{
	double retval = -1000;
	cx::Vector3D body(chest.lungs_d[0], chest.lungs_d[1], 0);
	bool inBody = ((cx::Vector3D(p[0], p[1], 0) - body).array() / cx::Vector3D(170, 120, 1).array()).matrix().squaredNorm() < 1;
	if (inBody)
	{
		retval = 40;
	}
	cx::Vector3D radii = chest.lungRadii;
	bool inLungs = insideEllipsoid(p, chest.lungs_d + cx::Vector3D(-75, 0, 0), radii) || insideEllipsoid(p, chest.lungs_d + cx::Vector3D(75, 0, 0), radii);
	cx::Vector3D second_d(chest.lungs_d[0], chest.lungs_d[1], chest.secondLungsZ);
	bool inSecondLungs = insideEllipsoid(p, second_d + cx::Vector3D(-75, 0, 0), radii) || insideEllipsoid(p, second_d + cx::Vector3D(75, 0, 0), radii);
	inLungs = inLungs || ((chest.secondLungsZ >= 0) && inSecondLungs);
	if (chest.hasLungs && inLungs)
	{
		retval = -850;
	}
	double tableTop = chest.lungs_d[1] + 130;
	bool inTable = chest.hasTable && (std::abs(p[0] - chest.lungs_d[0]) < 180) && (p[1] > tableTop) && (p[1] < tableTop + 40);
	if (inTable)
	{
		bool inShell = (p[1] < tableTop + 4) || (p[1] > tableTop + 36) || (std::abs(p[0] - chest.lungs_d[0]) > 176);
		retval = inShell ? 300 : -850;
	}
	return retval;
}

vtkImageDataPtr createChest(const Chest& chest)
{
	vtkImageDataPtr retval = vtkImageDataPtr::New();
	int dims[3];
	for (int i = 0; i < 3; ++i)
	{
		dims[i] = int(chest.size[i] / chest.spacing[i]);
	}
	retval->SetDimensions(dims);
	retval->SetSpacing(chest.spacing.data());
	retval->AllocateScalars((chest.isUnsigned && !chest.shiftedAsSigned) ? VTK_UNSIGNED_SHORT : VTK_SHORT, 1);
	std::mt19937 generator(1);
	std::normal_distribution<double> noise(0, std::max(chest.noise, 0.001));
	for (int k = 0; k < dims[2]; ++k)
	{
		for (int j = 0; j < dims[1]; ++j)
		{
			for (int i = 0; i < dims[0]; ++i)
			{
				cx::Vector3D p = cx::Vector3D(i, j, k).array() * chest.spacing.array();
				double value = getValue(chest, p) + ((chest.noise > 0) ? noise(generator) : 0);
				retval->SetScalarComponentFromDouble(i, j, k, 0, std::max(-1024.0, value) + (chest.isUnsigned ? 1024 : 0));
			}
		}
	}
	return retval;
}

vtkImageDataPtr shiftExtent(vtkImageDataPtr data, int offset)
{
	int extent[6];
	data->GetExtent(extent);
	double* spacing = data->GetSpacing();
	double* origin = data->GetOrigin();
	vtkImageDataPtr retval = vtkImageDataPtr::New();
	retval->SetExtent(extent[0] + offset, extent[1] + offset, extent[2] + offset, extent[3] + offset, extent[4] + offset, extent[5] + offset);
	retval->SetSpacing(spacing);
	retval->SetOrigin(origin[0] - offset * spacing[0], origin[1] - offset * spacing[1], origin[2] - offset * spacing[2]);
	retval->GetPointData()->SetScalars(data->GetPointData()->GetScalars());
	return retval;
}
}

TEST_CASE("LungAlignment: the lungs of a thorax CT are found in a whole-body CT with a shifted table position", "[unit][org.custusx.registration.method.commandline]")
{
	Chest thorax;
	Chest wholeBody;
	wholeBody.size = cx::Vector3D(500, 360, 1500);
	wholeBody.spacing = cx::Vector3D(4, 4, 5);
	wholeBody.lungs_d = cx::Vector3D(250, 180, 1150);
	wholeBody.noise = 60;
	cx::Transform3D thorax_rMd = cx::Transform3D::Identity();
	cx::Transform3D wholeBody_rMd = cx::createTransformTranslate(cx::Vector3D(15, -10, -620));

	cx::Vector3D translation(0, 0, 0);
	REQUIRE(cx::LungAlignment::findTranslation(createChest(thorax), thorax_rMd, createChest(wholeBody), wholeBody_rMd, &translation));

	cx::Vector3D expected = wholeBody_rMd.coord(wholeBody.lungs_d) - thorax_rMd.coord(thorax.lungs_d);
	INFO("Found " + qstring_cast(translation).toStdString() + ", expected " + qstring_cast(expected).toStdString());
	CHECK((translation - expected).norm() < 10);
}

TEST_CASE("LungAlignment: lungs are matched also when one CT cuts the top of the lungs, and they are shorter in the other", "[unit][org.custusx.registration.method.commandline]")
{
	Chest thorax;
	thorax.size = cx::Vector3D(400, 300, 240);
	thorax.lungs_d = cx::Vector3D(200, 150, 140);
	Chest wholeBody;
	wholeBody.size = cx::Vector3D(500, 360, 1200);
	wholeBody.spacing = cx::Vector3D(4, 4, 3);
	wholeBody.lungs_d = cx::Vector3D(250, 180, 800);
	wholeBody.lungRadii = cx::Vector3D(60, 80, 95);
	wholeBody.noise = 80;
	cx::Transform3D wholeBody_rMd = cx::createTransformTranslate(cx::Vector3D(0, 30, 300));

	cx::Vector3D translation(0, 0, 0);
	REQUIRE(cx::LungAlignment::findTranslation(createChest(thorax), cx::Transform3D::Identity(), createChest(wholeBody), wholeBody_rMd, &translation));

	cx::Vector3D expected = wholeBody_rMd.coord(wholeBody.lungs_d) - thorax.lungs_d;
	INFO("Found " + qstring_cast(translation).toStdString() + ", expected " + qstring_cast(expected).toStdString());
	CHECK((translation - expected).norm() < 25);
}

TEST_CASE("LungAlignment: lungs are found in CTs stored as unsigned values", "[unit][org.custusx.registration.method.commandline]")
{
	Chest thorax;
	thorax.isUnsigned = true;
	Chest shifted = thorax;
	cx::Transform3D shifted_rMd = cx::createTransformTranslate(cx::Vector3D(0, 0, 100));
	cx::Vector3D translation(0, 0, 0);
	REQUIRE(cx::LungAlignment::findTranslation(createChest(thorax), cx::Transform3D::Identity(), createChest(shifted), shifted_rMd, &translation));
	CHECK((translation - cx::Vector3D(0, 0, 100)).norm() < 5);
}

TEST_CASE("LungAlignment: lungs are found in CTs shifted by 1024 but stored as signed values", "[unit][org.custusx.registration.method.commandline]")
{
	Chest thorax;
	thorax.isUnsigned = true;
	thorax.shiftedAsSigned = true;
	vtkImageDataPtr image = createChest(thorax);
	cx::Vector3D translation(0, 0, 0);
	cx::Transform3D shifted_rMd = cx::createTransformTranslate(cx::Vector3D(0, 0, 100));
	REQUIRE(cx::LungAlignment::findTranslation(image, cx::Transform3D::Identity(), image, shifted_rMd, &translation));
	CHECK((translation - cx::Vector3D(0, 0, 100)).norm() < 5);
	CHECK(cx::LungAlignment::getOverlap(image, cx::Transform3D::Identity(), image, cx::Transform3D::Identity()).measured);
}

TEST_CASE("LungAlignment: no translation is found for a volume whose slices are not axial", "[unit][org.custusx.registration.method.commandline]")
{
	Chest thorax;
	cx::Vector3D translation(0, 0, 0);
	cx::Transform3D sagittal = cx::createTransformRotateY(M_PI / 2);
	CHECK_FALSE(cx::LungAlignment::findTranslation(createChest(thorax), cx::Transform3D::Identity(), createChest(thorax), sagittal, &translation));
}

TEST_CASE("LungAlignment: no translation is found without lungs", "[unit][org.custusx.registration.method.commandline]")
{
	Chest thorax;
	Chest abdomen;
	abdomen.hasLungs = false;
	cx::Vector3D translation(0, 0, 0);
	CHECK_FALSE(cx::LungAlignment::findTranslation(createChest(thorax), cx::Transform3D::Identity(), createChest(abdomen), cx::Transform3D::Identity(), &translation));
}

TEST_CASE("LungAlignment: the lungs are found also in a volume whose extent doesn't start at 0", "[unit][org.custusx.registration.method.commandline]")
{
	Chest thorax;
	Chest wholeBody;
	wholeBody.size = cx::Vector3D(500, 360, 1500);
	wholeBody.spacing = cx::Vector3D(4, 4, 5);
	wholeBody.lungs_d = cx::Vector3D(250, 180, 1150);
	cx::Transform3D wholeBody_rMd = cx::createTransformTranslate(cx::Vector3D(15, -10, -620));
	vtkImageDataPtr shifted = shiftExtent(createChest(wholeBody), 20);
	REQUIRE(shifted->GetExtent()[0] == 20);

	cx::Vector3D translation(0, 0, 0);
	REQUIRE(cx::LungAlignment::findTranslation(createChest(thorax), cx::Transform3D::Identity(), shifted, wholeBody_rMd, &translation));
	cx::Vector3D expected = wholeBody_rMd.coord(wholeBody.lungs_d) - thorax.lungs_d;
	INFO("Found " + qstring_cast(translation).toStdString() + ", expected " + qstring_cast(expected).toStdString());
	CHECK((translation - expected).norm() < 25);
}

namespace
{
std::map<int, double> createBump(int first, int length, double height = 1)
{
	std::map<int, double> retval;
	for (int i = 0; i < length; ++i)
	{
		retval[first + i] = height * std::sin(M_PI * (i + 0.5) / length);
	}
	return retval;
}

std::map<int, double> addAreas(std::map<int, double> areas, const std::map<int, double>& more)
{
	for (std::map<int, double>::const_iterator iter = more.begin(); iter != more.end(); ++iter)
	{
		areas[iter->first] += iter->second;
	}
	return areas;
}

Chest createWholeBody()
{
	Chest retval;
	retval.size = cx::Vector3D(400, 300, 800);
	retval.spacing = cx::Vector3D(4, 4, 5);
	retval.lungs_d = cx::Vector3D(200, 150, 400);
	retval.noise = 40;
	return retval;
}

cx::Transform3D placeLungsOn(const Chest& moving, const Chest& fixed, cx::Vector3D error)
{
	return cx::createTransformTranslate(fixed.lungs_d - moving.lungs_d + error);
}
}

TEST_CASE("LungAlignment: one lung area profile gives one correlation peak", "[unit][org.custusx.registration.method.commandline]")
{
	std::map<int, double> scores = cx::LungAlignment::getScores(createBump(0, 20), createBump(30, 20));
	CHECK(scores.at(30) == Approx(1));
	CHECK(cx::LungAlignment::getSecondPeak(scores, 30) == Approx(0));
}

TEST_CASE("LungAlignment: two equal lung areas give two equal peaks", "[unit][org.custusx.registration.method.commandline]")
{
	std::map<int, double> scores = cx::LungAlignment::getScores(createBump(0, 20), addAreas(createBump(30, 20), createBump(80, 20)));
	CHECK(scores.at(30) == Approx(scores.at(80)));
	CHECK(cx::LungAlignment::getSecondPeak(scores, 30) == Approx(scores.at(80)));
}

TEST_CASE("LungAlignment: a smaller second area gives a lower second peak", "[unit][org.custusx.registration.method.commandline]")
{
	std::map<int, double> scores = cx::LungAlignment::getScores(createBump(0, 20), addAreas(createBump(30, 20), createBump(80, 20, 0.3)));
	double second = cx::LungAlignment::getSecondPeak(scores, 30);
	CHECK(second > 0);
	CHECK(second < cx::LungAlignment::mMaxSecondPeak * scores.at(30));
}

TEST_CASE("LungAlignment: the matched share is the lung volume with lungs at the shifted bins", "[unit][org.custusx.registration.method.commandline]")
{
	std::map<int, double> areas = {{0, 1}, {1, 1}, {2, 1}, {3, 1}};
	std::map<int, double> other = {{2, 1}, {3, 1}, {4, 1}};
	CHECK(cx::LungAlignment::getMatchedShare(areas, other, 0) == Approx(0.5));
	CHECK(cx::LungAlignment::getMatchedShare(areas, other, 1) == Approx(0.75));
}

TEST_CASE("LungAlignment: lungs are not matched when another position fits almost as well", "[unit][org.custusx.registration.method.commandline]")
{
	Chest thorax;
	Chest twoLungs;
	twoLungs.size = cx::Vector3D(400, 300, 720);
	twoLungs.spacing = cx::Vector3D(4, 4, 4);
	twoLungs.lungs_d = cx::Vector3D(200, 150, 180);
	twoLungs.secondLungsZ = 540;
	cx::LungAlignment::Match match = cx::LungAlignment::match(createChest(thorax), cx::Transform3D::Identity(), createChest(twoLungs), cx::Transform3D::Identity());
	INFO(match.problem.toStdString());
	CHECK_FALSE(match.found);
	CHECK(match.lungsInBoth);
	CHECK(match.secondScore > cx::LungAlignment::mMaxSecondPeak * match.score);
}

TEST_CASE("LungAlignment: a volume without lungs is not a failed match of two chest CTs", "[unit][org.custusx.registration.method.commandline]")
{
	Chest thorax;
	Chest abdomen;
	abdomen.hasLungs = false;
	cx::LungAlignment::Match match = cx::LungAlignment::match(createChest(thorax), cx::Transform3D::Identity(), createChest(abdomen), cx::Transform3D::Identity());
	CHECK_FALSE(match.found);
	CHECK_FALSE(match.lungsInBoth);
	CHECK_FALSE(match.problem.isEmpty());
}

TEST_CASE("LungAlignment: lungs are matched in a volume whose extent does not start at 0", "[unit][org.custusx.registration.method.commandline]")
{
	Chest thorax;
	vtkImageDataPtr image = createChest(thorax);
	cx::LungAlignment::Match match = cx::LungAlignment::match(image, cx::Transform3D::Identity(), shiftExtent(image, 7), cx::Transform3D::Identity());
	INFO(match.problem.toStdString());
	REQUIRE(match.found);
	CHECK(match.moving_minus_fixed_r.norm() < 3);
	CHECK(cx::LungAlignment::getOverlap(image, cx::Transform3D::Identity(), shiftExtent(image, 7), cx::Transform3D::Identity()).getShare() > 0.95);
}

TEST_CASE("LungAlignment: the lungs overlap after a correct registration, also with other breathing", "[unit][org.custusx.registration.method.commandline]")
{
	Chest thorax;
	vtkImageDataPtr thoraxImage = createChest(thorax);
	Chest wholeBody = createWholeBody();
	cx::LungAlignment::Overlap correct = cx::LungAlignment::getOverlap(thoraxImage, cx::Transform3D::Identity(), createChest(wholeBody), placeLungsOn(wholeBody, thorax, cx::Vector3D(0, 0, 0)));
	Chest exhaled = createWholeBody();
	exhaled.lungRadii = cx::Vector3D(60, 80, 90);
	cx::LungAlignment::Overlap breathing = cx::LungAlignment::getOverlap(thoraxImage, cx::Transform3D::Identity(), createChest(exhaled), placeLungsOn(exhaled, thorax, cx::Vector3D(0, 0, 0)));

	CHECK(correct.measured);
	CHECK(correct.getShare() > 0.85);
	CHECK(breathing.getShare() > 0.7);
}

TEST_CASE("LungAlignment: the lungs overlap too little after a registration that is wrong by 10 cm", "[unit][org.custusx.registration.method.commandline]")
{
	Chest thorax;
	Chest wholeBody = createWholeBody();
	cx::LungAlignment::Overlap wrong = cx::LungAlignment::getOverlap(createChest(thorax), cx::Transform3D::Identity(), createChest(wholeBody), placeLungsOn(wholeBody, thorax, cx::Vector3D(0, 0, 100)));
	INFO("Fixed in moving " + qstring_cast(wrong.fixedInMoving).toStdString() + ", moving in fixed " + qstring_cast(wrong.movingInFixed).toStdString());
	CHECK(wrong.measured);
	CHECK(wrong.getShare() < cx::LungAlignment::mMinRegisteredOverlap);
}
