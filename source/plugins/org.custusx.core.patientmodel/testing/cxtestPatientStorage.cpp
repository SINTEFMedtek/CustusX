/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "catch.hpp"
#include <QString>
#include "cxPatientStorage.h"
#include "cxtestSessionStorageTestFixture.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>
#include "cxDataLocations.h"
#include "cxFileHelpers.h"
#include "cxImage.h"
#include "cxPatientModelService.h"
#include "cxSessionStorageService.h"
#include "cxVolumeHelpers.h"

namespace
{

struct TestVariable
{
	QString mValue;
	TestVariable() : mValue("Empty") {}
	QString get() {	return mValue;}
	void set(QString val) {	mValue = val;}
};
}

namespace cxtest
{

TEST_CASE("PatientStorage save/load works", "[unit][resource][core]")
{
	cxtest::SessionStorageTestFixture storageFixture;

	TestVariable variableToTest;
	CHECK(variableToTest.get() == "Empty");

    QString testString1("first");
    QString testString2("second");
    variableToTest.set(testString1);

	storageFixture.createSessions();

	CHECK(variableToTest.get() == testString1);

	cx::PatientStorage storage(storageFixture.mSessionStorageService, "TestNode");
	storage.storeVariable("testVariable", boost::bind(&TestVariable::get, &variableToTest), boost::bind(&TestVariable::set, &variableToTest, boost::placeholders::_1));

	storageFixture.loadSession1();
	CHECK(variableToTest.get() == testString1);
	storageFixture.saveSession();

	storageFixture.loadSession2();
	CHECK(variableToTest.get() == testString1);
	variableToTest.set(testString2);
	storageFixture.saveSession();

    CHECK(variableToTest.get() == testString2);
	CHECK_FALSE(variableToTest.get() == testString1);

	storageFixture.loadSession1();
	CHECK(variableToTest.get() == testString1);
}

TEST_CASE("SessionStorage: the data of a session without a patient can be saved as a new patient", "[unit][resource][core]")
{
	cxtest::SessionStorageTestFixture fixture;
	cx::SessionStorageServicePtr session = fixture.mSessionStorageService;
	cx::PatientModelServicePtr patientModel = fixture.mPatientModelService;
	session->clear();
	REQUIRE_FALSE(session->isValid());
	cx::ImagePtr image(new cx::Image("saved_image", cx::generateVtkImageData(Eigen::Array3i(3, 3, 3), cx::Vector3D(1, 1, 1), 7), "Saved image"));
	patientModel->insertData(image);
	QString folder = cx::DataLocations::getTestDataPath() + "/temp/SavedAsPatient.cx3";
	cx::removeNonemptyDirRecursively(folder);

	REQUIRE(session->saveAs(folder));
	CHECK(session->isValid());
	CHECK(session->getRootFolder() == folder);
	CHECK(QFileInfo(folder + "/Images/saved_image.mhd").exists());
	CHECK(QFileInfo(folder + "/custusdoc.xml").exists());
	CHECK(patientModel->getData("saved_image") == image);

	session->clear();
	CHECK_FALSE(patientModel->getData("saved_image"));
	session->load(folder);
	CHECK(patientModel->getData("saved_image"));
	session->clear();
	CHECK_FALSE(session->saveAs(folder));
	CHECK_FALSE(session->isValid());
	cx::removeNonemptyDirRecursively(folder);
}

TEST_CASE("SessionStorage: writers are told before the session folder is copied or changed", "[unit][resource][core]")
{
	cxtest::SessionStorageTestFixture fixture;
	cx::SessionStorageServicePtr session = fixture.mSessionStorageService;
	session->clear();
	QString folder = cx::DataLocations::getTestDataPath() + "/temp/AboutToChange.cx3";
	cx::removeNonemptyDirRecursively(folder);
	QStringList events;
	QObject context;
	cx::SessionStorageService* service = session.get();
	QObject::connect(service, &cx::SessionStorageService::aboutToChangeFolder, &context, [&events, service]() { events << "about " + service->getRootFolder(); });
	QObject::connect(service, &cx::SessionStorageService::sessionChanged, &context, [&events, service]() { events << "changed " + service->getRootFolder(); });
	QString noPatient = session->getRootFolder();

	REQUIRE(session->saveAs(folder));
	CHECK(events == QStringList() << "about " + noPatient << "changed " + folder);

	session->clear();
	cx::removeNonemptyDirRecursively(folder);
}

TEST_CASE("SessionStorage: clearing a session without a patient removes its files, but not the log", "[unit][resource][core]")
{
	cxtest::SessionStorageTestFixture fixture;
	cx::SessionStorageServicePtr session = fixture.mSessionStorageService;
	session->clear();
	REQUIRE_FALSE(session->isValid());
	QString noPatient = session->getRootFolder();
	QDir().mkpath(noPatient + "/US_Acq/recording");
	QDir().mkpath(noPatient + "/Logs");
	QFile file(noPatient + "/US_Acq/recording/frame.mhd");
	REQUIRE(file.open(QIODevice::WriteOnly));
	file.close();
	QFile log(noPatient + "/Logs/test_log.txt");
	REQUIRE(log.open(QIODevice::WriteOnly));
	log.close();

	session->clear();
	CHECK_FALSE(QFileInfo::exists(noPatient + "/US_Acq"));
	CHECK(QFileInfo::exists(noPatient + "/Logs/test_log.txt"));
	CHECK(session->getRootFolder() == noPatient);
}

}//cxtest
