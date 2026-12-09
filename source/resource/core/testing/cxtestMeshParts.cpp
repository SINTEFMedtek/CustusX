/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "catch.hpp"

#include <vtkAppendPolyData.h>
#include <vtkPolyData.h>
#include <vtkSphereSource.h>
#include "cxMesh.h"
#include "cxMeshParts.h"
#include "cxNullDeleter.h"
#include "cxRegistrationTransform.h"
#include "cxtestPatientModelServiceMock.h"

namespace
{
vtkPolyDataPtr createSphere(cx::Vector3D center, double radius)
{
	vtkSmartPointer<vtkSphereSource> sphere = vtkSmartPointer<vtkSphereSource>::New();
	sphere->SetCenter(center.data());
	sphere->SetRadius(radius);
	sphere->Update();
	return sphere->GetOutput();
}

/** Two separate spheres: radius 10 at the origin and radius 2 at x = 50. */
vtkPolyDataPtr createTwoParts()
{
	vtkSmartPointer<vtkAppendPolyData> append = vtkSmartPointer<vtkAppendPolyData>::New();
	append->AddInputData(createSphere(cx::Vector3D(0, 0, 0), 10));
	append->AddInputData(createSphere(cx::Vector3D(50, 0, 0), 2));
	append->Update();
	return append->GetOutput();
}

double getMaxX(vtkPolyDataPtr polyData)
{
	return polyData->GetBounds()[1];
}
}

TEST_CASE("MeshParts: keeps or removes the connected part closest to the point", "[unit][resource][core]")
{
	vtkPolyDataPtr parts = createTwoParts();
	cx::Vector3D onSmall(52, 0, 0);

	vtkPolyDataPtr kept = cx::selectConnectedPart(parts, onSmall, true, 1);
	REQUIRE(kept);
	CHECK(kept->GetBounds()[0] > 47);
	CHECK(kept->GetNumberOfPoints() < parts->GetNumberOfPoints());

	vtkPolyDataPtr removed = cx::selectConnectedPart(parts, onSmall, false, 1);
	REQUIRE(removed);
	CHECK(getMaxX(removed) < 11);
	vtkIdType points = kept->GetNumberOfPoints() + removed->GetNumberOfPoints();
	CHECK(points == parts->GetNumberOfPoints());
}

TEST_CASE("MeshParts: nothing is selected when the point is farther than the max distance from the mesh", "[unit][resource][core]")
{
	CHECK_FALSE(cx::selectConnectedPart(createTwoParts(), cx::Vector3D(30, 0, 0), true, 5));
	CHECK(cx::selectConnectedPart(createTwoParts(), cx::Vector3D(30, 0, 0), true, 20));
	CHECK_FALSE(cx::selectConnectedPart(vtkPolyDataPtr(), cx::Vector3D(0, 0, 0), true, 5));
}

TEST_CASE("MeshParts: a mesh part has the display properties, parent space and position of the mesh, and the point is in reference space", "[unit][resource][core]")
{
	cxtest::PatientModelServiceMock patientModel;
	cx::PatientModelServicePtr patient(&patientModel, cx::null_deleter());
	cx::MeshPtr mesh = patient->createSpecificData<cx::Mesh>("mesh", "Vessel");
	mesh->setVtkPolyData(createTwoParts());
	mesh->setColor(QColor(10, 20, 30, 128));
	cx::Transform3D rMd = cx::createTransformTranslate(cx::Vector3D(0, 100, 0));
	mesh->get_rMd_History()->setParentSpace("image");
	mesh->get_rMd_History()->setRegistration(rMd);

	CHECK_FALSE(cx::createMeshPart(patient, mesh, cx::Vector3D(10, 0, 0), true, 1));

	cx::MeshPtr part = cx::createMeshPart(patient, mesh, cx::Vector3D(10, 100, 0), true, 1);
	REQUIRE(part);
	CHECK(part->getUid() != mesh->getUid());
	CHECK(part->getName().startsWith("Vessel part"));
	CHECK(part->getColor() == QColor(10, 20, 30, 128));
	CHECK(cx::similar(part->get_rMd(), rMd));
	CHECK(part->getParentSpace() == "image");
	CHECK(getMaxX(part->getVtkPolyData()) < 11);
	CHECK(getMaxX(mesh->getVtkPolyData()) > 51);
}

TEST_CASE("MeshParts: no mesh part is created when the only part is removed", "[unit][resource][core]")
{
	cxtest::PatientModelServiceMock patientModel;
	cx::PatientModelServicePtr patient(&patientModel, cx::null_deleter());
	cx::MeshPtr mesh = patient->createSpecificData<cx::Mesh>("mesh", "Vessel");
	mesh->setVtkPolyData(createSphere(cx::Vector3D(0, 0, 0), 10));

	CHECK_FALSE(cx::createMeshPart(patient, mesh, cx::Vector3D(10, 0, 0), false, 1));
	CHECK(cx::createMeshPart(patient, mesh, cx::Vector3D(10, 0, 0), true, 1));
}
