/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxCameraStyleForView.h"
#include <memory>

#include <cmath>
#include <vtkRenderer.h>
#include <vtkRendererCollection.h>
#include <vtkCamera.h>
#include <vtkLightCollection.h>
#include <vtkLight.h>

#include "cxTrackingService.h"
#include "cxToolRep3D.h"
#include "cxView.h"
#include "boost/bind/bind.hpp"
#include <vtkRenderWindow.h>
#include "vtkInteractorStyleUnicam.h"
#include "vtkInteractorStyleTrackballCamera.h"
#include "cxCoreServices.h"
#include "cxViewportListener.h"

#include "cxTool.h"
#include <vtkRenderWindowInteractor.h>
#include "cxPatientModelService.h"
#include "cxRepContainer.h"
#include "cxLogger.h"
#include "cxRegionOfInterestMetric.h"
#include "cxNavigationAlgorithms.h"
#include "cxDoubleRange.h"
#include "cxFisheyePass.h"
#include "cxMaterialOverridePass.h"
#include "cxSettings.h"

namespace cx
{

void debugPrint(CameraInfo info)
{
	CX_LOG_CHANNEL_DEBUG("CA") << "  info.focus="<<info.focus;
	CX_LOG_CHANNEL_DEBUG("CA") << "  info.pos="<<info.pos;
	CX_LOG_CHANNEL_DEBUG("CA") << "  info.vup="<<info.vup;
	CX_LOG_CHANNEL_DEBUG("CA") << "  info.vpn() ="<<info.vpn();
	CX_LOG_CHANNEL_DEBUG("CA") << "  info.distance() ="<<info.distance();
}



CameraStyleForView::CameraStyleForView(CoreServicesPtr backend) :
	mBlockCameraUpdate(false),
	mBackend(backend)
{
	mViewportListener.reset(new ViewportListener);
	mViewportListener->setCallback(boost::bind(&CameraStyleForView::viewportChangedSlot, this));

	mPreRenderListener.reset(new ViewportPreRenderListener);
	mPreRenderListener->setCallback(boost::bind(&CameraStyleForView::onPreRender, this));

	connect(mBackend->tracking().get(), &TrackingService::activeToolChanged,
			this, &CameraStyleForView::activeToolChangedSlot);
	connect(settings(), &Settings::valueChangedFor, this, &CameraStyleForView::settingChangedSlot);
}

namespace
{
const QString scopeLightFalloffKey = "View3D/scopeLightFalloff"; // TEMPORARY setting for tuning
const QString scopeAmbientKey = "View3D/scopeAmbient"; // TEMPORARY setting for tuning

/** Brightness of the scope light at the distance d (mm), relative to the intensity */
double scopeLightAttenuation(double d, double falloff)
{
	return 1.0/(1.0 + d/falloff + (d/falloff)*(d/falloff));
}

/** The setting limited to [min, max], or the default value if it isn't a number */
double limitedSetting(QString key, double defaultValue, double min, double max)
{
	bool ok = false;
	double value = settings()->value(key, defaultValue).toDouble(&ok);
	return (ok && std::isfinite(value)) ? std::min(std::max(value, min), max) : defaultValue;
}
}

/** The distance in mm where the scope light has fallen to a third. Shorter makes distant branches darker.
 *  As the brightness at 10 mm is kept, a short falloff makes the nearest walls brighter: at 8 mm, twice as bright at 2 mm. */
double CameraStyleForView::scopeLightFalloff()
{
	return limitedSetting(scopeLightFalloffKey, 20.0, 8.0, 100.0);
}

/** Light that reaches all walls, also the distant ones */
double CameraStyleForView::scopeAmbient()
{
	return limitedSetting(scopeAmbientKey, 0.02, 0.0, 0.3);
}

void CameraStyleForView::settingChangedSlot(QString key)
{
	if (key == "View3D/depthPeeling" && mScopeLight)
	{
		this->setModified(); // check the window's multisampling, which the views set with the depth peeling
	}
	if ((key == scopeLightFalloffKey || key == scopeAmbientKey) && mScopeLight)
	{
		this->updateScopeLightIntensity();
		this->updateScopeMaterial();
		if (this->getView())
		{
			this->getView()->setModified();
		}
	}
}

/** Views are reused by other view groups: leave the view with the default rendering. */
CameraStyleForView::~CameraStyleForView()
{
	vtkRendererPtr renderer = this->getRenderer();
	if (renderer)
	{
		this->disableScopeRendering(renderer);
	}
}

void CameraStyleForView::setView(ViewPtr widget)
{
	mViewportListener->stopListen();
	mPreRenderListener->stopListen();

	vtkRendererPtr oldRenderer = this->getRenderer();
	if (oldRenderer)
	{
		this->disableScopeRendering(oldRenderer);
	}

	this->disconnectTool();
	mView = widget;
	this->connectTool();

	mViewportListener->startListen(this->getRenderer());
	mPreRenderListener->startListen(this->getRenderer());
	this->updateScopeRendering();
}


ViewPtr CameraStyleForView::getView() const
{
	return mView;
}

void CameraStyleForView::viewportChangedSlot()
{
	if (mBlockCameraUpdate)
		return;
	this->setModified();
}

void CameraStyleForView::onPreRender()
{
	this->updateScopeRendering();
	this->applyCameraStyle();
}

ToolRep3DPtr CameraStyleForView::getToolRep() const
{
	if (!this->getView())
		return ToolRep3DPtr();

	ToolRep3DPtr rep = RepContainer(this->getView()->getReps()).findFirst<ToolRep3D>(mFollowingTool);
	return rep;
}

vtkRendererPtr CameraStyleForView::getRenderer() const
{
	if (!this->getView())
		return vtkRendererPtr();
	return this->getView()->getRenderer();
}

vtkCameraPtr CameraStyleForView::getCamera() const
{
	if (!this->getRenderer())
		return vtkCameraPtr();
	return this->getRenderer()->GetActiveCamera();
}

void CameraStyleForView::setModified()
{
	mPreRenderListener->setModified();
}

void CameraStyleForView::applyCameraStyle()
{
	vtkCameraPtr camera = this->getCamera();
	if (!camera)
		return;

	CameraInfo cam_old(camera);
	CameraInfo cam_new = cam_old;

	cam_new.viewAngle = mStyle.mCameraViewAngle/M_PI*180;

	if (!mStyle.mFocusROI.isEmpty())
	{
		DoubleBoundingBox3D roi_r = this->getROI(mStyle.mFocusROI).getBox();
		if (roi_r != DoubleBoundingBox3D::zero())
			cam_new.focus = roi_r.center();
	}

	if (mFollowingTool)
	{
		Transform3D rMto = this->get_rMto();

		// view up is relative to tool
		cam_new.vup = rMto.vector(Vector3D(-1, 0, 0));

		if (mStyle.mFocusFollowTool)
		{
			// set focus to tool offset point
			cam_new.focus = rMto.coord(Vector3D::Zero());
		}

		if (mStyle.mCameraFollowTool)
		{
			// set camera on the tool line, keeping the previous distance from the focus.
			Vector3D tooloffset = rMto.coord(Vector3D::Zero());
			Vector3D e_tool = rMto.vector(Vector3D(0, 0, 1));
			cam_new.pos = NavigationAlgorithms::findCameraPosOnLineFixedDistanceFromFocus(tooloffset,
																					   e_tool,
																					   cam_old.distance(),
																					   cam_new.focus);
		}
	}

	if (mStyle.mTableLock)
	{
		Vector3D table_up = mBackend->patient()->getOperatingTable().getVectorUp();
		cam_new.vup = table_up;
	}

	// reset vup based on vpn (do not change vpn after this point)
	if (!similar(cam_new.vup, cam_old.vup))
	{
		cam_new.vup = NavigationAlgorithms::orthogonalize_vup(cam_new.vup, cam_new.vpn(), cam_old.vup);
	}

	if (!mStyle.mAutoZoomROI.isEmpty())
	{
		cam_new = this->viewEntireAutoZoomROI(cam_new);
	}

	if (mStyle.mCameraFollowTool)
	{
		cam_new.pos = NavigationAlgorithms::elevateCamera(mStyle.mElevation, cam_new.pos, cam_new.focus, cam_new.vup);
	}

	this->updateCamera(cam_new);
}

Transform3D CameraStyleForView::get_rMto()
{
	Transform3D rMpr = mBackend->patient()->get_rMpr();
	Transform3D prMt = mFollowingTool->get_prMt();
	double offset = mFollowingTool->getTooltipOffset();
	Transform3D tMto = createTransformTranslate(Vector3D(0, 0, offset));
	Transform3D rMto = rMpr * prMt * tMto;
	return rMto;
}

Vector3D CameraStyleForView::getToolTip_r()
{
	Transform3D rMto = this->get_rMto();
	return rMto.coord(Vector3D::Zero());
}


CameraInfo CameraStyleForView::viewEntireAutoZoomROI(CameraInfo info)
{
	CameraInfo retval = info;
	if (mStyle.mAutoZoomROI.isEmpty())
		return retval;

	RegionOfInterest roi_r = this->getROI(mStyle.mAutoZoomROI);
	if (!roi_r.isValid())
		return retval;

	double viewAngle = info.viewAngle/180.0*M_PI;

	this->getRenderer()->ComputeAspect();
	double aspect[2];
	this->getRenderer()->GetAspect(aspect);

	double viewAngle_vertical = viewAngle;
	double viewAngle_horizontal = viewAngle*aspect[0];

	// move all calculations into a space p: (x,y,c)=(left,vup,focus)
	// used to define a ROI bounding box aligned to the viewport.
	Vector3D left = cross(info.vup, info.vpn());
	Transform3D pMr = createTransformIJC(left, info.vup, info.focus).inv();
	CameraInfo cam_proj;
	cam_proj.focus = pMr.coord(info.focus);
	cam_proj.vup = pMr.vector(info.vup);
	cam_proj.pos = pMr.coord(info.pos);

	DoubleBoundingBox3D proj_bb = roi_r.getBox(pMr);

	Vector3D viewdirection = (cam_proj.focus - cam_proj.pos).normal();
	cam_proj.pos = NavigationAlgorithms::findCameraPosByZoomingToROI(viewAngle_vertical,
																	 viewAngle_horizontal,
																	 cam_proj.focus,
																	 cam_proj.vup,
																	 cam_proj.vpn(),
																	 proj_bb);
	// keep focus at a const distance in front of the camera (if we dont do this, vpn might swap)
	cam_proj.focus = cam_proj.pos + viewdirection * 100;

	cam_proj.pos = this->smoothZoomedCameraPosition(cam_proj.pos);

	retval.pos = pMr.inv().coord(cam_proj.pos);
	retval.focus = pMr.inv().coord(cam_proj.focus);

	// experimental:
	// IF inside bb: move pos to tool tip
	// IF in front of bb: do nothing.
	// IF in bbx2: interpolate between the two
	// IF behind bb: keep pos inside bb
	if (mStyle.mCameraLockToTooltip && mFollowingTool)
	{
		Transform3D rMto = this->get_rMto();
		Vector3D proj_tool = (pMr*rMto).coord(Vector3D(0,0,0));
		Vector3D e_z(0,0,1);
		double bb_extension = 50; // distance from bb where we want to use only on-tool
		double bb_extension_interpolate_interval = 50; // distance from bb where we want to interpolate between on-tool and off-tool

		bb_extension = 0; // distance from bb where we want to use only on-tool
		bb_extension_interpolate_interval = 50; // distance from bb where we want to interpolate between on-tool and off-tool

		double tool_z = dot(proj_tool, e_z);
		double bb_max_z = proj_bb[5];
		double bb_ext_z = proj_bb[5] + bb_extension;

		RegionOfInterest notbehind_r = this->getROI(mStyle.mCameraNotBehindROI);
		DoubleBoundingBox3D notbehind_proj = notbehind_r.getBox((pMr));
		double notbehind = notbehind_proj[4];

		Vector3D new_pos;

		if (notbehind_r.isValid() && (tool_z < notbehind))
		{
			// behind roi: lock camera pos to closest pos inside bb
			new_pos = proj_tool + (notbehind-tool_z)*e_z;
//			CX_LOG_CHANNEL_DEBUG("CA") << "  **  behind roi";
		}
		else
		{
			double s = (tool_z-bb_extension-bb_max_z)/bb_extension_interpolate_interval;
			s = std::min(1.0, s);
			s = std::max(0.0, s);
			new_pos = (1.0-s)*proj_tool + (s)*cam_proj.pos;
//			CX_LOG_CHANNEL_DEBUG("CA") << "  **  roi pos= s=" << s;
		}

		new_pos -= mStyle.mCameraTooltipOffset*e_z;

		// Move the camera onto the tool tip, keeping the distance vector constant.
		// This gives the effect of _sitting on the tool tip_ while moving.
		// Alternative: Dont change focal point, change view angle instead.
		Vector3D delta = pMr.inv().coord(new_pos) - retval.pos;
		retval.pos += delta;
		retval.focus += delta;
	}

	return retval;
}

/**
 * Imitate an endoscope when the camera style has scope rendering on:
 * Replace the default VTK headlight (directional, no attenuation) with a positional
 * spotlight at the camera, so that brightness falls off with distance and towards
 * the edges of the view. Render through a fisheye lens distortion, magnifying the
 * center of the view as a wide angle endoscope lens does, and give the surfaces a
 * wet look.
 * Other styles get the default headlight and rendering back.
 */
void CameraStyleForView::updateScopeRendering()
{
	vtkRendererPtr renderer = this->getRenderer();
	if (renderer && this->isScopeStyle())
	{
		this->enableScopeRendering(renderer);
	}
	else if (renderer)
	{
		this->disableScopeRendering(renderer);
	}
}

void CameraStyleForView::enableScopeRendering(vtkRendererPtr renderer)
{
	if (!mScopeLight)
	{
		mScopeLight = this->createScopeLight();
		this->updateScopeLightIntensity();
	}

	if (!renderer->GetLights()->IsItemPresent(mScopeLight))
	{
		renderer->AutomaticLightCreationOff();
		renderer->RemoveAllLights();
		renderer->AddLight(mScopeLight);
	}

	if (!mScopeMaterialPass)
	{
		this->createScopeRenderPasses();
	}
	if (renderer->GetPass() != mScopeMaterialPass)
	{
		renderer->SetPass(mScopeMaterialPass);
	}
	// The scene is supersampled into a framebuffer without multisampling. Turned off here, not by FisheyePass for each frame, as the
	// window is modified when it changes. Checked again when the depth peeling setting changes, which also sets it.
	vtkRenderWindow* renderWindow = renderer->GetRenderWindow();
	if (renderWindow && renderWindow->GetMultiSamples())
	{
		mWindowMultiSamples = renderWindow->GetMultiSamples();
		renderWindow->SetMultiSamples(0);
	}
}

/** Another view in the same window, as views can share a window, with the fly-through rendering */
bool CameraStyleForView::otherRendererUsesScopePass(vtkRenderWindow* renderWindow, vtkRenderer* renderer) const
{
	vtkRendererCollection* renderers = renderWindow->GetRenderers();
	renderers->InitTraversal();
	for (vtkRenderer* other = renderers->GetNextItem(); other; other = renderers->GetNextItem())
	{
		if (other != renderer && MaterialOverridePass::SafeDownCast(other->GetPass()))
			return true;
	}
	return false;
}

void CameraStyleForView::disableScopeRendering(vtkRendererPtr renderer)
{
	if (mScopeLight && renderer->GetLights()->IsItemPresent(mScopeLight))
	{
		renderer->RemoveLight(mScopeLight);
		renderer->AutomaticLightCreationOn();
	}
	if (mScopeMaterialPass && renderer->GetPass() == mScopeMaterialPass)
	{
		mScopeMaterialPass->restoreMaterials();
		// The renderer only releases the pass that is set
		mScopeMaterialPass->ReleaseGraphicsResources(renderer->GetRenderWindow());
		renderer->SetPass(nullptr);
		// Not with depth peeling, which needs the window without multisampling, as the depth peeling setting may have changed since
		vtkRenderWindow* renderWindow = renderer->GetRenderWindow();
		if (mWindowMultiSamples && renderWindow && renderWindow->GetMultiSamples() == 0 && !renderer->GetUseDepthPeeling()
				&& !this->otherRendererUsesScopePass(renderWindow, renderer))
		{
			renderWindow->SetMultiSamples(mWindowMultiSamples);
		}
		mWindowMultiSamples = 0;
	}
}

void CameraStyleForView::createScopeRenderPasses()
{
	mFisheyePass = vtkSmartPointer<FisheyePass>::New();

	// Wet mucosa: small, sharp specular highlights. Almost no ambient light inside the airways.
	mScopeMaterialPass = vtkSmartPointer<MaterialOverridePass>::New();
	this->updateScopeMaterial();
	mScopeMaterialPass->SetDelegatePass(mFisheyePass);
}

void CameraStyleForView::updateScopeMaterial()
{
	if (mScopeMaterialPass)
	{
		mScopeMaterialPass->setMaterial(scopeAmbient(), 0.85, 0.6, 60);
	}
}

vtkSmartPointer<vtkLight> CameraStyleForView::createScopeLight() const
{
	vtkSmartPointer<vtkLight> light = vtkSmartPointer<vtkLight>::New();
	light->SetLightTypeToCameraLight();
	// Camera light coordinates: the camera is at (0,0,1) looking towards (0,0,0)
	light->SetPosition(0, 0, 1);
	light->SetFocalPoint(0, 0, 0);
	light->SetPositional(true); // required for cone angle and attenuation to have effect
	light->SetConeAngle(80); // half angle, must be < 90 to give a spotlight. Wider than the view to avoid a hard edge
	light->SetExponent(1); // falloff towards the cone edge
	// Brightness is 1/(1+d/r+(d/r)^2), with d the distance in mm and r the falloff distance. The constant term
	// caps the brightness near the walls. Near the camera the linear term dominates
	// (a video camera's gamma makes the physical 1/d^2 falloff look roughly like 1/d),
	// while the quadratic term darkens branch openings far ahead, as in real endoscopy.
	// The attenuation is set in updateScopeLightIntensity().
	light->SetColor(1.0, 0.96, 0.92); // slightly warm
	return light;
}

void CameraStyleForView::setScopeExposure(double exposure)
{
	if (!similar(exposure, mScopeExposure))
	{
		mScopeExposure = exposure;
		if (mScopeLight)
		{
			this->updateScopeLightIntensity();
		}
		if (mScopeLight && this->getView())
		{
			this->getView()->setModified();
		}
	}
}

/** The falloff changes the brightness of the distant walls: the intensity keeps the walls at the reference distance as bright as with the
 *  falloff the light was first tuned with */
void CameraStyleForView::updateScopeLightIntensity()
{
	const double baseIntensity = 1.5;
	const double tunedFalloff = 30.0;
	const double referenceDistance = 10.0;
	double falloff = scopeLightFalloff();
	mScopeLight->SetAttenuationValues(1, 1.0/falloff, 1.0/(falloff*falloff));
	double compensation = scopeLightAttenuation(referenceDistance, tunedFalloff)/scopeLightAttenuation(referenceDistance, falloff);
	mScopeLight->SetIntensity(baseIntensity * compensation * mScopeExposure);
}

/**
 * Remove jitter on the camera position: find the previous position, then stick to it
 * until a threshold is exceeded.
 */
Vector3D CameraStyleForView::smoothZoomedCameraPosition(Vector3D pos)
{
	Vector3D filteredPos = pos;
	filteredPos[2] = mZoomJitterFilter.newValue(pos[2]);
	return filteredPos;
}

RegionOfInterest CameraStyleForView::getROI(QString uid) const
{
	DataPtr data = mBackend->patient()->getData(uid);
	RegionOfInterestMetricPtr roi = std::dynamic_pointer_cast<RegionOfInterestMetric>(data);
	if (roi)
		return roi->getROI();
	return RegionOfInterest();
}

void CameraStyleForView::activeToolChangedSlot()
{
	ToolPtr newTool = mBackend->tracking()->getActiveTool();
	if (newTool == mFollowingTool)
		return;

	this->disconnectTool();
	this->connectTool();
}

bool CameraStyleForView::isToolFollowingStyle() const
{
	return (mStyle.mCameraFollowTool || mStyle.mFocusFollowTool);
}

bool CameraStyleForView::isScopeStyle() const
{
	return mStyle.mScopeRendering;
}

/** The camera sits on the tool, looking along it. */
bool CameraStyleForView::isCameraOnToolStyle() const
{
	return mStyle.mCameraFollowTool && fabs(mStyle.mElevation) < 0.01;
}

void CameraStyleForView::connectTool()
{
	if (!this->isToolFollowingStyle())
		return;

	mFollowingTool = mBackend->tracking()->getActiveTool();

	if (!mFollowingTool)
		return;

	if (!this->getView())
		return;

	connect(mFollowingTool.get(), SIGNAL(toolTransformAndTimestamp(Transform3D, double)), this,
			SLOT(setModified()));

	ToolRep3DPtr rep = this->getToolRep();
	if (rep)
	{
		rep->setOffsetPointVisibleAtZeroOffset(false);
		if (this->isCameraOnToolStyle())
			rep->setStayHiddenAfterVisible(true);
	}

	this->setModified();

	report("Camera is following " + mFollowingTool->getName());
}

void CameraStyleForView::disconnectTool()
{
	if (mFollowingTool)
	{
		disconnect(mFollowingTool.get(), SIGNAL(toolTransformAndTimestamp(Transform3D, double)), this,
			SLOT(setModified()));

		ToolRep3DPtr rep = this->getToolRep();
		if (rep)
		{
			rep->setOffsetPointVisibleAtZeroOffset(true);
			rep->setStayHiddenAfterVisible(false);
		}

		mFollowingTool.reset();
	}
}

void CameraStyleForView::setCameraStyle(CameraStyleData style)
{
	if (mStyle == style)
		return;

	this->disconnectTool();

	if (style.mUniCam)
		this->setInteractor(vtkInteractorStyleUnicamPtr::New());
	else
		this->setInteractor(vtkInteractorStyleTrackballCameraPtr::New());

	mStyle = style;
	this->updateScopeRendering();

	this->connectTool();
}

void CameraStyleForView::setInteractor(vtkSmartPointer<vtkInteractorStyle> style)
{
	ViewPtr view = this->getView();
	if (!view)
		return;
	vtkRenderWindowInteractor* interactor = view->getRenderWindow()->GetInteractor();
	interactor->SetInteractorStyle(style);
}

CameraStyleData CameraStyleForView::getCameraStyle()
{
	return mStyle;
}

void CameraStyleForView::updateCamera(CameraInfo info)
{
	vtkCameraPtr camera = this->getCamera();
	if (!camera)
		return;
	CameraInfo cam_old(camera);

	// When viewing a scene of 10mm size, errors of 0.01mm are noticeable.
	// Keep tolerance well below this level:
	double tol = 0.001;
	if (similar(cam_old, info, tol))
		return; // break update loop: this event is triggered by camera change.

	mBlockCameraUpdate = true;
	camera->SetPosition(info.pos.begin());
	camera->SetFocalPoint(info.focus.begin());
	camera->SetViewUp(info.vup.begin());
	camera->SetViewAngle(info.viewAngle);
	// In the scope style, the walls of small airways at the edges of a wide view
	// can be closer than 1mm to the camera plane, and would be clipped away.
	double nearClip = this->isScopeStyle() ? 0.1 : 1;
	// use 2m, as the camera sometimes can move far from the object during zoom
	camera->SetClippingRange(nearClip, std::max<double>(2000, info.distance() * 10));
	mBlockCameraUpdate = false;
}

///--------------------------------------------------------
///--------------------------------------------------------
///--------------------------------------------------------

JitterFilter::JitterFilter()
{
	currentValue = 0;
	range = DoubleRange(0,0,0.1);
}

double JitterFilter::newValue(double value)
{
	// If outside range:
	// reset interval and return value.
	if (( value<=range.min() )||( value>=range.max() ))
	{
		double minimumInterval = 5.0;
		double interval = std::min(minimumInterval, value/20);
		double level = 0;

		if (value<range.min())
			level = value + interval/2;
		else if (value>range.max())
			level = value - interval/2;

		range = DoubleRange(level-interval/2, level+interval/2, interval/10);

		currentValue = value;
	}
	return currentValue;
}

///--------------------------------------------------------
///--------------------------------------------------------
///--------------------------------------------------------

CameraInfo::CameraInfo(vtkCameraPtr camera)
{
	pos = Vector3D(camera->GetPosition());
	focus = Vector3D(camera->GetFocalPoint());
	vup = Vector3D(camera->GetViewUp());
	viewAngle = camera->GetViewAngle();
}

bool similar(const CameraInfo &lhs, const CameraInfo &rhs, double tol)
{
	return (similar(lhs.pos, rhs.pos, tol) &&
			similar(lhs.focus, rhs.focus, tol) &&
			similar(lhs.vup, rhs.vup, tol) &&
			similar(lhs.viewAngle, rhs.viewAngle, tol)
			);
}

}//namespace cx
