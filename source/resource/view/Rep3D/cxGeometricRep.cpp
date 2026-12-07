/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/


#include "cxGeometricRep.h"
#include "cxAirwayMucosaShader.h"

#include <vtkPolyData.h>
#include <vtkPointData.h>
#include <vtkCellData.h>
#include <vtkProperty.h>
#include <vtkActor.h>
#include <vtkRenderer.h>
#include <vtkMatrix4x4.h>
#include <vtkArrowSource.h>
#include <vtkPlane.h>

#include "cxMesh.h"
#include "cxView.h"
#include "cxLogger.h"

#include "cxTypeConversions.h"
#include "cxVtkHelperClasses.h"

namespace cx
{

GraphicalGeometric::GraphicalGeometric()
{
	m_rMrr = Transform3D::Identity();
	mGraphicalPolyDataPtr.reset(new GraphicalPolyData3D());
	mGraphicalGlyph3DDataPtr.reset(new GraphicalGlyph3DData());
}
GraphicalGeometric::~GraphicalGeometric()
{
}

void GraphicalGeometric::setMesh(MeshPtr mesh)
{
	if (mesh == mMesh)
		return;
	if (mMesh)
	{
		disconnect(mMesh.get(), &Mesh::meshChanged, this, &GraphicalGeometric::meshChangedSlot);
		disconnect(mMesh.get(), &Data::transformChanged, this, &GraphicalGeometric::transformChangedSlot);
		disconnect(mMesh.get(), &Data::clipPlanesChanged, this, &GraphicalGeometric::clipPlanesChangedSlot);
	}
	mMesh = mesh;
	if (mMesh)
	{
		connect(mMesh.get(), &Mesh::meshChanged, this, &GraphicalGeometric::meshChangedSlot);
		connect(mMesh.get(), &Data::transformChanged, this, &GraphicalGeometric::transformChangedSlot);
		connect(mMesh.get(), &Data::clipPlanesChanged, this, &GraphicalGeometric::clipPlanesChangedSlot);
		this->meshChangedSlot();
		this->transformChangedSlot();
		this->clipPlanesChangedSlot();
	}
}

//Copied from ImageMapperMonitor (used by VolumetricRep)
void GraphicalGeometric::clipPlanesChangedSlot()
{
	this->clearClipping();

	if (!mMesh)
		return;

	std::vector<vtkPlanePtr> mPlanes;
	mPlanes = mMesh->getAllClipPlanes();
	for (unsigned i=0; i<mPlanes.size(); ++i)
	{
		mGraphicalPolyDataPtr->getMapper()->AddClippingPlane(mPlanes[i]);
	}
}

void GraphicalGeometric::clearClipping()
{
	if (!mMesh)
		return;

	mGraphicalPolyDataPtr->getMapper()->RemoveAllClippingPlanes();
}

MeshPtr GraphicalGeometric::getMesh()
{
	return mMesh;
}

void GraphicalGeometric::setRenderer(vtkRendererPtr renderer)
{
	mGraphicalPolyDataPtr->setRenderer(renderer);
	mGraphicalGlyph3DDataPtr->setRenderer(renderer);
}

void GraphicalGeometric::setTransformOffset(Transform3D rMrr)
{
	m_rMrr = rMrr;
	this->transformChangedSlot();
}

namespace
{
/// RGB(A) colors as point scalars, not other point scalars such as the contour value, and no cell colors, which are used then
bool hasPointColors(vtkPolyDataPtr polyData)
{
	vtkDataArray* scalars = polyData ? polyData->GetPointData()->GetScalars() : nullptr;
	int components = scalars ? scalars->GetNumberOfComponents() : 0;
	bool hasCellColors = polyData && polyData->GetCellData()->GetScalars();
	return scalars && !hasCellColors && scalars->GetDataType() == VTK_UNSIGNED_CHAR && (components == 3 || components == 4);
}
} // namespace

void GraphicalGeometric::meshChangedSlot()
{
	mGraphicalGlyph3DDataPtr->setVisibility(mMesh->showGlyph());
	if(mMesh->showGlyph())
	{
		mGraphicalGlyph3DDataPtr->setData(mMesh->getVtkPolyData());
		mGraphicalGlyph3DDataPtr->setOrientationArray(mMesh->getOrientationArray());
		mGraphicalGlyph3DDataPtr->setColorArray(mMesh->getColorArray());
		mGraphicalGlyph3DDataPtr->setColor(mMesh->getColor().redF(), mMesh->getColor().greenF(), mMesh->getColor().blueF());
		mGraphicalGlyph3DDataPtr->setLUT(mMesh->getGlyphLUT());
		mGraphicalGlyph3DDataPtr->setScaleFactor(mMesh->getVisSize());
	}

	mMesh->updateVtkPolyDataWithTexture();
	mGraphicalPolyDataPtr->setData(mMesh->getVtkPolyData());
	mGraphicalPolyDataPtr->setTexture(mMesh->getVtkTexture());

	mGraphicalPolyDataPtr->setOpacity(1.0);
	if(mMesh->getUseColorFromPolydataScalars())
	{
		mGraphicalPolyDataPtr->setScalarVisibility(true);
		this->updateScalarMode();
	}
	else
	{
		mGraphicalPolyDataPtr->setScalarVisibility(false);
		mGraphicalPolyDataPtr->setColor(mMesh->getColor().redF(), mMesh->getColor().greenF(), mMesh->getColor().blueF());
	}
	mGraphicalPolyDataPtr->setOpacity(mMesh->getColor().alphaF());

	//Set other properties
	vtkPropertyPtr dest = mGraphicalPolyDataPtr->getProperty();
	const MeshPropertyData& src = mMesh->getProperties();

	dest->SetPointSize(src.mVisSize->getValue());
	dest->SetBackfaceCulling(src.mBackfaceCulling->getValue());
	dest->SetFrontfaceCulling(src.mFrontfaceCulling->getValue());
	dest->SetRepresentation(src.mRepresentation->getValue().toInt());
	dest->SetEdgeVisibility(src.mEdgeVisibility->getValue());
	dest->SetEdgeColor(cx::getColorAsVector3D(src.mEdgeColor->getValue()).begin());
	dest->SetAmbient(src.mAmbient->getValue());
	dest->SetDiffuse(src.mDiffuse->getValue());
	dest->SetSpecular(src.mSpecular->getValue());
	dest->SetSpecularPower(src.mSpecularPower->getValue());
    dest->SetLineWidth(src.mLineWidth->getValue());

	this->updateMucosaShader(); // after the properties, which decide if it can be used
}

/** Point colors give smooth color transitions on the detailed airway walls. Only there, so other meshes look as before. */
void GraphicalGeometric::updateScalarMode()
{
	if(mMesh->getOrganType() == otAIRWAYS_ENHANCED_DETAILED && hasPointColors(mMesh->getVtkPolyData()))
	{
		mGraphicalPolyDataPtr->setScalarModeToUsePointData();
	}
	else
	{
		mGraphicalPolyDataPtr->setScalarModeToUseCellData();
	}
}

/** The mucosa shader is for the detailed airway walls, drawn as a plain, lit surface with normals */
bool GraphicalGeometric::canUseMucosaShader() const
{
	vtkPolyDataPtr polyData = mMesh->getVtkPolyData();
	// The shader projects the vessels along the normals
	bool hasNormals = polyData && polyData->GetPointData()->GetNormals();
	// VTK's shaders for edges, wide lines and vertices leave out the shader's values, and VTK would also apply its own textures
	const MeshPropertyData& properties = mMesh->getProperties();
	vtkProperty* property = mGraphicalPolyDataPtr->getProperty();
	bool plainSurface = properties.mRepresentation->getValue().toInt() == VTK_SURFACE && !properties.mEdgeVisibility->getValue()
			&& !property->GetVertexVisibility() && polyData && !polyData->GetPointData()->GetTCoords();
	// The shader uses VTK's lighting code, which is left out without lighting or replaced by physically based rendering
	bool lit = property->GetLighting() && property->GetInterpolation() != VTK_PBR;
	return mMesh->getOrganType() == otAIRWAYS_ENHANCED_DETAILED && hasNormals && plainSurface && lit;
}

/** Blood vessels on the detailed airway walls of the virtual bronchoscopy */
void GraphicalGeometric::updateMucosaShader()
{
	vtkPolyDataPtr polyData = mMesh->getVtkPolyData();
	bool useMucosaShader = this->canUseMucosaShader();
	bool newPolyData = polyData.Get() != mMucosaShaderPolyData;
	if(useMucosaShader != mUseMucosaShader || (newPolyData && useMucosaShader))
	{
		mUseMucosaShader = useMucosaShader;
		mMucosaShaderPolyData = polyData.Get();
		if(mUseMucosaShader)
		{
			AirwayMucosaShader::apply(mGraphicalPolyDataPtr->getActor(), AirwayMucosaShaderParameters::withVideoTexture());
		}
		else
		{
			AirwayMucosaShader::remove(mGraphicalPolyDataPtr->getActor());
		}
	}
}

/**called when transform is changed
 * reset it in the prop.*/
void GraphicalGeometric::transformChangedSlot()
{
	if (!mMesh)
	{
		return;
	}

	Transform3D rrMd = mMesh->get_rMd();
	Transform3D rMd = m_rMrr * rrMd;

    mGraphicalPolyDataPtr->setUserMatrix(rMd.getVtkMatrix());
	mGraphicalGlyph3DDataPtr->setUserMatrix(rMd.getVtkMatrix());
}


//---------------------------------------------------------
//---------------------------------------------------------
//---------------------------------------------------------


GeometricRep::GeometricRep() :
	RepImpl()
{
	mGraphics.reset(new GraphicalGeometric());
}
GeometricRep::~GeometricRep()
{
}
GeometricRepPtr GeometricRep::New(const QString& uid)
{
	return wrap_new(new GeometricRep(), uid);
}

void GeometricRep::addRepActorsToViewRenderer(ViewPtr view)
{
	mGraphics->setRenderer(view->getRenderer());
}

void GeometricRep::removeRepActorsFromViewRenderer(ViewPtr view)
{
	mGraphics->setRenderer(NULL);
}

void GeometricRep::setMesh(MeshPtr mesh)
{
	mGraphics->setMesh(mesh);
}

MeshPtr GeometricRep::getMesh()
{
	return mGraphics->getMesh();
}
bool GeometricRep::hasMesh(MeshPtr mesh) const
{
	return mGraphics->getMesh() == mesh;
}

//---------------------------------------------------------
}
// namespace cx
//---------------------------------------------------------
