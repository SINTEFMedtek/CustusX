/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "catch.hpp"
#include "cxAirwayMucosaShader.h"
#include <QImage>
#include <QRegularExpression>
#include <vtkSmartPointer.h>
#include <vtkSphereSource.h>
#include <vtkPolyDataNormals.h>
#include <vtkPolyData.h>
#include <vtkPointData.h>
#include <vtkFloatArray.h>
#include <vtkPolyDataMapper.h>
#include <vtkActor.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>
#include <vtkRenderWindow.h>
#include <vtkCamera.h>
#include <vtkWindowToImageFilter.h>
#include <vtkImageData.h>
#include <vtkOpenGLShaderProperty.h>
#include <vtkUniforms.h>
#include <vtkOpenGLPolyDataMapper.h>
#include <vtkOpenGLVertexBufferObject.h>
#include <cmath>

namespace cxtest
{

TEST_CASE("AirwayMucosaShader: The vessel texture is built in", "[unit][resource][visualization]")
{
	QImage image(cx::AirwayMucosaShaderParameters::builtInVideoTexture());
	CHECK(image.width() == 512);
	CHECK(image.height() == 512);

	if(qEnvironmentVariableIsEmpty("CX_VESSEL_VIDEO_TEXTURE"))
	{
		cx::AirwayMucosaShaderParameters parameters = cx::AirwayMucosaShaderParameters::withVideoTexture();
		CHECK(parameters.videoTexture == cx::AirwayMucosaShaderParameters::builtInVideoTexture());
		CHECK(parameters.videoTextureTileSize == Approx(5.0));
	}
}

namespace
{
QStringList generatedShaderCode(const cx::AirwayMucosaShaderParameters& parameters)
{
	const bool carina = parameters.carinaHighlight > 0;
	QStringList retval;
	retval << cx::AirwayMucosaShader::vertexDeclarations(carina) << cx::AirwayMucosaShader::vertexImplementation(carina)
		   << cx::AirwayMucosaShader::fragmentDeclarations(parameters) << cx::AirwayMucosaShader::fragmentImplementation(parameters)
		   << cx::AirwayMucosaShader::normalImplementation();
	return retval;
}

/** A sphere with normals and a carina highlight array, as the detailed airway walls */
vtkSmartPointer<vtkActor> createMucosaActor(double radius = 10)
{
	vtkSmartPointer<vtkSphereSource> sphere = vtkSmartPointer<vtkSphereSource>::New();
	sphere->SetRadius(radius);
	sphere->SetThetaResolution(64);
	sphere->SetPhiResolution(64);
	vtkSmartPointer<vtkPolyDataNormals> normals = vtkSmartPointer<vtkPolyDataNormals>::New();
	normals->SetInputConnection(sphere->GetOutputPort());
	normals->Update();
	vtkSmartPointer<vtkPolyData> polyData = vtkSmartPointer<vtkPolyData>::New();
	polyData->DeepCopy(normals->GetOutput());
	vtkSmartPointer<vtkFloatArray> carina = vtkSmartPointer<vtkFloatArray>::New();
	carina->SetName(cx::AirwayMucosaShader::carinaHighlightArrayName());
	carina->SetNumberOfTuples(polyData->GetNumberOfPoints());
	carina->Fill(0.5);
	polyData->GetPointData()->AddArray(carina);
	vtkSmartPointer<vtkPolyDataMapper> mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
	mapper->SetInputData(polyData);
	vtkSmartPointer<vtkActor> actor = vtkSmartPointer<vtkActor>::New();
	actor->SetMapper(mapper);
	actor->GetProperty()->SetColor(0.86, 0.44, 0.33);
	return actor;
}

double renderCenterBrightness(vtkSmartPointer<vtkActor> actor)
{
	vtkSmartPointer<vtkRenderer> renderer = vtkSmartPointer<vtkRenderer>::New();
	renderer->SetBackground(0, 0, 0);
	renderer->AddActor(actor);
	renderer->GetActiveCamera()->SetPosition(0, 0, 50);
	renderer->GetActiveCamera()->SetFocalPoint(0, 0, 0);
	renderer->ResetCameraClippingRange();
	vtkSmartPointer<vtkRenderWindow> renderWindow = vtkSmartPointer<vtkRenderWindow>::New();
	renderWindow->SetOffScreenRendering(true);
	renderWindow->SetSize(100, 100);
	renderWindow->AddRenderer(renderer);
	renderWindow->Render();
	vtkSmartPointer<vtkWindowToImageFilter> grabber = vtkSmartPointer<vtkWindowToImageFilter>::New();
	grabber->SetInput(renderWindow);
	grabber->Update();
	double retval = grabber->GetOutput()->GetScalarComponentAsDouble(50, 50, 0, 0);
	renderWindow->Finalize();
	return retval;
}

/** Adds a renderer with another, plain actor of the mesh of the actor. It is drawn first, and later renderers clear the window over it. */
void addOtherMapperOfMesh(vtkSmartPointer<vtkRenderWindow> renderWindow, vtkSmartPointer<vtkActor> actor, double distance)
{
	vtkSmartPointer<vtkPolyDataMapper> otherMapper = vtkSmartPointer<vtkPolyDataMapper>::New();
	otherMapper->SetInputData(vtkPolyData::SafeDownCast(actor->GetMapper()->GetInput()));
	vtkSmartPointer<vtkActor> other = vtkSmartPointer<vtkActor>::New();
	other->SetMapper(otherMapper);
	vtkSmartPointer<vtkRenderer> otherRenderer = vtkSmartPointer<vtkRenderer>::New();
	otherRenderer->AddActor(other);
	otherRenderer->GetActiveCamera()->SetPosition(0, distance, 0);
	otherRenderer->GetActiveCamera()->SetFocalPoint(0, 0, 0);
	otherRenderer->ResetCameraClippingRange();
	renderWindow->AddRenderer(otherRenderer);
}

/** Renderer with the actor seen from outside, at distance along +z */
vtkSmartPointer<vtkRenderer> createRendererFromOutside(vtkSmartPointer<vtkActor> actor, double distance)
{
	vtkSmartPointer<vtkRenderer> retval = vtkSmartPointer<vtkRenderer>::New();
	retval->SetBackground(0, 0, 0);
	retval->AddActor(actor);
	retval->GetActiveCamera()->SetPosition(0, 0, distance);
	retval->GetActiveCamera()->SetFocalPoint(0, 0, 0);
	retval->GetActiveCamera()->SetViewAngle(20);
	retval->ResetCameraClippingRange();
	return retval;
}

vtkSmartPointer<vtkImageData> grabImage(vtkSmartPointer<vtkRenderWindow> renderWindow)
{
	vtkSmartPointer<vtkWindowToImageFilter> grabber = vtkSmartPointer<vtkWindowToImageFilter>::New();
	grabber->SetInput(renderWindow);
	grabber->Update();
	vtkSmartPointer<vtkImageData> retval = vtkSmartPointer<vtkImageData>::New();
	retval->DeepCopy(grabber->GetOutput());
	return retval;
}

/** Renders the actor seen from outside, returns the image. Optionally renders once before the shader is applied,
 *  and draws another, plain actor of the same mesh first in the same window, which shares the buffers of the mesh. */
vtkSmartPointer<vtkImageData> renderImage(vtkSmartPointer<vtkActor> actor, bool drawBeforeApply, double distance, bool otherMapperOfMesh = false)
{
	vtkSmartPointer<vtkRenderWindow> renderWindow = vtkSmartPointer<vtkRenderWindow>::New();
	if(otherMapperOfMesh)
	{
		addOtherMapperOfMesh(renderWindow, actor, distance);
	}
	vtkSmartPointer<vtkRenderer> renderer = createRendererFromOutside(actor, distance);
	renderWindow->SetOffScreenRendering(true);
	renderWindow->SetSize(100, 100);
	renderWindow->AddRenderer(renderer);
	if(drawBeforeApply)
	{
		renderWindow->Render();
	}
	cx::AirwayMucosaShaderParameters parameters = cx::AirwayMucosaShaderParameters::withVideoTexture();
	parameters.videoTextureTileSize = 30; // visible on the large sphere
	cx::AirwayMucosaShader::apply(actor, parameters);
	renderWindow->Render();
	vtkSmartPointer<vtkImageData> retval = grabImage(renderWindow);
	renderWindow->Finalize();
	return retval;
}

double meanDifference(vtkImageData* a, vtkImageData* b)
{
	int dims[3];
	a->GetDimensions(dims);
	double sum = 0;
	for(int y = 0; y < dims[1]; ++y)
	{
		for(int x = 0; x < dims[0]; ++x)
		{
			for(int c = 0; c < 3; ++c)
			{
				sum += std::abs(a->GetScalarComponentAsDouble(x, y, 0, c) - b->GetScalarComponentAsDouble(x, y, 0, c));
			}
		}
	}
	return sum/(dims[0]*dims[1]*3);
}

std::string replacement(vtkActor* actor, vtkShader::Type type, std::string tag)
{
	vtkOpenGLShaderProperty* shaderProperty = vtkOpenGLShaderProperty::SafeDownCast(actor->GetShaderProperty());
	const vtkOpenGLShaderProperty::ReplacementMap& replacements = shaderProperty->GetAllShaderReplacements();
	vtkOpenGLShaderProperty::ReplacementMap::const_iterator iter = replacements.find(vtkShader::ReplacementSpec{tag, type, true});
	return iter != replacements.end() ? iter->second.Replacement : std::string();
}

void checkAllPlaceholdersReplaced(bool video, double bump, double carina)
{
	const QRegularExpression placeholder("\\b[A-Z][A-Z0-9_]{4,}\\b");
	cx::AirwayMucosaShaderParameters parameters;
	parameters.videoTexture = video ? cx::AirwayMucosaShaderParameters::builtInVideoTexture() : QString();
	parameters.bumpStrength = bump;
	parameters.carinaHighlight = carina;
	for(QString code : generatedShaderCode(parameters))
	{
		code.remove("MUCOSA_DIRECTIONS");
		QRegularExpressionMatch match = placeholder.match(code);
		CAPTURE(video);
		CAPTURE(bump);
		CAPTURE(carina);
		CHECK_FALSE(match.hasMatch());
		if(match.hasMatch())
		{
			WARN(match.captured().toStdString());
		}
	}
}
}

TEST_CASE("AirwayMucosaShader: All placeholders in the shader code are replaced", "[unit][resource][visualization]")
{
	for(bool video : {false, true})
	{
		for(double bump : {0.0, 0.15})
		{
			for(double carina : {0.0, 0.8})
			{
				checkAllPlaceholdersReplaced(video, bump, carina);
			}
		}
	}
}

TEST_CASE("AirwayMucosaShader: The shader compiles and draws the mesh", "[integration][resource][visualization]")
{
	vtkSmartPointer<vtkActor> plain = createMucosaActor();
	double withoutShader = renderCenterBrightness(plain);
	REQUIRE(withoutShader > 30);

	for(double bump : {0.0, 0.15})
	{
		CAPTURE(bump);
		vtkSmartPointer<vtkActor> actor = createMucosaActor();
		cx::AirwayMucosaShaderParameters parameters = cx::AirwayMucosaShaderParameters::withVideoTexture();
		parameters.bumpStrength = bump;
		cx::AirwayMucosaShader::apply(actor, parameters);
		CHECK(renderCenterBrightness(actor) > 0.3*withoutShader); // nothing is drawn if the shader fails
	}
}

TEST_CASE("AirwayMucosaShader: Applied to a mesh drawn before, the vessels are as when applied first", "[integration][resource][visualization]")
{
	// A large mesh, which VTK shifts and scales in the buffers unless told not to, as the shader needs the coordinates in mm
	double radius = 100;
	vtkSmartPointer<vtkImageData> appliedFirst = renderImage(createMucosaActor(radius), false, 6*radius);
	vtkSmartPointer<vtkImageData> drawnBefore = renderImage(createMucosaActor(radius), true, 6*radius);
	CHECK(meanDifference(appliedFirst, drawnBefore) < 0.1);
}

TEST_CASE("AirwayMucosaShader: The vessels are where they are with the unshifted mesh coordinates, also when another mapper of the mesh shares the window", "[integration][resource][visualization]")
{
	// VTK keeps one position buffer per mesh array in a window, uploaded shifted and scaled by any of the mappers of a large mesh
	double radius = 100;
	vtkSmartPointer<vtkActor> unshifted = createMucosaActor(radius);
	vtkOpenGLPolyDataMapper::SafeDownCast(unshifted->GetMapper())->SetVBOShiftScaleMethod(vtkOpenGLVertexBufferObject::DISABLE_SHIFT_SCALE);
	vtkSmartPointer<vtkImageData> expected = renderImage(unshifted, false, 6*radius);
	CHECK(meanDifference(expected, renderImage(createMucosaActor(radius), false, 6*radius)) < 0.1);
	CHECK(meanDifference(expected, renderImage(createMucosaActor(radius), false, 6*radius, true)) < 0.1);
	CHECK(meanDifference(expected, renderImage(createMucosaActor(radius), true, 6*radius, true)) < 0.1);
}

TEST_CASE("AirwayMucosaShader: A new strength or wetness changes uniforms, not the shader code or textures", "[unit][resource][visualization]")
{
	vtkSmartPointer<vtkActor> actor = createMucosaActor();
	cx::AirwayMucosaShaderParameters parameters = cx::AirwayMucosaShaderParameters::withVideoTexture();
	cx::AirwayMucosaShader::apply(actor, parameters);
	std::string fragmentCode = replacement(actor, vtkShader::Fragment, "//VTK::Color::Impl");
	std::string declarations = replacement(actor, vtkShader::Fragment, "//VTK::TMap::Dec");
	vtkTexture* texture = actor->GetProperty()->GetTexture(cx::AirwayMucosaShader::textureName());
	REQUIRE(texture);
	REQUIRE(!fragmentCode.empty());

	parameters.vesselStrength = 0.9;
	parameters.wetness = 1.5;
	parameters.bumpStrength = 0.3;
	parameters.carinaHighlight = 1.2;
	cx::AirwayMucosaShader::apply(actor, parameters);
	CHECK(replacement(actor, vtkShader::Fragment, "//VTK::Color::Impl") == fragmentCode);
	CHECK(replacement(actor, vtkShader::Fragment, "//VTK::TMap::Dec") == declarations);
	CHECK(actor->GetProperty()->GetTexture(cx::AirwayMucosaShader::textureName()) == texture);
	float strength = 0;
	CHECK(actor->GetShaderProperty()->GetFragmentCustomUniforms()->GetUniformf("mucosaVesselStrength", strength));
	CHECK(strength == Approx(0.9));

	cx::AirwayMucosaShader::remove(actor);
	CHECK(replacement(actor, vtkShader::Fragment, "//VTK::Color::Impl").empty());
	CHECK_FALSE(actor->GetProperty()->GetTexture(cx::AirwayMucosaShader::textureName()));
}

} // namespace cxtest
