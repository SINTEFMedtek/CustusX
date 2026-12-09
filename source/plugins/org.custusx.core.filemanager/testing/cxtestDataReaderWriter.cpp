/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "catch.hpp"

/*
#include "vtkForwardDeclarations.h"
#include <vtkPolyData.h>
#include <vtkCellData.h>
#include <vtkDataArray.h>
#include <vtkPolyDataMapper.h>
#include <vtkActor.h>
#include <vtkRenderer.h>
#include <vtkRenderWindow.h>
#include <vtkRenderWindowInteractor.h>
#include "cxXMLPolyDataMeshReader.h"
*/

#include "cxMNIReaderWriter.h"
#include "cxDataLocations.h"
#include "cxFileManagerServiceProxy.h"
#include "cxImage.h"
#include "cxtestVisServices.h"
#include "cxLogger.h"
#include "cxPointMetric.h"

#include <ctkDICOMDatabase.h>
#include <ctkDICOMIndexer.h>
#include <QDir>
#include <vtkImageData.h>
#include "cxDicomConverter.h"
#include "cxLogicManager.h"
#include "cxDICOMReader.h"
#include "cxMesh.h"
#include "cxPatientModelService.h"
#include "cxPolyDataMeshReader.h"
#include "cxStlMeshReader.h"
#include <QTemporaryDir>
#include <vtkSphereSource.h>

typedef QSharedPointer<ctkDICOMDatabase> ctkDICOMDatabasePtr;

namespace
{
class DICOMReaderTest : public cx::DICOMReader
{
public:
	explicit DICOMReaderTest(bool deleteLeftoverDatabases = true) :
		DICOMReader(cx::PatientModelService::getNullObject(), deleteLeftoverDatabases)
	{
//		cx::PatientModelServicePtr patientModelService = cx::PatientModelService::getNullObject();
	}

	QString getDICOMDatabaseDirectory()
	{
		return cx::DICOMReader::getDICOMDatabaseDirectory();
	}
	void setupDatabaseDirectory()
	{
		return cx::DICOMReader::setupDatabaseDirectory();
	}
	bool deleteDatabase(ctkDICOMDatabasePtr database)
	{
		return cx::DICOMReader::deleteDatabase(database);
	}
	QString setupDatabaseFiles()
	{
		return cx::DICOMReader::setupDatabaseFiles();
	}
};
}

