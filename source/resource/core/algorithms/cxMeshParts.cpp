/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "cxMeshParts.h"

#include <cmath>
#include <QRegularExpression>
#include <vtkCellLocator.h>
#include <vtkCleanPolyData.h>
#include <vtkDataArray.h>
#include <vtkIdList.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>
#include <vtkPolyDataConnectivityFilter.h>
#include "cxMesh.h"
#include "cxMeshPropertyData.h"
#include "cxPatientModelService.h"
#include "cxProperty.h"
#include "cxRegistrationTransform.h"

namespace cx
{

namespace
{
vtkPolyDataPtr clean(vtkPolyDataPtr polyData)
{
	vtkSmartPointer<vtkCleanPolyData> cleaner = vtkSmartPointer<vtkCleanPolyData>::New();
	cleaner->SetInputData(polyData);
	cleaner->Update();
	return cleaner->GetOutput();
}

/** The region id of the part closest to the point, or -1 if no part is within maxDistance. */
int findRegion(vtkPolyDataPtr polyData, Vector3D point, double maxDistance, int* regions)
{
	vtkSmartPointer<vtkPolyDataConnectivityFilter> connectivity = vtkSmartPointer<vtkPolyDataConnectivityFilter>::New();
	connectivity->SetInputData(polyData);
	connectivity->SetExtractionModeToAllRegions();
	connectivity->ColorRegionsOn();
	connectivity->Update();
	vtkPolyDataPtr labeled = connectivity->GetOutput();
	*regions = connectivity->GetNumberOfExtractedRegions();

	int retval = -1;
	if (labeled->GetNumberOfCells() > 0)
	{
		vtkSmartPointer<vtkCellLocator> locator = vtkSmartPointer<vtkCellLocator>::New();
		locator->SetDataSet(labeled);
		locator->BuildLocator();
		double closest[3];
		vtkIdType cellId = -1;
		int subId = 0;
		double distance2 = 0;
		locator->FindClosestPoint(point.data(), closest, cellId, subId, distance2);
		vtkDataArray* regionIds = labeled->GetPointData()->GetArray("RegionId");
		if (cellId >= 0 && regionIds && std::sqrt(distance2) <= maxDistance)
		{
			vtkSmartPointer<vtkIdList> pointIds = vtkSmartPointer<vtkIdList>::New();
			labeled->GetCellPoints(cellId, pointIds);
			retval = int(regionIds->GetTuple1(pointIds->GetId(0)));
		}
	}
	return retval;
}

vtkPolyDataPtr extractRegions(vtkPolyDataPtr polyData, int region, int regions, bool keep)
{
	vtkSmartPointer<vtkPolyDataConnectivityFilter> connectivity = vtkSmartPointer<vtkPolyDataConnectivityFilter>::New();
	connectivity->SetInputData(polyData);
	connectivity->SetExtractionModeToSpecifiedRegions();
	for (int i = 0; i < regions; ++i)
	{
		if ((i == region) == keep)
		{
			connectivity->AddSpecifiedRegion(i);
		}
	}
	connectivity->Update();
	return clean(connectivity->GetOutput());
}

void copyProperties(MeshPtr from, MeshPtr to)
{
	const std::vector<PropertyPtr>& source = from->getProperties().mProperties;
	const std::vector<PropertyPtr>& target = to->getProperties().mProperties;
	for (unsigned i = 0; i < source.size() && i < target.size(); ++i)
	{
		target[i]->setValueFromVariant(source[i]->getValueAsVariant());
	}
}
}

vtkPolyDataPtr selectConnectedPart(vtkPolyDataPtr polyData, Vector3D point_d, bool keep, double maxDistance)
{
	vtkPolyDataPtr retval;
	if (polyData)
	{
		vtkPolyDataPtr cleaned = clean(polyData);
		int regions = 0;
		int region = findRegion(cleaned, point_d, maxDistance, &regions);
		if (region >= 0)
		{
			retval = extractRegions(cleaned, region, regions, keep);
		}
	}
	return retval;
}

MeshPtr createMeshPart(PatientModelServicePtr patientModel, MeshPtr mesh, Vector3D point_r, bool keep, double maxDistance)
{
	MeshPtr retval;
	vtkPolyDataPtr part = mesh ? selectConnectedPart(mesh->getVtkPolyData(), mesh->get_rMd().inv().coord(point_r), keep, maxDistance) : vtkPolyDataPtr();
	if (part && part->GetNumberOfCells() > 0)
	{
		QString uid = mesh->getUid().remove(QRegularExpression("_part\\d+$"));
		QString name = mesh->getName().remove(QRegularExpression(" part\\d*$"));
		retval = patientModel->createSpecificData<Mesh>(uid + "_part%1", name + " part%1");
		retval->setVtkPolyData(part);
		copyProperties(mesh, retval);
		retval->get_rMd_History()->setParentSpace(mesh->getParentSpace());
		retval->get_rMd_History()->setRegistration(mesh->get_rMd());
	}
	return retval;
}

} // namespace cx
