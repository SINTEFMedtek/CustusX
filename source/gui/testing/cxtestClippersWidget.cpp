/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "catch.hpp"
#include <memory>
#include "cxManageClippersWidget.h"
#include "cxClippers.h"
#include "cxVisServices.h"
#include "cxtestDirectSignalListener.h"
#include "cxTypeConversions.h"
#include "cxDataLocations.h"
#include "cxLogger.h"
#include "cxtestSessionStorageTestFixture.h"
#include "cxLogicManager.h"
#include "cxViewService.h"
#include "cxInteractiveClipper.h"
#include "cxtestUtilities.h"
#include "cxPatientModelService.h"
#include "cxImage.h"
#include <QCheckBox>
#include <QComboBox>
#include <QApplication>
#include "cxClippingWidget.h"
#include "cxActiveData.h"
#include <QDomDocument>

namespace cxtest
{

typedef std::shared_ptr<class ManageClippersWidgetFixture> ManageClippersWidgetFixturePtr;
class ManageClippersWidgetFixture : public cx::ManageClippersWidget
{
public:
	ManageClippersWidgetFixture() :
		ManageClippersWidget(cx::VisServices::getNullObjects(), NULL)
	{}
	ManageClippersWidgetFixture(cx::VisServicesPtr services) :
		ManageClippersWidget(services, NULL)
	{}
	cx::StringPropertyPtr getClipperSelector()
	{
		return mClipperSelector;
	}
	cx::InteractiveClipperPtr getCurrentClipper()
	{
		return mCurrentClipper;
	}
	void newClipperButtonClicked()
	{
		cx::ManageClippersWidget::newClipperButtonClicked();
	}
};

class ManageClippersWidgetTestHelper
{
public:
	ManageClippersWidgetTestHelper()
	{
		cx::LogicManager::initialize();
		services = cx::VisServices::create(cx::logicManager()->getPluginContext());
		fixture = ManageClippersWidgetFixturePtr(new ManageClippersWidgetFixture(services));
	}
	~ManageClippersWidgetTestHelper()
	{
		cx::LogicManager::shutdown();
	}