namespace cxtest
{

TEST_CASE("Import MNI Tag Point file", "[integration][metrics][mni]")
{
    QString dataPath = cx::DataLocations::getTestDataPath();
    QString tagFileWithoutLabels = dataPath + "/testing/metrics_export_import/metric_tags_without_labels.tag";
    QString tagFileWithLabels = dataPath + "/testing/metrics_export_import/metric_tags_with_labels.tag";

    REQUIRE(QFile::exists(tagFileWithoutLabels));
    REQUIRE(QFile::exists(tagFileWithLabels));

    TestVisServicesPtr services = TestVisServices::create();
    cx::MNIReaderWriter mni(services->patient(), services->view());

    std::vector<cx::DataPtr> data_with_labels = mni.read(tagFileWithLabels);
    REQUIRE(data_with_labels.size() == 6);
		for(unsigned i=0; i<data_with_labels.size(); ++i)
    {
				REQUIRE(data_with_labels[i]->getType() == cx::PointMetric::getTypeName());
        REQUIRE(data_with_labels[i]->getName().toInt() == 0);
    }

    std::vector<cx::DataPtr> data_without_labels = mni.read(tagFileWithoutLabels);
    REQUIRE(data_without_labels.size() == 6);
		for(unsigned i=0; i<data_without_labels.size(); ++i)
    {
				REQUIRE(data_without_labels[i]->getType() == cx::PointMetric::getTypeName());
        REQUIRE(data_without_labels[i]->getName().toInt() != 0);
    }
}

// Copy some code from test "DicomConverter: Convert Kaisa",
// and combine this with code from DICOMReader::importSeries()
TEST_CASE("Import Kaisa from DICOM", "[hide]")
{
	cx::LogicManager::initialize();
	ctkPluginContext* context = cx::LogicManager::getInstance()->getPluginContext();
	cx::FileManagerServicePtr filemanager = cx::FileManagerServiceProxy::create(context);

	QString inputDicomDataDirectory = cx::DataLocations::getTestDataPath()+"/Phantoms/Kaisa/DICOM/";
	QString inputDicomDataFile = cx::DataLocations::getTestDataPath()+"/Phantoms/Kaisa/DICOM/SW7/1";

	cx::ImagePtr convertedImage;
	cx::DicomConverter converter;
	DICOMReaderTest reader;

	ctkDICOMDatabasePtr database = ctkDICOMDatabasePtr(new ctkDICOMDatabase);
//	database->openDatabase(":memory:");//Don't work with latest CTK
	database->openDatabase(reader.setupDatabaseFiles());
	converter.setDicomDatabase(database.data());

	QString dicomInput = inputDicomDataDirectory; // Need directory, not one of the files.
	CX_LOG_DEBUG() << "dicomInput: " << dicomInput;

	QSharedPointer<ctkDICOMIndexer> DICOMIndexer = QSharedPointer<ctkDICOMIndexer> (new ctkDICOMIndexer);
	DICOMIndexer->addDirectory(database.data(), dicomInput);

	QStringList patients = database->patients();
	REQUIRE(patients.size() == 1);
	QString patient = patients[0];
	REQUIRE(!patient.isEmpty());
	CX_LOG_DEBUG() << "num patients: " << patients.size() << " patient: " << patient;

	QStringList studies = database->studiesForPatient(patient);
	REQUIRE(studies.size() == 1);
	QString study = studies[0];
	REQUIRE(!study.isEmpty());
	CX_LOG_DEBUG() << "num studies: " << studies.size() << " study: " << study;

	QStringList series = database->seriesForStudy(study);
	REQUIRE(series.size() == 1);
	QString serie = series[0];
	REQUIRE(!serie.isEmpty());
	CX_LOG_DEBUG() << "num series: " << series.size() << " serie: " << serie;

	QStringList files = database->filesForSeries(serie);
	CHECK(files.size() > 0);

	convertedImage = converter.convertToImage(serie);
	REQUIRE(convertedImage);

	cx::LogicManager::shutdown();
}

TEST_CASE("DICOMReader: Import Kaisa", "[integration]")
{
	QString inputDicomDataDirectory = cx::DataLocations::getTestDataPath()+"/Phantoms/Kaisa/DICOM/";
	DICOMReaderTest reader;

	QString databaseDir = reader.getDICOMDatabaseDirectory();
	QDir dir(databaseDir);
	reader.setupDatabaseDirectory();
	ctkDICOMDatabasePtr database = ctkDICOMDatabasePtr(new ctkDICOMDatabase);
	database->openDatabase(reader.setupDatabaseFiles());

	cx::ImagePtr image(new cx::Image("uid1", vtkImageDataPtr()));
	reader.readInto(image, inputDicomDataDirectory);
	REQUIRE(image);

	database->closeDatabase();
	reader.deleteDatabase(database);
	CHECK(dir.isEmpty());
}

TEST_CASE("DICOMReader: Imported series keep the DICOM frame of reference", "[integration]")
{
	QString inputDicomDataDirectory = cx::DataLocations::getTestDataPath()+"/testing/Dicom_series_import";
	DICOMReaderTest reader;

	std::vector<cx::DataPtr> datas = reader.read(inputDicomDataDirectory);
	REQUIRE(datas.size() == 1);
	cx::ImagePtr image = std::dynamic_pointer_cast<cx::Image>(datas[0]);
	REQUIRE(image);
	CHECK(image->getBaseVtkImageData()->GetDimensions()[2] == 20);
	CHECK_FALSE(image->getDicomFrameOfReferenceUid().isEmpty());
}

TEST_CASE("DICOMReader: Series read one at a time, and the temporary database is deleted", "[integration]")
{
	QString inputDicomDataDirectory = cx::DataLocations::getTestDataPath()+"/testing/Dicom_series_import";
	QString databaseDir;
	{
		DICOMReaderTest reader;
		databaseDir = reader.getDICOMDatabaseDirectory();
		QStringList series = reader.startReadingSeries(inputDicomDataDirectory);
		REQUIRE(series.size() == 1);
		CHECK(QDir(databaseDir).exists());

		int files = 0;
		cx::ImagePtr image = reader.readSeries(series[0], [&files]() { ++files; });
		REQUIRE(image);
		CHECK(files == 20);

		reader.finishReadingSeries();
		CHECK_FALSE(QDir(databaseDir).exists());

		reader.startReadingSeries(inputDicomDataDirectory);
		CHECK(QDir(databaseDir).exists());
	}
	CHECK_FALSE(QDir(databaseDir).exists());
}

TEST_CASE("DICOMReader: Two readers don't delete each other's database", "[integration]")
{
	QString inputDicomDataDirectory = cx::DataLocations::getTestDataPath()+"/testing/Dicom_series_import";
	DICOMReaderTest first;
	QStringList series = first.startReadingSeries(inputDicomDataDirectory);
	REQUIRE(series.size() == 1);

	DICOMReaderTest second(false);
	second.startReadingSeries(inputDicomDataDirectory);
	second.finishReadingSeries();

	CHECK(first.readSeries(series[0]));
	first.finishReadingSeries();
	CHECK_FALSE(QDir(first.getDICOMDatabaseDirectory()).exists());
}

TEST_CASE("DICOMReader: A reader that starts while another reads doesn't delete its database", "[integration]")
{
	QString inputDicomDataDirectory = cx::DataLocations::getTestDataPath()+"/testing/Dicom_series_import";
	DICOMReaderTest first;
	QStringList series = first.startReadingSeries(inputDicomDataDirectory);
	REQUIRE(series.size() == 1);

	DICOMReaderTest starting(true);

	CHECK(first.readSeries(series[0]));
	first.finishReadingSeries();
	CHECK_FALSE(QDir(first.getDICOMDatabaseDirectory()).exists());
}

TEST_CASE("DICOMReader: A database left behind by a crash is deleted", "[unit]")
{
	QString databaseDir;
	{
		DICOMReaderTest reader;
		databaseDir = reader.getDICOMDatabaseDirectory();
	}
	QDir().mkpath(databaseDir);
	QFile leftOver(databaseDir + "/ctkDICOM.sql");
	REQUIRE(leftOver.open(QIODevice::WriteOnly));
	leftOver.close();

	DICOMReaderTest reader;
	CHECK_FALSE(QDir(databaseDir).exists());
}

TEST_CASE("DICOMReader: Create and delete database files", "[unit]")
{
	DICOMReaderTest reader;

	QString databaseDir = reader.getDICOMDatabaseDirectory();
	CHECK_FALSE(databaseDir.isEmpty());

	QDir dir(databaseDir);
	CHECK(dir.isEmpty());

	reader.setupDatabaseDirectory();
	CHECK(dir.isEmpty());

	ctkDICOMDatabasePtr database = ctkDICOMDatabasePtr(new ctkDICOMDatabase);
	CHECK_FALSE(database->isOpen());

	database->openDatabase(reader.setupDatabaseFiles()); // Prints: TagCacheDatabase adding table
	CHECK_FALSE(dir.isEmpty());
	CHECK_FALSE(database->isInMemory());
	CHECK(database->isOpen());

	database->closeDatabase();
	CHECK_FALSE(database->isOpen());

	reader.deleteDatabase(database);
	CHECK(dir.isEmpty());
}

TEST_CASE("Mesh writers: create the folder of the file", "[unit]")
{
	QTemporaryDir temp;
	REQUIRE(temp.isValid());
	vtkSmartPointer<vtkSphereSource> sphere = vtkSmartPointer<vtkSphereSource>::New();
	sphere->Update();
	cx::MeshPtr mesh(new cx::Mesh("mesh", "mesh", sphere->GetOutput()));

	QString vtkFile = temp.path() + "/NoPatient/Images/mesh.vtk";
	cx::PolyDataMeshReader(cx::PatientModelService::getNullObject()).write(mesh, vtkFile);
	CHECK(QFileInfo(vtkFile).size() > 0);

	QString stlFile = temp.path() + "/other/mesh.stl";
	cx::StlMeshReader(cx::PatientModelService::getNullObject()).write(mesh, stlFile);
	CHECK(QFileInfo(stlFile).size() > 0);
}
} //cxtest
