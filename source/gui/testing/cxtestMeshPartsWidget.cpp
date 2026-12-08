/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "catch.hpp"

#include <algorithm>
#include <vtkAppendPolyData.h>
#include <vtkPolyData.h>
#include <vtkSphereSource.h>
#include "cxActiveData.h"
#include "cxMesh.h"
#include "cxMeshPartsWidget.h"
#include "cxPatientModelService.h"
#include "cxSelectDataStringProperty.h"
#include "cxSpaceProvider.h"
#include "cxTool.h"
#include "cxTrackingService.h"
#include "cxViewGroupData.h"
#include "cxViewService.h"
#include "cxVisServices.h"
#include "cxtestSessionStorageHelper.h"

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

void moveToolTip(cx::VisServicesPtr services, cx::Vector3D point_r)
{
	cx::ToolPtr tool = services->tracking()->getManualTool();
	services->tracking()->setActiveTool(tool->getUid());
	tool->setTooltipOffset(0);
	cx::Vector3D point_pr = services->patient()->get_rMpr().inv().coord(point_r);
	tool->set_prMt(cx::createTransformTranslate(point_pr));
}

bool isShown(cx::ViewGroupDataPtr group, cx::DataPtr data)
{
	std::vector<cx::DataPtr> shown = group->getData();
	return std::find(shown.begin(), shown.end(), data) != shown.end();
}
}

TEST_CASE("MeshPartsWidget: keeps or removes the part of the active mesh at the tool tip, in a copy shown instead of it", "[unit][gui][widget]")
{
	cxtest::SessionStorageHelper helper;
	helper.createTestPatientWithData();
	cx::VisServicesPtr services = helper.getServices();
	cx::MeshPtr mesh = helper.testData.mesh1;
	vtkSmartPointer<vtkAppendPolyData> append = vtkSmartPointer<vtkAppendPolyData>::New();
	append->AddInputData(createSphere(cx::Vector3D(0, 0, 0), 10));
	append->AddInputData(createSphere(cx::Vector3D(50, 0, 0), 2));
	append->Update();
	mesh->setVtkPolyData(append->GetOutput());
	services->patient()->getActiveData()->setActive(mesh);
	cx::ViewGroupDataPtr group = services->view()->getGroup(0);
	REQUIRE(group);
	group->addData(mesh->getUid());
	cx::StringPropertyActiveDataPtr meshSelector = cx::StringPropertyActiveData::New(services->patient(), cx::Mesh::getTypeName());
	cx::MeshPartsWidget widget(meshSelector, services, NULL);

	moveToolTip(services, mesh->get_rMd().coord(cx::Vector3D(30, 0, 0)));
	CHECK_FALSE(widget.keepPart());

	moveToolTip(services, mesh->get_rMd().coord(cx::Vector3D(52, 0, 0)));
	cx::MeshPtr removed = widget.removePart();
	REQUIRE(removed);
	CHECK(services->patient()->getData(removed->getUid()));
	CHECK(isShown(group, removed));
	CHECK_FALSE(isShown(group, mesh));
	CHECK(removed->getVtkPolyData()->GetBounds()[1] < 11);

	CHECK(meshSelector->getData() == removed);

	CHECK_FALSE(widget.keepPart());
	moveToolTip(services, mesh->get_rMd().coord(cx::Vector3D(10, 0, 0)));
	cx::MeshPtr kept = widget.keepPart();
	REQUIRE(kept);
	CHECK(isShown(group, kept));
	CHECK(kept->getName().count("part") == 1);
	CHECK_FALSE(isShown(group, removed));
}
