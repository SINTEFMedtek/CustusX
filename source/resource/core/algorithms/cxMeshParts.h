/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#ifndef CXMESHPARTS_H
#define CXMESHPARTS_H

#include "cxResourceExport.h"

#include "cxForwardDeclarations.h"
#include "cxVector3D.h"
#include "vtkForwardDeclarations.h"

namespace cx
{

/**
 * \addtogroup cx_resource_core_algorithms
 * \{
 */

/** The poly data with only the connected part closest to point_d (keep), or without it (remove).
 *  Null if no part is within maxDistance (mm) of the point. */
cxResource_EXPORT vtkPolyDataPtr selectConnectedPart(vtkPolyDataPtr polyData, Vector3D point_d, bool keep, double maxDistance);

/** A new mesh with only the connected part at point_r (keep), or without it (remove).
 *  It has the mesh properties (color, opacity, ...), parent space and position of the mesh, and is not added to the patient.
 *  A copy of a copy gets the name of the first mesh with a new number.
 *  Null if no part of the mesh is within maxDistance (mm) of the point, or if nothing is left. */
cxResource_EXPORT MeshPtr createMeshPart(PatientModelServicePtr patientModel, MeshPtr mesh, Vector3D point_r, bool keep, double maxDistance);

/**
 * \}
 */

} // namespace cx

#endif // CXMESHPARTS_H