	ManageClippersWidgetFixturePtr fixture;
	cx::VisServicesPtr services;
};

class ClippersFixture : public cx::Clippers
{
public:
	ClippersFixture() :
		Clippers(cx::VisServices::getNullObjects())
	{}
	QStringList getInitialClipperNames()
	{
		return cx::Clippers::getInitialClipperNames();
	}
};

TEST_CASE("VisServices: Init default clippers", "[unit][gui][widget][clip]")
{
	ManageClippersWidgetTestHelper helper;

	cx::ClippersPtr clippers = helper.services->view()->getClippers();
	REQUIRE(clippers);
	clippers->importList(QString());//Init with default clippers

    REQUIRE(clippers->size() == 7);
}

TEST_CASE_METHOD(cxtest::ClippersFixture, "Clippers: Init default clippers", "[unit][gui][widget][clip]")
{
    REQUIRE(this->getInitialClipperNames().size() == 7);
    REQUIRE(this->size() == 7);
}

TEST_CASE("ClippersWidget: Select clipper", "[unit][gui][widget][clip]")
{
	ManageClippersWidgetTestHelper helper;
	helper.services->view()->getClippers()->importList(QString());//Init with default clippers

	ClippersFixture clippersFixture;
	QStringList defaultNames = clippersFixture.getInitialClipperNames();

	QString clipperName = defaultNames.at(3);
	REQUIRE_FALSE(clipperName.isEmpty());
	helper.fixture->getClipperSelector()->setValue(clipperName);

	clipperName = defaultNames.at(2);
	REQUIRE_FALSE(clipperName.isEmpty());

	cxtest::DirectSignalListener clippersChangedSignal(helper.fixture->getClipperSelector().get(), SIGNAL(changed()));
	helper.fixture->getClipperSelector()->setValue(clipperName);
	CHECK(clippersChangedSignal.isReceived());

	REQUIRE(helper.fixture->getCurrentClipper());
}

TEST_CASE("ClippersWidget: Create new clipper", "[unit][gui][widget][clip]")
{
	ManageClippersWidgetTestHelper helper;
	ManageClippersWidgetFixturePtr fixture = helper.fixture;

	int initNumClippers = helper.services->view()->getClippers()->size();
	CHECK(fixture->getClipperSelector()->getValueRange().size() == initNumClippers);

	fixture->newClipperButtonClicked();

	int numClippers = helper.services->view()->getClippers()->size();
	CHECK(numClippers == initNumClippers + 1);
	CHECK(fixture->getClipperSelector()->getValueRange().size() == numClippers);
}

TEST_CASE("ClippersWidget: Automatic naming of new clipper", "[unit][gui][widget][clip]")
{
	ManageClippersWidgetTestHelper helper;
	ManageClippersWidgetFixturePtr fixture = helper.fixture;

	QString clipperName = fixture->getClipperSelector()->getValue();
	fixture->newClipperButtonClicked();

	QString clipperName2 = fixture->getClipperSelector()->getValue();
	CHECK(clipperName2 != clipperName);
	CHECK(clipperName2.endsWith("2"));

	fixture->newClipperButtonClicked();

	QString clipperName3 = fixture->getClipperSelector()->getValue();
	CHECK(clipperName3 != clipperName);
	CHECK(clipperName3 != clipperName2);
	CHECK(clipperName3.endsWith("3"));
}

TEST_CASE("ClippersWidget: Load clipper names", "[unit][gui][widget][clip]")
{
	ManageClippersWidgetTestHelper helper;

	QStringList range = helper.fixture->getClipperSelector()->getValueRange();
    REQUIRE(range.size() == 7);
	QString clipperName = range.first();
	INFO(QString("clipperName: %1").arg(clipperName));
	CHECK(clipperName.length() > 1);
}

TEST_CASE("ClippersWidget: New patient gets default clippers", "[unit][gui][widget][clip]")
{
	cxtest::SessionStorageTestFixture storageFixture;
	ManageClippersWidgetFixturePtr fixture = ManageClippersWidgetFixturePtr(new ManageClippersWidgetFixture(storageFixture.mServices));
	storageFixture.createSessions();
	storageFixture.loadSession1();

	QStringList range = fixture->getClipperSelector()->getValueRange();
    CHECK(range.size() == 7);
}

//TEST_CASE_METHOD(cxtest::ManageClippersWidgetFixture, "ClippersWidget: Clipper is set on new patient", "[unit][gui][widget][clip]")
//{
//	cxtest::SessionStorageTestFixture storageFixture;
//	storageFixture.createSessions();
//	storageFixture.loadSession1();

//	REQUIRE_FALSE(this->mClipperSelector->getValue().isEmpty());
//}

//TEST_CASE_METHOD(cxtest::ManageClippersWidgetFixture, "ClippersWidget: New clipper name is saved/loaded", "[unit][gui][widget][clip]")
//{
//	cxtest::SessionStorageTestFixture storageFixture;
//	storageFixture.createSessions();
//	storageFixture.loadSession1();

//	QString oldClipperName = mClipperSelector->getValue();
//	REQUIRE_FALSE(oldClipperName.isEmpty());

//	this->newClipperButtonClicked();

//	QStringList range = this->mClipperSelector->getValueRange();
//	CHECK(range.size() == 7);

//	QString newClipperName = mClipperSelector->getValue();
//	CHECK(newClipperName != oldClipperName);

//	storageFixture.reloadSession1();
//	range = this->mClipperSelector->getValueRange();
//	CHECK(range.size() == 7);
//	CHECK(newClipperName == mClipperSelector->getValue());
//}

TEST_CASE("ManageClippersWidget: a clipper in use is selected, marked, and can be turned off", "[integration][gui][widget][clip]")
{
	cxtest::SessionStorageTestFixture storage;
	storage.createSessions();
	storage.loadSession1();
	cx::ImagePtr image = cxtest::Utilities::create3DImage();
	storage.mServices->patient()->insertData(image);
	cx::ClippersPtr clippers = storage.mServices->view()->getClippers();
	cx::InteractiveClipperPtr any = clippers->getClipper("Any");
	any->useClipper(true);
	any->addData(image);

	ManageClippersWidgetFixture widget(storage.mServices);
	CHECK(widget.getClipperSelector()->getValue() == "Any");
	CHECK(widget.getCurrentClipper() == any);
	CHECK(widget.getClipperSelector()->convertInternal2Display("Any") == "Any (in use)");

	QCheckBox* enable = nullptr;
	for (QCheckBox* box : widget.findChildren<QCheckBox*>())
	{
		enable = (box->text() == "Enable") ? box : enable;
	}
	REQUIRE(enable);
	enable->setChecked(false);
	CHECK_FALSE(any->getUseClipper());
	CHECK(widget.getClipperSelector()->convertInternal2Display("Any") == "Any");
	any->removeData(image);
}

TEST_CASE("InteractiveClipper: whether the clipper is used is saved", "[integration][gui][clip]")
{
	cxtest::SessionStorageTestFixture storage;
	storage.createSessions();
	storage.loadSession1();
	cx::InteractiveClipperPtr saved(new cx::InteractiveClipper(storage.mServices));
	saved->useClipper(false);
	QDomDocument document;
	QDomElement element = document.createElement("clipper");
	saved->addXml(element);

	cx::InteractiveClipperPtr loaded(new cx::InteractiveClipper(storage.mServices));
	REQUIRE(loaded->getUseClipper());
	loaded->parseXml(element);
	CHECK_FALSE(loaded->getUseClipper());
}

TEST_CASE("ClippingWidget: the volume to clip is the active volume, and it is clipped only when Use Clipper is checked", "[integration][gui][widget][clip]")
{
	cxtest::SessionStorageTestFixture storage;
	storage.createSessions();
	storage.loadSession1();
	cx::ImagePtr first = cxtest::Utilities::create3DImage();
	first->setName("first");
	cx::ImagePtr second = cxtest::Utilities::create3DImage();
	second->setName("second");
	storage.mServices->patient()->insertData(first);
	storage.mServices->patient()->insertData(second);
	storage.mServices->patient()->getActiveData()->setActive(second);

	cx::ClippingWidget widget(storage.mServices, NULL);
	widget.show();
	qApp->processEvents();
	QStringList shown;
	for (QComboBox* box : widget.findChildren<QComboBox*>())
	{
		shown << box->currentText();
	}
	CHECK(shown.contains("second"));

	storage.mServices->patient()->getActiveData()->setActive(first);
	widget.repaint();
	qApp->processEvents();
	shown.clear();
	for (QComboBox* box : widget.findChildren<QComboBox*>())
	{
		shown << box->currentText();
	}
	CHECK(shown.contains("first"));
	CHECK(first->getAllClipPlanes().empty());
	CHECK(second->getAllClipPlanes().empty());

	QCheckBox* use = nullptr;
	for (QCheckBox* box : widget.findChildren<QCheckBox*>())
	{
		use = (box->text() == "Use Clipper") ? box : use;
	}
	REQUIRE(use);
	use->setChecked(true);
	CHECK_FALSE(first->getAllClipPlanes().empty());
	storage.mServices->patient()->getActiveData()->setActive(second);
	CHECK_FALSE(first->getAllClipPlanes().empty());
	CHECK(second->getAllClipPlanes().empty());
	use->setChecked(false);
	CHECK(first->getAllClipPlanes().empty());
}

TEST_CASE("ClippingWidget: a closed Clip tab no longer clips its volume", "[integration][gui][widget][clip]")
{
	cxtest::SessionStorageTestFixture storage;
	storage.createSessions();
	storage.loadSession1();
	cx::ImagePtr image = cxtest::Utilities::create3DImage();
	storage.mServices->patient()->insertData(image);
	storage.mServices->patient()->getActiveData()->setActive(image);

	std::unique_ptr<cx::ClippingWidget> widget(new cx::ClippingWidget(storage.mServices, NULL));
	QCheckBox* use = nullptr;
	for (QCheckBox* box : widget->findChildren<QCheckBox*>())
	{
		use = (box->text() == "Use Clipper") ? box : use;
	}
	REQUIRE(use);
	use->setChecked(true);
	CHECK_FALSE(image->getAllClipPlanes().empty());

	widget.reset();
	CHECK(image->getAllClipPlanes().empty());
}

TEST_CASE("ManageClippersWidget: the editor gets no clipper when the clippers are removed", "[integration][gui][widget][clip]")
{
	cxtest::SessionStorageTestFixture storage;
	storage.createSessions();
	storage.loadSession1();
	ManageClippersWidgetFixture widget(storage.mServices);
	REQUIRE(widget.getCurrentClipper());

	cx::ClippersPtr clippers = storage.mServices->view()->getClippers();
	for (const QString& name : clippers->getClipperNames())
	{
		clippers->remove(name);
	}
	CHECK(widget.getClipperSelector()->getValue().isEmpty());
	CHECK_FALSE(widget.getCurrentClipper());
}

TEST_CASE("ManageClippersWidget: a clipper that is taken into use when none was is selected", "[integration][gui][widget][clip]")
{
	cxtest::SessionStorageTestFixture storage;
	storage.createSessions();
	storage.loadSession1();
	cx::ImagePtr image = cxtest::Utilities::create3DImage();
	storage.mServices->patient()->insertData(image);
	cx::ClippersPtr clippers = storage.mServices->view()->getClippers();
	ManageClippersWidgetFixture widget(storage.mServices);
	QString other = (widget.getClipperSelector()->getValue() == "Any") ? "Axial" : "Any";

	cx::InteractiveClipperPtr clipper = clippers->getClipper(other);
	clipper->useClipper(true);
	clipper->addData(image);
	CHECK(widget.getClipperSelector()->getValue() == other);
	CHECK(widget.getCurrentClipper() == clipper);
	clipper->removeData(image);
}

TEST_CASE("Clippers: a removed clipper no longer clips its data", "[integration][gui][clip]")
{
	cxtest::SessionStorageTestFixture storage;
	storage.createSessions();
	storage.loadSession1();
	cx::ImagePtr image = cxtest::Utilities::create3DImage();
	storage.mServices->patient()->insertData(image);
	cx::ClippersPtr clippers = storage.mServices->view()->getClippers();
	cx::InteractiveClipperPtr clipper = clippers->getClipper("Any");
	clipper->useClipper(true);
	clipper->addData(image);
	REQUIRE_FALSE(image->getAllClipPlanes().empty());

	clippers->remove("Any");
	CHECK(image->getAllClipPlanes().empty());
	CHECK(clipper->getDatas().empty());
}

TEST_CASE("ManageClippersWidget: a clipper of the previous patient is not in use after a patient switch", "[integration][gui][widget][clip]")
{
	cxtest::SessionStorageTestFixture storage;
	storage.createSessions();
	storage.loadSession1();
	cx::ImagePtr image = cxtest::Utilities::create3DImage();
	storage.mServices->patient()->insertData(image);
	cx::ClippersPtr clippers = storage.mServices->view()->getClippers();
	ManageClippersWidgetFixture widget(storage.mServices);
	cx::InteractiveClipperPtr any = clippers->getClipper("Any");
	any->useClipper(true);
	any->addData(image);
	REQUIRE(widget.getClipperSelector()->convertInternal2Display("Any") == "Any (in use)");

	storage.loadSession2();
	CHECK(any->getDatas().empty());
	CHECK(image->getAllClipPlanes().empty());
	CHECK(widget.getClipperSelector()->convertInternal2Display("Any") == "Any");

	QString other = (widget.getClipperSelector()->getValue() == "Axial") ? "Any" : "Axial";
	cx::ImagePtr next = cxtest::Utilities::create3DImage();
	storage.mServices->patient()->insertData(next);
	cx::InteractiveClipperPtr clipper = clippers->getClipper(other);
	clipper->useClipper(true);
	clipper->addData(next);
	CHECK(widget.getClipperSelector()->getValue() == other);
	clipper->removeData(next);
}

TEST_CASE("ClippingWidget: turning Use Clipper off follows the active volume again", "[integration][gui][widget][clip]")
{
	cxtest::SessionStorageTestFixture storage;
	storage.createSessions();
	storage.loadSession1();
	cx::ImagePtr first = cxtest::Utilities::create3DImage();
	cx::ImagePtr second = cxtest::Utilities::create3DImage();
	storage.mServices->patient()->insertData(first);
	storage.mServices->patient()->insertData(second);
	storage.mServices->patient()->getActiveData()->setActive(first);

	cx::ClippingWidget widget(storage.mServices, NULL);
	QCheckBox* use = nullptr;
	for (QCheckBox* box : widget.findChildren<QCheckBox*>())
	{
		use = (box->text() == "Use Clipper") ? box : use;
	}
	REQUIRE(use);
	use->setChecked(true);
	storage.mServices->patient()->getActiveData()->setActive(second);
	use->setChecked(false);
	use->setChecked(true);
	CHECK(first->getAllClipPlanes().empty());
	CHECK_FALSE(second->getAllClipPlanes().empty());
	use->setChecked(false);
}

TEST_CASE("Clippers: a volume removed from the patient is no longer clipped or in use", "[integration][gui][clip]")
{
	cxtest::SessionStorageTestFixture storage;
	storage.createSessions();
	storage.loadSession1();
	cx::ImagePtr image = cxtest::Utilities::create3DImage();
	storage.mServices->patient()->insertData(image);
	cx::InteractiveClipperPtr clipper = storage.mServices->view()->getClippers()->getClipper("Any");
	clipper->useClipper(true);
	clipper->addData(image);
	REQUIRE_FALSE(image->getAllClipPlanes().empty());

	storage.mServices->patient()->removeData(image->getUid());
	CHECK(clipper->getDatas().empty());
	CHECK(image->getAllClipPlanes().empty());
}

TEST_CASE("ClippingWidget: the volume of the previous patient is no longer clipped after a patient switch", "[integration][gui][widget][clip]")
{
	cxtest::SessionStorageTestFixture storage;
	storage.createSessions();
	storage.loadSession1();
	cx::ImagePtr image = cxtest::Utilities::create3DImage();
	storage.mServices->patient()->insertData(image);
	storage.mServices->patient()->getActiveData()->setActive(image);

	cx::ClippingWidget widget(storage.mServices, NULL);
	QCheckBox* use = nullptr;
	for (QCheckBox* box : widget.findChildren<QCheckBox*>())
	{
		use = (box->text() == "Use Clipper") ? box : use;
	}
	REQUIRE(use);
	use->setChecked(true);
	REQUIRE_FALSE(image->getAllClipPlanes().empty());

	storage.loadSession2();
	CHECK(image->getAllClipPlanes().empty());
	CHECK_FALSE(use->isChecked());
}

}//cxtest
