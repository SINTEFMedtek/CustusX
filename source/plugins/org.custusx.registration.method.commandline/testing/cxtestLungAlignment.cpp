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
	retval->AllocateScalars(chest.isUnsigned ? VTK_UNSIGNED_SHORT : VTK_SHORT, 1);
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
