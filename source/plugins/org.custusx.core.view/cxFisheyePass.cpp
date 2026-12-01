/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxFisheyePass.h"

#include <algorithm>
#include <cmath>
#include <vtkObjectFactory.h>
#include <vtkCamera.h>
#include <vtkRenderer.h>
#include <vtkRenderState.h>
#include <vtkRenderStepsPass.h>
#include <vtkDualDepthPeelingPass.h>
#include <vtkOrderIndependentTranslucentPass.h>
#include <vtkTranslucentPass.h>
#include <vtkOverlayPass.h>
#include <vtkOpenGLError.h>
#include <vtkOpenGLFramebufferObject.h>
#include <vtkOpenGLQuadHelper.h>
#include <vtkOpenGLRenderUtilities.h>
#include <vtkOpenGLRenderWindow.h>
#include <vtkOpenGLShaderCache.h>
#include <vtkOpenGLState.h>
#include <vtkShaderProgram.h>
#include <vtkTextureObject.h>

namespace cx
{

vtkStandardNewMacro(FisheyePass);

FisheyePass::FisheyePass() :
	Strength(1.0),
	Supersampling(2),
	mFrameBufferObject(nullptr),
	mColorTexture(nullptr),
	mDepthTexture(nullptr),
	mQuadHelper(nullptr)
{
	mSceneSteps = vtkSmartPointer<vtkRenderStepsPass>::New();
	// Overlays are rendered after the warp, so that they are not distorted
	mSceneSteps->SetOverlayPass(nullptr);
	mOverlayPass = vtkSmartPointer<vtkOverlayPass>::New();

	// Translucent actors as vtkOpenGLRenderer renders them: with dual depth peeling if the renderer uses depth peeling,
	// else order independent. Both copy the depth of the scene framebuffer, which therefore has the depth format of the window.
	vtkSmartPointer<vtkTranslucentPass> translucent = vtkSmartPointer<vtkTranslucentPass>::New();
	mDepthPeelingPass = vtkSmartPointer<vtkDualDepthPeelingPass>::New();
	mDepthPeelingPass->SetTranslucentPass(translucent);
	mOrderIndependentPass = vtkSmartPointer<vtkOrderIndependentTranslucentPass>::New();
	mOrderIndependentPass->SetTranslucentPass(translucent);
	mSceneSteps->SetTranslucentPass(mDepthPeelingPass);

	this->SetDelegatePass(mSceneSteps);
}

FisheyePass::~FisheyePass()
{
	delete mQuadHelper;
	if (mFrameBufferObject)
	{
		mFrameBufferObject->Delete();
	}
	if (mColorTexture)
	{
		mColorTexture->Delete();
	}
	if (mDepthTexture)
	{
		mDepthTexture->Delete();
	}
}

/** The translucent pass and depth peeling settings of the renderer */
void FisheyePass::updateTranslucentPass(vtkRenderer* renderer)
{
	vtkRenderPass* translucentPass = renderer->GetUseDepthPeeling() ? static_cast<vtkRenderPass*>(mDepthPeelingPass) : mOrderIndependentPass;
	if (mSceneSteps->GetTranslucentPass() != translucentPass)
	{
		mSceneSteps->SetTranslucentPass(translucentPass);
	}
	mDepthPeelingPass->SetMaximumNumberOfPeels(renderer->GetMaximumNumberOfPeels());
	mDepthPeelingPass->SetOcclusionRatio(renderer->GetOcclusionRatio());
}

void FisheyePass::Render(const vtkRenderState* s)
{
	vtkOpenGLClearErrorMacro();

	this->NumberOfRenderedProps = 0;

	vtkRenderer* r = s->GetRenderer();
	vtkOpenGLRenderWindow* renWin = static_cast<vtkOpenGLRenderWindow*>(r->GetRenderWindow());
	vtkOpenGLState* ostate = renWin->GetState();

	vtkOpenGLState::ScopedglEnableDisable bsaver(ostate, GL_BLEND);
	vtkOpenGLState::ScopedglEnableDisable dsaver(ostate, GL_DEPTH_TEST);

	this->updateTranslucentPass(r);
	// vtkOpenGLRenderer sets this only when it renders the translucent geometry itself. Read when depth peeling is turned on, which
	// is turned off for good if it seems unsupported.
	this->SetLastRenderingUsedDepthPeeling(r, r->GetUseDepthPeeling() != 0);

	int x, y, w, h;
	r->GetTiledSizeAndOrigin(&w, &h, &x, &y);
	if (w > 0 && h > 0 && this->createWarpShader(renWin))
	{
		this->createRenderTarget(renWin);

		// Render the scene into the texture. Using the same size as both old and new size keeps the view angle.
		double scale = this->getSceneScale(renWin, w, h);
		int sceneWidth = static_cast<int>(w * scale);
		int sceneHeight = static_cast<int>(h * scale);
		ostate->PushFramebufferBindings();
		this->updateDepthAttachment(renWin, sceneWidth, sceneHeight);
		int multiSamples = renWin->GetMultiSamples();
		if(multiSamples) // Normally 0 already, set by the camera style
			renWin->SetMultiSamples(0);
		this->renderScene(s, sceneWidth, sceneHeight);
		if(multiSamples)
			renWin->SetMultiSamples(multiSamples);
		ostate->PopFramebufferBindings();

		this->renderWarp(r, renWin, x, y, w, h);
	}
	else if (w > 0 && h > 0)
	{
		// Without the warp shader: render the scene undistorted
		mSceneSteps->Render(s);
		this->NumberOfRenderedProps += mSceneSteps->GetNumberOfRenderedProps();
	}

	if (w > 0 && h > 0)
	{
		ostate->vtkglEnable(GL_BLEND);
		mOverlayPass->Render(s);
		this->NumberOfRenderedProps += mOverlayPass->GetNumberOfRenderedProps();
	}

	vtkOpenGLCheckErrorMacro("failed after Render");
}

void FisheyePass::createRenderTarget(vtkOpenGLRenderWindow* renWin)
{
	if (!mColorTexture)
	{
		mColorTexture = vtkTextureObject::New();
		mColorTexture->SetContext(renWin);
		mColorTexture->SetMinificationFilter(vtkTextureObject::Linear);
		mColorTexture->SetMagnificationFilter(vtkTextureObject::Linear);
		mColorTexture->SetWrapS(vtkTextureObject::ClampToEdge);
		mColorTexture->SetWrapT(vtkTextureObject::ClampToEdge);
	}
	if (!mFrameBufferObject)
	{
		mFrameBufferObject = vtkOpenGLFramebufferObject::New();
		mFrameBufferObject->SetContext(renWin);
	}
}

/** The depth buffer of the scene framebuffer, in the format of the render window's depth buffer. The volume mapper copies the
 *  depth into a texture of that format with glBlitFramebuffer, which fails if the formats differ: with the default float depth
 *  buffer of vtkImageProcessingPass, volumes (e.g. PET) were hidden behind everything. */
void FisheyePass::updateDepthAttachment(vtkOpenGLRenderWindow* renWin, int width, int height)
{
	if (!mDepthTexture)
	{
		mDepthTexture = vtkTextureObject::New();
		mDepthTexture->SetContext(renWin);
		mDepthTexture->SetWrapS(vtkTextureObject::ClampToEdge);
		mDepthTexture->SetWrapT(vtkTextureObject::ClampToEdge);
		mDepthTexture->SetMinificationFilter(vtkTextureObject::Nearest);
		mDepthTexture->SetMagnificationFilter(vtkTextureObject::Nearest);
	}
	if (!mDepthTexture->GetHandle()) // new, or released with the window's resources
	{
		// As vtkOpenGLRenderWindow::CreateFramebuffers and vtkOpenGLGPUVolumeRayCastMapper
		if (renWin->GetStencilCapable())
			mDepthTexture->AllocateDepthStencil(width, height);
		else
			mDepthTexture->AllocateDepth(width, height, vtkTextureObject::Fixed32);
	}
	else
	{
		mDepthTexture->Resize(width, height);
	}
	mFrameBufferObject->Bind();
	mFrameBufferObject->AddDepthAttachment(mDepthTexture);
}

/** Render the scene into the scene framebuffer. As vtkImageProcessingPass::RenderDelegate, but without its temporary copy of the
 *  camera, which is only needed for another view angle: setting the active camera modifies the renderer every frame, so the view
 *  was redrawn all the time. The scene framebuffer is not multisampled, which the window must also say: else the depth peeling
 *  resolves its depth through a multisampled depth buffer (GL_INVALID_OPERATION). Set by the camera style, as changing it
 *  modifies the window. */
void FisheyePass::renderScene(const vtkRenderState* s, int width, int height)
{
	vtkRenderer* r = s->GetRenderer();
	vtkOpenGLState* ostate = static_cast<vtkOpenGLRenderWindow*>(r->GetVTKWindow())->GetState();
	vtkRenderState sceneState(r);
	sceneState.SetPropArrayAndCount(s->GetPropArray(), s->GetPropArrayCount());
	sceneState.SetFrameBuffer(mFrameBufferObject);

	if(mColorTexture->GetWidth() != static_cast<unsigned int>(width) || mColorTexture->GetHeight() != static_cast<unsigned int>(height))
	{
		mColorTexture->Create2D(width, height, 4, VTK_UNSIGNED_CHAR, false);
	}
	mFrameBufferObject->Bind();
	mFrameBufferObject->AddColorAttachment(0, mColorTexture);
	mFrameBufferObject->ActivateBuffer(0);
	mFrameBufferObject->StartNonOrtho(width, height);
	if(r->Transparent())
	{
		ostate->vtkglClearColor(0.0f, 0.0f, 0.0f, 0.0f);
		ostate->vtkglClear(GL_COLOR_BUFFER_BIT);
	}
	ostate->vtkglViewport(0, 0, width, height);
	ostate->vtkglScissor(0, 0, width, height);
	ostate->vtkglEnable(GL_DEPTH_TEST);
	this->DelegatePass->Render(&sceneState);
	this->NumberOfRenderedProps += this->DelegatePass->GetNumberOfRenderedProps();
}

/** Supersampling factor, reduced if the scene texture would exceed the maximum texture size. */
double FisheyePass::getSceneScale(vtkOpenGLRenderWindow* renWin, int w, int h) const
{
	double maxSize = vtkTextureObject::GetMaximumTextureSize(renWin);
	double scale = Supersampling;
	if (maxSize > 0)
	{
		scale = std::min(scale, maxSize / std::max(w, h));
	}
	return scale;
}

/** Create the warp shader the first time. Returns false if it could not be built. */
bool FisheyePass::createWarpShader(vtkOpenGLRenderWindow* renWin)
{
	if (!mQuadHelper && !mWarpShaderFailed)
	{
		std::string FSSource = vtkOpenGLRenderUtilities::GetFullScreenQuadFragmentShaderTemplate();
		vtkShaderProgram::Substitute(FSSource, "//VTK::FSQ::Decl",
			"uniform sampler2D source;\n"
			"uniform vec2 halfSize;\n" // half image size, in units of half the image height: (aspect, 1)
			"uniform float tanHalfViewAngle;\n" // of the rendered rectilinear image, vertically
			"uniform float strength;\n");
		// For an output point at radius r from the center, find the radius in the rectilinear image to sample from.
		// Equidistant fisheye: the view direction angle is proportional to r, and is equal to the
		// rectilinear image in the corners. The rectilinear image has radius tan(angle)/tanHalfViewAngle.
		vtkShaderProgram::Substitute(FSSource, "//VTK::FSQ::Impl",
			"  vec2 p = (2.0*texCoord - 1.0) * halfSize;\n"
			"  float r = length(p);\n"
			"  float rCorner = length(halfSize);\n"
			"  float angleCorner = atan(tanHalfViewAngle * rCorner);\n"
			"  float scale = angleCorner / (rCorner * tanHalfViewAngle);\n" // limit at r=0
			"  if (r > 1.0e-6)\n"
			"    scale = tan(angleCorner * r / rCorner) / (tanHalfViewAngle * r);\n"
			"  scale = mix(1.0, scale, strength);\n"
			"  vec2 q = p * scale;\n"
			"  gl_FragData[0] = texture2D(source, 0.5 + 0.5*q/halfSize);\n");

		mQuadHelper = new vtkOpenGLQuadHelper(renWin,
			vtkOpenGLRenderUtilities::GetFullScreenQuadVertexShader().c_str(), FSSource.c_str(), "");
		mWarpShaderFailed = !mQuadHelper->Program || !mQuadHelper->Program->GetCompiled();
		if (mWarpShaderFailed)
		{
			vtkErrorMacro("Couldn't build the fisheye shader program. Rendering without the fisheye lens.");
		}
	}
	return !mWarpShaderFailed;
}

/** Draw the rendered scene texture into the viewport, warped by the fisheye shader. */
void FisheyePass::renderWarp(vtkRenderer* renderer, vtkOpenGLRenderWindow* renWin, int x, int y, int w, int h)
{
	vtkOpenGLState* ostate = renWin->GetState();
	renWin->GetShaderCache()->ReadyShaderProgram(mQuadHelper->Program);
	double viewAngle = renderer->GetActiveCamera()->GetViewAngle() / 180.0 * M_PI;
	mColorTexture->Activate();
	mQuadHelper->Program->SetUniformi("source", mColorTexture->GetTextureUnit());
	float halfSize[2] = { static_cast<float>(w) / static_cast<float>(h), 1.0f };
	mQuadHelper->Program->SetUniform2f("halfSize", halfSize);
	mQuadHelper->Program->SetUniformf("tanHalfViewAngle", static_cast<float>(tan(viewAngle / 2.0)));
	mQuadHelper->Program->SetUniformf("strength", static_cast<float>(Strength));

	ostate->vtkglDisable(GL_BLEND);
	ostate->vtkglDisable(GL_DEPTH_TEST);
	ostate->vtkglClear(GL_DEPTH_BUFFER_BIT);
	ostate->vtkglViewport(x, y, w, h);
	ostate->vtkglScissor(x, y, w, h);

	mQuadHelper->Render();

	mColorTexture->Deactivate();
}

void FisheyePass::ReleaseGraphicsResources(vtkWindow* w)
{
	this->Superclass::ReleaseGraphicsResources(w);

	mDepthPeelingPass->ReleaseGraphicsResources(w);
	mOrderIndependentPass->ReleaseGraphicsResources(w);
	mOverlayPass->ReleaseGraphicsResources(w);

	delete mQuadHelper;
	mQuadHelper = nullptr;
	mWarpShaderFailed = false; // Try again in a new context
	if (mFrameBufferObject)
	{
		mFrameBufferObject->Delete();
		mFrameBufferObject = nullptr;
	}
	if (mColorTexture)
	{
		mColorTexture->Delete();
		mColorTexture = nullptr;
	}
	if (mDepthTexture)
	{
		mDepthTexture->Delete();
		mDepthTexture = nullptr;
	}
}

} //namespace cx
