/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "catch.hpp"

#include <QAction>
#include <QDir>
#include <QFileInfo>
#include "cxDataLocations.h"
#include "cxFileHelpers.h"
#include "cxImage.h"
#include "cxLogicManager.h"
#include "cxMainWindowActions.h"
#include "cxPatientModelService.h"
#include "cxSessionStorageService.h"
#include "cxTrackedStream.h"
#include "cxVisServices.h"
#include "cxVolumeHelpers.h"

namespace
{
cx::ImagePtr insertImage(cx::VisServicesPtr services, QString uid)
{
	cx::ImagePtr retval(new cx::Image(uid, cx::generateVtkImageData(Eigen::Array3i(3, 3, 3), cx::Vector3D(1, 1, 1), 7), uid));
	services->patient()->insertData(retval);
	return retval;
}
}

TEST_CASE("MainWindowActions: a new patient keeps the data added without a patient", "[unit][gui]")
{
	cx::DataLocations::setTestMode();
	cx::LogicManager::initialize();
	{
		cx::VisServicesPtr services = cx::VisServices::create(cx::logicManager()->getPluginContext());
		cx::MainWindowActions actions(services, NULL);
		services->session()->clear();
		CHECK_FALSE(actions.hasDataWithoutPatient());
		services->patient()->insertData(cx::TrackedStreamPtr(new cx::TrackedStream("live_stream", "Live stream", cx::ToolPtr(), cx::VideoSourcePtr())));
		CHECK_FALSE(actions.hasDataWithoutPatient());
		cx::ImagePtr image = insertImage(services, "kept_image");
		CHECK(actions.hasDataWithoutPatient());

		actions.getAction("CreatePatientWithoutDialog")->trigger();
		QString kept = services->session()->getRootFolder();
		CHECK(services->session()->isValid());
		CHECK(services->patient()->getData("kept_image") == image);
		CHECK(QFileInfo(kept + "/Images/kept_image.mhd").exists());
		CHECK_FALSE(actions.hasDataWithoutPatient());

		CHECK_FALSE(QFileInfo::exists(cx::DataLocations::getCachePath() + "/NoPatient/Images/kept_image.mhd"));
		services->session()->clear();
		CHECK_FALSE(actions.hasDataWithoutPatient());
		actions.getAction("CreatePatientWithoutDialog")->trigger();
		QString empty = services->session()->getRootFolder();
		CHECK(empty != kept);
		CHECK_FALSE(services->patient()->getData("kept_image"));
		CHECK_FALSE(QFileInfo::exists(empty + "/Images/kept_image.mhd"));

		services->session()->clear();
		cx::removeNonemptyDirRecursively(kept);
		cx::removeNonemptyDirRecursively(empty);
	}
	cx::LogicManager::shutdown();
}

TEST_CASE("MainWindowActions: if the new patient cannot be saved, the data without a patient is kept", "[unit][gui]")
{
	cx::DataLocations::setTestMode();
	cx::LogicManager::initialize();
	{
		cx::VisServicesPtr services = cx::VisServices::create(cx::logicManager()->getPluginContext());
		cx::MainWindowActions actions(services, NULL);
		services->session()->clear();
		cx::ImagePtr image = insertImage(services, "kept_image");
		QString existing = cx::DataLocations::getTestDataPath() + "/temp/ExistingFolder.cx3";
		QDir().mkpath(existing);

		CHECK_FALSE(actions.newPatient(existing));
		CHECK_FALSE(services->session()->isValid());
		CHECK(services->patient()->getData("kept_image") == image);
		CHECK(QFileInfo::exists(cx::DataLocations::getCachePath() + "/NoPatient/Images/kept_image.mhd"));
		CHECK(actions.hasDataWithoutPatient());

		services->session()->clear();
		cx::removeNonemptyDirRecursively(existing);
	}
	cx::LogicManager::shutdown();
}
