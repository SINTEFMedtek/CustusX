/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "catch.hpp"

#include <vtkRenderWindow.h>
#include <vtkRenderer.h>
#include <vtkCamera.h>
#include <vtkSphereSource.h>
#include <vtkPolyDataMapper.h>
#include <vtkActor.h>
#include <vtkProperty.h>
#include <vtkWindowToImageFilter.h>
#include <vtkImageData.h>
#include <vtkSmartPointer.h>

#include "cxFisheyePass.h"
#include "cxMaterialOverridePass.h"
#include "cxCameraStyleForView.h"
#include <vtkRenderState.h>
#include <vtkProp.h>
#include <vtkOpenGLRenderWindow.h>
#include <vtkPointData.h>
#include <vtkDataArray.h>
#include <vtkSmartVolumeMapper.h>
#include <vtkVolume.h>
#include <vtkVolumeProperty.h>
#include <vtkPiecewiseFunction.h>
#include <vtkColorTransferFunction.h>
#include <vtkOpenGLError.h>

namespace cxtest
{

namespace
{
vtkSmartPointer<vtkActor> createSphereActor(double radius, double z, double r, double g, double b, double opacity)
{
	vtkSmartPointer<vtkSphereSource> sphere = vtkSmartPointer<vtkSphereSource>::New();
	sphere->SetRadius(radius);
	sphere->SetCenter(0, 0, z);
	sphere->SetThetaResolution(32);
	sphere->SetPhiResolution(32);
	vtkSmartPointer<vtkPolyDataMapper> mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
	mapper->SetInputConnection(sphere->GetOutputPort());
	vtkSmartPointer<vtkActor> actor = vtkSmartPointer<vtkActor>::New();
	actor->SetMapper(mapper);
	actor->GetProperty()->SetColor(r, g, b);
	actor->GetProperty()->SetAmbient(1);
	actor->GetProperty()->SetDiffuse(0);
	actor->GetProperty()->SetOpacity(opacity);
	return actor;
}

void setFisheyePass(vtkSmartPointer<vtkRenderer> renderer, bool useFisheye)
{
	if (useFisheye)
	{
		renderer->SetPass(vtkSmartPointer<cx::FisheyePass>::New());
	}
}

vtkSmartPointer<vtkRenderWindow> createOffScreenWindow(int width, int height)
{
	vtkSmartPointer<vtkRenderWindow> retval = vtkSmartPointer<vtkRenderWindow>::New();
	retval->SetOffScreenRendering(true);
	retval->SetSize(width, height);
	return retval;
}

/** Renders once to create the context, then counts the GL errors over three frames */
int renderFramesAndCountGLErrors(vtkSmartPointer<vtkRenderWindow> renderWindow)
{
	int retval = 0;
	renderWindow->Render(); // creates the context
	renderWindow->MakeCurrent();
	while (glGetError() != GL_NO_ERROR)
	{
		// clears the errors from before
	}
	for (int frame = 0; frame < 3; ++frame)
	{
		renderWindow->Render();
		renderWindow->MakeCurrent();
		while (glGetError() != GL_NO_ERROR)
		{
			++retval;
		}
	}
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

int countLitPixels(vtkSmartPointer<vtkImageData> image)
{
	int dims[3];
	image->GetDimensions(dims);
	int retval = 0;
	for (int y = 0; y < dims[1]; ++y)
	{
		for (int x = 0; x < dims[0]; ++x)
		{
			if (image->GetScalarComponentAsDouble(x, y, 0, 0) > 128)
			{
				++retval;
			}
		}
	}
	return retval;
}

/** Render a small white sphere straight ahead of a wide angle camera, return the number of lit pixels. */
int renderSphereAndCountLitPixels(bool useFisheye)
{
	vtkSmartPointer<vtkRenderer> renderer = vtkSmartPointer<vtkRenderer>::New();
	renderer->SetBackground(0, 0, 0);
	renderer->AddActor(createSphereActor(3, 0, 1, 1, 1, 1.0));
	renderer->GetActiveCamera()->SetPosition(0, 0, 20);
	renderer->GetActiveCamera()->SetFocalPoint(0, 0, 0);
	renderer->GetActiveCamera()->SetViewAngle(110);
	renderer->ResetCameraClippingRange();
	setFisheyePass(renderer, useFisheye);

	vtkSmartPointer<vtkRenderWindow> renderWindow = createOffScreenWindow(320, 200);
	renderWindow->AddRenderer(renderer);
	renderWindow->Render();
	const int lit = countLitPixels(grabImage(renderWindow));

	renderer->SetPass(nullptr);
	renderWindow->Finalize();
	return lit;
}

struct TranslucentRenderResult
{
	int glErrors = 0;
	double centerRed = 0;
	double centerGreen = 0;
	bool translucentVisible = false; ///< green somewhere around the red sphere
	bool usedDepthPeeling = false; ///< as the renderer reports it
};

/** Whether a pixel in the center row is green and not red */
bool hasGreenInCenterRow(vtkSmartPointer<vtkImageData> image)
{
	int dims[3];
	image->GetDimensions(dims);
	bool retval = false;
	for (int x = 0; x < dims[0]; ++x)
	{
		const bool green = image->GetScalarComponentAsDouble(x, dims[1]/2, 0, 1) > 50 && image->GetScalarComponentAsDouble(x, dims[1]/2, 0, 0) < 50;
		retval = retval || green;
	}
	return retval;
}

/** An opaque red sphere in front of a translucent green one, with the camera along +z */
vtkSmartPointer<vtkRenderer> createOpaqueInFrontOfTranslucentRenderer(bool useDepthPeeling)
{
	vtkSmartPointer<vtkRenderer> retval = vtkSmartPointer<vtkRenderer>::New();
	retval->SetBackground(0, 0, 0);
	retval->AddActor(createSphereActor(2, 5, 1, 0, 0, 1.0));
	retval->AddActor(createSphereActor(6, -5, 0, 1, 0, 0.5));
	retval->GetActiveCamera()->SetPosition(0, 0, 20);
	retval->GetActiveCamera()->SetFocalPoint(0, 0, 0);
	retval->GetActiveCamera()->SetViewAngle(60);
	retval->ResetCameraClippingRange();
	retval->SetUseDepthPeeling(useDepthPeeling);
	return retval;
}

/** An opaque red sphere in front of a translucent green one, as translucent airway walls behind the tool in the fly-through view.
 *  Counts the GL errors over a few frames, and returns the color in the center. */
TranslucentRenderResult renderTranslucentBehindOpaque(bool useFisheye, bool useDepthPeeling)
{
	vtkSmartPointer<vtkRenderer> renderer = createOpaqueInFrontOfTranslucentRenderer(useDepthPeeling);
	setFisheyePass(renderer, useFisheye);

	vtkSmartPointer<vtkRenderWindow> renderWindow = createOffScreenWindow(320, 200);
	renderWindow->SetMultiSamples(0); // as the camera style sets it, and needed by depth peeling
	renderWindow->AddRenderer(renderer);

	TranslucentRenderResult retval;
	retval.glErrors = renderFramesAndCountGLErrors(renderWindow);
	vtkSmartPointer<vtkImageData> image = grabImage(renderWindow);
	int dims[3];
	image->GetDimensions(dims);
	retval.centerRed = image->GetScalarComponentAsDouble(dims[0]/2, dims[1]/2, 0, 0);
	retval.centerGreen = image->GetScalarComponentAsDouble(dims[0]/2, dims[1]/2, 0, 1);
	retval.usedDepthPeeling = renderer->GetLastRenderingUsedDepthPeeling();
	retval.translucentVisible = hasGreenInCenterRow(image);

	renderer->SetPass(nullptr);
	renderWindow->Finalize();
	return retval;
}
}

TEST_CASE("FisheyePass: Translucent actors are hidden behind opaque ones, without extra GL errors", "[integration][org.custusx.core.view][visualization]")
{
	for (bool useDepthPeeling : {false, true})
	{
		CAPTURE(useDepthPeeling);
		TranslucentRenderResult result = renderTranslucentBehindOpaque(true, useDepthPeeling);
		// Some drivers give GL errors from VTK's own depth peeling, also without the FisheyePass: it must add none
		TranslucentRenderResult withoutFisheye = renderTranslucentBehindOpaque(false, useDepthPeeling);
		CHECK(result.glErrors <= withoutFisheye.glErrors);
		CHECK(result.centerRed > 200);
		CHECK(result.centerGreen < 50);
		CHECK(result.translucentVisible);
		CHECK(result.usedDepthPeeling == useDepthPeeling); // read when depth peeling is turned on, which is turned off if it seems unsupported
	}
}

TEST_CASE("FisheyePass: Rendering does not modify the renderer or the window", "[integration][org.custusx.core.view][visualization]")
{
	// The views are only redrawn when these are modified
	vtkSmartPointer<vtkRenderer> renderer = vtkSmartPointer<vtkRenderer>::New();
	renderer->AddActor(createSphereActor(2, 0, 1, 0, 0, 1.0));
	renderer->GetActiveCamera()->SetPosition(0, 0, 20);
	renderer->SetPass(vtkSmartPointer<cx::FisheyePass>::New());
	vtkSmartPointer<vtkRenderWindow> renderWindow = vtkSmartPointer<vtkRenderWindow>::New();
	renderWindow->SetOffScreenRendering(true);
	renderWindow->SetSize(160, 100);
	renderWindow->SetMultiSamples(0); // as set by the camera style
	renderWindow->AddRenderer(renderer);
	renderWindow->Render();
	renderWindow->Render();
	vtkMTimeType rendererTime = renderer->GetMTime();
	vtkMTimeType windowTime = renderWindow->GetMTime();
	renderWindow->Render();
	CHECK(renderer->GetMTime() == rendererTime);
	CHECK(renderWindow->GetMTime() == windowTime);
	renderer->SetPass(nullptr);
	renderWindow->Finalize();
}

TEST_CASE("FisheyePass: Magnifies the center of the view", "[integration][org.custusx.core.view][visualization]")
{
	int litRectilinear = renderSphereAndCountLitPixels(false);
	int litFisheye = renderSphereAndCountLitPixels(true);

	REQUIRE(litRectilinear > 0);
	// With a 110 degree view angle and aspect 1.6, the center is magnified about 2.2 times, the area about 4.8 times
	CHECK(litFisheye > 3*litRectilinear);
}

TEST_CASE("MaterialOverridePass: Overrides and restores the material of lit actors", "[unit][org.custusx.core.view]")
{
	vtkSmartPointer<vtkActor> lit = vtkSmartPointer<vtkActor>::New();
	lit->GetProperty()->SetAmbient(0.2);
	lit->GetProperty()->SetSpecular(0.3);
	vtkSmartPointer<vtkActor> unlit = vtkSmartPointer<vtkActor>::New();
	unlit->GetProperty()->LightingOff();
	unlit->GetProperty()->SetAmbient(0.2);

	vtkSmartPointer<vtkRenderer> renderer = vtkSmartPointer<vtkRenderer>::New();
	vtkProp* props[2] = { lit, unlit };
	vtkRenderState state(renderer);
	state.SetPropArrayAndCount(props, 2);

	vtkSmartPointer<cx::MaterialOverridePass> pass = vtkSmartPointer<cx::MaterialOverridePass>::New();
	pass->setMaterial(0.02, 0.85, 0.6, 60);
	pass->Render(&state);

	CHECK(lit->GetProperty()->GetAmbient() == Approx(0.02));
	CHECK(lit->GetProperty()->GetSpecularPower() == Approx(60));
	CHECK(unlit->GetProperty()->GetAmbient() == Approx(0.2));

	// The owner resets the material: override again, and restore to the new original
	lit->GetProperty()->SetAmbient(0.4);
	pass->Render(&state);
	CHECK(lit->GetProperty()->GetAmbient() == Approx(0.02));

	pass->restoreMaterials();
	CHECK(lit->GetProperty()->GetAmbient() == Approx(0.4));
	CHECK(lit->GetProperty()->GetSpecular() == Approx(0.3));
}

TEST_CASE("MaterialOverridePass: A new material after the owner has reset some values keeps the original material", "[unit][org.custusx.core.view]")
{
	vtkSmartPointer<vtkActor> lit = vtkSmartPointer<vtkActor>::New();
	lit->GetProperty()->SetAmbient(0.2);
	lit->GetProperty()->SetSpecular(0.3);
	vtkSmartPointer<vtkRenderer> renderer = vtkSmartPointer<vtkRenderer>::New();
	vtkProp* props[1] = { lit };
	vtkRenderState state(renderer);
	state.SetPropArrayAndCount(props, 1);

	vtkSmartPointer<cx::MaterialOverridePass> pass = vtkSmartPointer<cx::MaterialOverridePass>::New();
	pass->setMaterial(0.02, 0.85, 0.6, 60);
	pass->Render(&state);
	lit->GetProperty()->SetSpecular(0.4); // the owner
	pass->setMaterial(0.05, 0.85, 0.6, 60);
	pass->Render(&state);
	CHECK(lit->GetProperty()->GetAmbient() == Approx(0.05));
	CHECK(lit->GetProperty()->GetSpecular() == Approx(0.6));

	pass->restoreMaterials();
	CHECK(lit->GetProperty()->GetAmbient() == Approx(0.2));
	CHECK(lit->GetProperty()->GetSpecular() == Approx(0.4));
}

TEST_CASE("MaterialOverridePass: Values the owner sets after the last render are kept when restoring", "[unit][org.custusx.core.view]")
{
	vtkSmartPointer<vtkActor> lit = vtkSmartPointer<vtkActor>::New();
	lit->GetProperty()->SetAmbient(0.2);
	lit->GetProperty()->SetSpecular(0.3);
	vtkSmartPointer<vtkRenderer> renderer = vtkSmartPointer<vtkRenderer>::New();
	vtkProp* props[1] = { lit };
	vtkRenderState state(renderer);
	state.SetPropArrayAndCount(props, 1);

	vtkSmartPointer<cx::MaterialOverridePass> pass = vtkSmartPointer<cx::MaterialOverridePass>::New();
	pass->setMaterial(0.02, 0.85, 0.6, 60);
	pass->Render(&state);
	lit->GetProperty()->SetSpecular(0.4); // the owner, before the style is switched off
	pass->restoreMaterials();
	CHECK(lit->GetProperty()->GetAmbient() == Approx(0.2));
	CHECK(lit->GetProperty()->GetSpecular() == Approx(0.4));
}

TEST_CASE("MaterialOverridePass: A new material while overriding keeps the original material", "[unit][org.custusx.core.view]")
{
	vtkSmartPointer<vtkActor> lit = vtkSmartPointer<vtkActor>::New();
	lit->GetProperty()->SetAmbient(0.2);
	vtkSmartPointer<vtkRenderer> renderer = vtkSmartPointer<vtkRenderer>::New();
	vtkProp* props[1] = { lit };
	vtkRenderState state(renderer);
	state.SetPropArrayAndCount(props, 1);

	vtkSmartPointer<cx::MaterialOverridePass> pass = vtkSmartPointer<cx::MaterialOverridePass>::New();
	pass->setMaterial(0.02, 0.85, 0.6, 60);
	pass->Render(&state);
	pass->setMaterial(0.05, 0.85, 0.6, 60);
	CHECK(lit->GetProperty()->GetAmbient() == Approx(0.05));
	pass->Render(&state);
	CHECK(lit->GetProperty()->GetAmbient() == Approx(0.05));

	pass->restoreMaterials();
	CHECK(lit->GetProperty()->GetAmbient() == Approx(0.2));
}

}//namespace cxtest

namespace cxtest
{
namespace
{
struct VolumeRenderResult
{
	int glErrors = 0;
	double centerRed = 0;
	double centerBlue = 0;
	double offCenterRed = 0; ///< halfway to the lower left corner: a volume drawn in a part of the view only is missing here
};

/** A uniform yellow volume, 40 voxels along each side around the origin */
vtkSmartPointer<vtkVolume> createYellowVolume()
{
	vtkSmartPointer<vtkImageData> image = vtkSmartPointer<vtkImageData>::New();
	image->SetDimensions(40, 40, 40);
	image->SetOrigin(-20, -20, -20);
	image->AllocateScalars(VTK_UNSIGNED_CHAR, 1);
	image->GetPointData()->GetScalars()->Fill(200);

	vtkSmartPointer<vtkPiecewiseFunction> opacity = vtkSmartPointer<vtkPiecewiseFunction>::New();
	opacity->AddPoint(0, 0);
	opacity->AddPoint(255, 0.05);
	vtkSmartPointer<vtkColorTransferFunction> color = vtkSmartPointer<vtkColorTransferFunction>::New();
	color->AddRGBPoint(0, 1, 1, 0);
	color->AddRGBPoint(255, 1, 1, 0);
	vtkSmartPointer<vtkSmartVolumeMapper> mapper = vtkSmartPointer<vtkSmartVolumeMapper>::New();
	mapper->SetInputData(image);
	vtkSmartPointer<vtkVolume> retval = vtkSmartPointer<vtkVolume>::New();
	retval->SetMapper(mapper);
	retval->GetProperty()->SetScalarOpacity(opacity);
	retval->GetProperty()->SetColor(color);
	return retval;
}

/** The yellow volume seen along -z, optionally with an opaque blue sphere in front of the camera */
vtkSmartPointer<vtkRenderer> createVolumeRenderer(bool cameraInsideVolume, bool sphereInFront)
{
	const double cameraZ = cameraInsideVolume ? 0 : 100;
	vtkSmartPointer<vtkRenderer> retval = vtkSmartPointer<vtkRenderer>::New();
	retval->SetBackground(0, 0, 0);
	retval->AddVolume(createYellowVolume());
	if (sphereInFront)
	{
		retval->AddActor(createSphereActor(0.5, cameraZ - 2, 0, 0, 1, 1.0)); // little volume in front of it
	}
	retval->GetActiveCamera()->SetPosition(0, 0, cameraZ);
	retval->GetActiveCamera()->SetFocalPoint(0, 0, -100);
	retval->GetActiveCamera()->SetViewAngle(60);
	retval->GetActiveCamera()->SetClippingRange(0.1, 2000);
	return retval;
}

/** A uniform yellow volume, as the PET in the fly-through view, optionally with an opaque blue sphere in front of it.
 *  Returns the GL errors over a few frames and the color in the center. */
VolumeRenderResult renderVolume(bool useFisheye, bool cameraInsideVolume, bool sphereInFront, bool stencilCapable = false)
{
	vtkSmartPointer<vtkRenderer> renderer = createVolumeRenderer(cameraInsideVolume, sphereInFront);
	setFisheyePass(renderer, useFisheye);

	vtkSmartPointer<vtkRenderWindow> renderWindow = createOffScreenWindow(200, 200);
	renderWindow->SetStencilCapable(stencilCapable); // the depth buffer of the scene framebuffer has a stencil part then
	renderWindow->AddRenderer(renderer);

	VolumeRenderResult retval;
	retval.glErrors = renderFramesAndCountGLErrors(renderWindow);
	vtkSmartPointer<vtkImageData> output = grabImage(renderWindow);
	int dims[3];
	output->GetDimensions(dims);
	retval.centerRed = output->GetScalarComponentAsDouble(dims[0]/2, dims[1]/2, 0, 0);
	retval.centerBlue = output->GetScalarComponentAsDouble(dims[0]/2, dims[1]/2, 0, 2);
	retval.offCenterRed = output->GetScalarComponentAsDouble(dims[0]/4, dims[1]/4, 0, 0);

	renderer->SetPass(nullptr);
	renderWindow->Finalize();
	return retval;
}
}

namespace
{
/** A view in the window with the fly-through rendering passes, as CameraStyleForView sets them */
struct ScopeView
{
	vtkSmartPointer<vtkRenderer> renderer = vtkSmartPointer<vtkRenderer>::New();
	vtkSmartPointer<cx::FisheyePass> fisheye = vtkSmartPointer<cx::FisheyePass>::New();
	vtkSmartPointer<cx::MaterialOverridePass> material = vtkSmartPointer<cx::MaterialOverridePass>::New();
	explicit ScopeView(vtkRenderWindow* window)
	{
		material->SetDelegatePass(fisheye);
		window->AddRenderer(renderer);
	}
	void enable()
	{
		renderer->SetPass(material);
		cx::CameraStyleForView::turnOffWindowMultiSamples(renderer, fisheye);
	}
	void disable()
	{
		renderer->SetPass(nullptr);
		cx::CameraStyleForView::restoreWindowMultiSamples(renderer, fisheye);
	}
};
}

TEST_CASE("CameraStyleForView: The window's multisampling is restored when the last of two fly-through views in it is left", "[unit][org.custusx.core.view]")
{
	vtkSmartPointer<vtkRenderWindow> window = vtkSmartPointer<vtkRenderWindow>::New();
	window->SetMultiSamples(8);
	ScopeView a(window);
	ScopeView b(window);

	a.enable();
	CHECK(window->GetMultiSamples() == 0);
	b.enable();
	a.disable(); // while b still has the fly-through rendering
	CHECK(window->GetMultiSamples() == 0);
	b.disable();
	CHECK(window->GetMultiSamples() == 8);

	b.enable();
	a.enable();
	b.disable();
	a.disable();
	CHECK(window->GetMultiSamples() == 8);
}

TEST_CASE("CameraStyleForView: The window's multisampling is not restored for a view with depth peeling", "[unit][org.custusx.core.view]")
{
	vtkSmartPointer<vtkRenderWindow> window = vtkSmartPointer<vtkRenderWindow>::New();
	window->SetMultiSamples(8);
	ScopeView view(window);
	view.enable();
	view.renderer->SetUseDepthPeeling(true); // the depth peeling setting was turned on meanwhile
	view.disable();
	CHECK(window->GetMultiSamples() == 0);
}

TEST_CASE("FisheyePass: Renders volumes, hidden behind opaque actors, without extra GL errors", "[integration][org.custusx.core.view][visualization]")
{
	for (bool stencilCapable : {false, true})
	{
		for (bool cameraInsideVolume : {false, true})
		{
			CAPTURE(stencilCapable);
			CAPTURE(cameraInsideVolume);
			VolumeRenderResult result = renderVolume(true, cameraInsideVolume, false, stencilCapable);
			VolumeRenderResult withoutFisheye = renderVolume(false, cameraInsideVolume, false, stencilCapable);
			REQUIRE(withoutFisheye.centerRed > 100);
			CHECK(result.glErrors <= withoutFisheye.glErrors);
			CHECK(result.centerRed > 0.8*withoutFisheye.centerRed);
			if (cameraInsideVolume) // else the volume is in the middle of the view only
			{
				CHECK(result.offCenterRed > 0.8*withoutFisheye.offCenterRed);
			}

			VolumeRenderResult behindSphere = renderVolume(true, cameraInsideVolume, true, stencilCapable);
			CHECK(behindSphere.centerBlue > 200);
			CHECK(behindSphere.centerRed < 50);
		}
	}
}
}
