/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#ifndef CXLIVERMESHDEFORMER_H_
#define CXLIVERMESHDEFORMER_H_

#include "org_custusx_liver_Export.h"
#include <QString>
#include "vtkForwardDeclarations.h"
#include "cxTransform3D.h"

namespace cx
{

/**
 * Moves meshes with an Elastix deformation, using the deformation field from Transformix.
 *
 * Elastix maps points in the fixed image to the moving image, so a mesh of the moving
 * image is moved by inverting the field at each point. The field is written on a coarse
 * grid, which is enough for a smooth B-spline transform, and is much faster than
 * segmenting the deformed volume again.
 *
 * \ingroup org_custusx_liver
 */
class org_custusx_liver_EXPORT LiverMeshDeformer
{
public:
	struct Field
	{
		vtkImageDataPtr displacement; ///< Three components, in mm, with origin 0
		Transform3D physical_M_local = Transform3D::Identity(); ///< Direction and origin of the field grid
	};
	static bool writeFieldParameters(QString transformParameters, QString output, double spacing); ///< A copy that writes the field on a grid with at least this spacing (mm)
	static Field readField(QString mhdFile);
	static Vector3D getDisplacement(const Field& field, Vector3D point); ///< Trilinear, clamped to the grid
	static Vector3D invert(const Field& field, Vector3D target); ///< The point that the field maps to target
	static vtkPolyDataPtr deform(const Field& field, vtkPolyDataPtr input, Transform3D field_M_input, Transform3D output_M_field); ///< A copy with all points moved
};

} /* namespace cx */

#endif /* CXLIVERMESHDEFORMER_H_ */
