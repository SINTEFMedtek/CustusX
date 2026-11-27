/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "catch.hpp"

#include <QSet>
#include "cxLiverSegmentationWidget.h"
#include "cxLiverVisibilityWidget.h"
#include "cxLiverWidget.h"
#include "cxLiverImportWidget.h"
#include "cxRegServices.h"
#include "cxtestSessionStorageTestFixture.h"
#include "cxPatientModelService.h"
#include "cxFileManagerService.h"
#include "cxFileManagerServiceProxy.h"
#include <QApplication>
#include <QFile>
#include <QDir>
#include <vtkTransformPolyDataFilter.h>
#include <vtkTransform.h>
#include <vtkSphereSource.h>
#include <QThread>
#include <vtkImageData.h>
#include "cxLiverRegistrationRunner.h"
#include "cxLiverRegistrationWidget.h"
#include "cxtestUtilities.h"
#include "cxVisServices.h"
#include "cxtestVisServices.h"
#include "cxImage.h"
#include "cxDataLocations.h"
#include <QFileInfo>
#include <algorithm>
#include "cxMesh.h"
#include "cxRegistrationTransform.h"
#include <vtkImageData.h>
#include <vtkSmartPointer.h>

TEST_CASE("LiverPlugin: Construct widgets with null services", "[unit][plugins][org.custusx.liver]")
{
	cx::DataLocations::setTestMode();
	cx::VisServicesPtr services = cx::VisServices::getNullObjects();

	cx::LiverSegmentationWidget segmentationWidget(services);
	cx::LiverVisibilityWidget visibilityWidget(services);
	cx::LiverWidget liverWidget(services);
	cx::LiverRegistrationWidget registrationWidget(services, cx::RegServicesPtr(), nullptr);
	cx::LiverImportWidget importWidget(services, nullptr, &registrationWidget);

	CHECK(true);
}

TEST_CASE("LiverPlugin: filterLabel() is non-empty for every filter", "[unit][plugins][org.custusx.liver]")
{
	using cx::LiverSegmentationWidget;
	CHECK_FALSE(LiverSegmentationWidget::filterLabel(LiverSegmentationWidget::fkLiverPancreas).isEmpty());
	CHECK_FALSE(LiverSegmentationWidget::filterLabel(LiverSegmentationWidget::fkLiverVessels).isEmpty());
	CHECK_FALSE(LiverSegmentationWidget::filterLabel(LiverSegmentationWidget::fkLiverLesions).isEmpty());
	CHECK_FALSE(LiverSegmentationWidget::filterLabel(LiverSegmentationWidget::fkLiverSegments).isEmpty());
}

TEST_CASE("LiverPlugin: iniFileNameFor() has no MR ini for Liver Vessels only", "[unit][plugins][org.custusx.liver]")
{
	using cx::LiverSegmentationWidget;

	CHECK_FALSE(LiverSegmentationWidget::iniFileNameFor(LiverSegmentationWidget::fkLiverPancreas, cx::imCT).isEmpty());
	CHECK_FALSE(LiverSegmentationWidget::iniFileNameFor(LiverSegmentationWidget::fkLiverVessels, cx::imCT).isEmpty());
	CHECK_FALSE(LiverSegmentationWidget::iniFileNameFor(LiverSegmentationWidget::fkLiverLesions, cx::imCT).isEmpty());
	CHECK_FALSE(LiverSegmentationWidget::iniFileNameFor(LiverSegmentationWidget::fkLiverSegments, cx::imCT).isEmpty());

	CHECK(LiverSegmentationWidget::iniFileNameFor(LiverSegmentationWidget::fkLiverVessels, cx::imMR).isEmpty());
	CHECK_FALSE(LiverSegmentationWidget::iniFileNameFor(LiverSegmentationWidget::fkLiverPancreas, cx::imMR).isEmpty());
	CHECK_FALSE(LiverSegmentationWidget::iniFileNameFor(LiverSegmentationWidget::fkLiverLesions, cx::imMR).isEmpty());
	CHECK_FALSE(LiverSegmentationWidget::iniFileNameFor(LiverSegmentationWidget::fkLiverSegments, cx::imMR).isEmpty());

	CHECK(LiverSegmentationWidget::iniFileNameFor(LiverSegmentationWidget::fkLiverPancreas, cx::imCT)
	      != LiverSegmentationWidget::iniFileNameFor(LiverSegmentationWidget::fkLiverPancreas, cx::imMR));

	CHECK(LiverSegmentationWidget::iniFileNameFor(LiverSegmentationWidget::fkLiverPancreas, cx::imUS).isEmpty());
}

TEST_CASE("LiverPlugin: organTypesFor() maps each filter to its own output organ types", "[unit][plugins][org.custusx.liver]")
{
	using cx::LiverSegmentationWidget;

	QList<cx::ORGAN_TYPE> pancreasTypes = LiverSegmentationWidget::organTypesFor(LiverSegmentationWidget::fkLiverPancreas);
	CHECK(pancreasTypes.contains(cx::otLIVER));
	CHECK(pancreasTypes.contains(cx::otPANCREAS));
	CHECK(pancreasTypes.size() == 2);

	QList<cx::ORGAN_TYPE> vesselsTypes = LiverSegmentationWidget::organTypesFor(LiverSegmentationWidget::fkLiverVessels);
	CHECK(vesselsTypes == (QList<cx::ORGAN_TYPE>() << cx::otLIVER_VESSELS));

	QList<cx::ORGAN_TYPE> lesionsTypes = LiverSegmentationWidget::organTypesFor(LiverSegmentationWidget::fkLiverLesions);
	CHECK(lesionsTypes == (QList<cx::ORGAN_TYPE>() << cx::otLIVER_LESIONS));

	QList<cx::ORGAN_TYPE> segmentsTypes = LiverSegmentationWidget::organTypesFor(LiverSegmentationWidget::fkLiverSegments);
	CHECK(segmentsTypes.size() == 8);
	CHECK(segmentsTypes.contains(cx::otLIVER_SEGMENT_1));
	CHECK(segmentsTypes.contains(cx::otLIVER_SEGMENT_8));
	CHECK_FALSE(segmentsTypes.contains(cx::otLIVER));

	QSet<cx::ORGAN_TYPE> seen;
	foreach (cx::ORGAN_TYPE type, pancreasTypes + vesselsTypes + lesionsTypes + segmentsTypes)
	{
		CHECK_FALSE(seen.contains(type));
		seen.insert(type);
	}
}

namespace
{
cx::ImagePtr createMockImage(cx::PatientModelServicePtr patient, QString uid, cx::IMAGE_MODALITY modality = cx::imCT)
{
	vtkSmartPointer<vtkImageData> raw = vtkSmartPointer<vtkImageData>::New();
	raw->SetDimensions(2, 2, 2);
	raw->AllocateScalars(VTK_UNSIGNED_CHAR, 1);
	cx::ImagePtr image(new cx::Image(uid, raw, uid, modality));
	patient->insertData(image);
	return image;
}

cx::MeshPtr createMockMesh(cx::PatientModelServicePtr patient, QString uid, cx::ORGAN_TYPE organType, cx::ImagePtr parent)
{
	cx::MeshPtr mesh = patient->createSpecificData<cx::Mesh>(uid, uid);
	mesh->setOrganType(organType);
	mesh->get_rMd_History()->setParentSpace(parent->getUid());
	patient->insertData(mesh);
	return mesh;
}

class TestLiverSegmentationWidget : public cx::LiverSegmentationWidget
{
public:
	explicit TestLiverSegmentationWidget(cx::VisServicesPtr services) : cx::LiverSegmentationWidget(services) {}
	void testRemovePreviousResults(const QList<PlannedRun>& runs) const { removePreviousResults(runs); }
	void testReparentMeshesFromPreparedCopy(QString originalUid, cx::ImagePtr resampled) const
	{
		reparentMeshesFromPreparedCopy(originalUid, resampled);
	}
	cx::ImagePtr testPrepareImageForHeavyFilter(cx::ImagePtr image) const
	{
		return prepareImageForHeavyFilter(image);
	}
};

class TestLiverVisibilityWidget : public cx::LiverVisibilityWidget
{
public:
	explicit TestLiverVisibilityWidget(cx::VisServicesPtr services) : cx::LiverVisibilityWidget(services) {}
	cx::MeshPtr testFindMeshForSourceImage(cx::ORGAN_TYPE organType, cx::ImagePtr sourceImage) const
	{
		return findMeshForSourceImage(organType, sourceImage);
	}
};
}

TEST_CASE("LiverPlugin: removePreviousResults() removes only the matching filter's own prior output", "[unit][plugins][org.custusx.liver]")
{
	cxtest::TestVisServicesPtr services = cxtest::TestVisServices::create();
	cx::PatientModelServicePtr patient = services->patient();

	cx::ImagePtr sourceA = createMockImage(patient, "sourceA");
	cx::ImagePtr sourceB = createMockImage(patient, "sourceB");

	createMockMesh(patient, "oldVesselsA", cx::otLIVER_VESSELS, sourceA);
	createMockMesh(patient, "oldVesselsB", cx::otLIVER_VESSELS, sourceB);
	createMockMesh(patient, "oldLesionsA", cx::otLIVER_LESIONS, sourceA);

	TestLiverSegmentationWidget widget(services);

	cx::LiverSegmentationWidget::PlannedRun run;
	run.filter = cx::LiverSegmentationWidget::fkLiverVessels;
	run.image = sourceA;
	widget.testRemovePreviousResults(QList<cx::LiverSegmentationWidget::PlannedRun>() << run);

	CHECK_FALSE(patient->getData<cx::Mesh>("oldVesselsA"));
	CHECK(patient->getData<cx::Mesh>("oldVesselsB"));
	CHECK(patient->getData<cx::Mesh>("oldLesionsA"));
}

TEST_CASE("LiverPlugin: reparentMeshesFromPreparedCopy() preserves the mesh's world position", "[unit][plugins][org.custusx.liver]")
{
	cxtest::TestVisServicesPtr services = cxtest::TestVisServices::create();
	cx::PatientModelServicePtr patient = services->patient();

	cx::ImagePtr original = createMockImage(patient, "original");

	cx::ImagePtr preparedCopy = createMockImage(patient, "original_prepared");
	cx::Vector3D cropOffset(150, 120, 5);
	preparedCopy->get_rMd_History()->setRegistration(original->get_rMd() * cx::createTransformTranslate(cropOffset));

	cx::MeshPtr mesh = createMockMesh(patient, "liverMesh", cx::otLIVER, preparedCopy);
	mesh->get_rMd_History()->setRegistration(preparedCopy->get_rMd());
	cx::Transform3D meshWorldTransformBeforeCleanup = mesh->get_rMd();

	TestLiverSegmentationWidget widget(services);
	widget.testReparentMeshesFromPreparedCopy(original->getUid(), preparedCopy);

	CHECK(mesh->getParentSpace() == original->getUid());
	CHECK(cx::similar(mesh->get_rMd(), meshWorldTransformBeforeCleanup));
	CHECK_FALSE(cx::similar(mesh->get_rMd(), original->get_rMd()));
}

TEST_CASE("LiverPlugin: prepareImageForHeavyFilter() is a no-op for an already-small image", "[unit][plugins][org.custusx.liver]")
{
	cxtest::TestVisServicesPtr services = cxtest::TestVisServices::create();
	cx::PatientModelServicePtr patient = services->patient();

	cx::ImagePtr small = createMockImage(patient, "small");

	TestLiverSegmentationWidget widget(services);
	cx::ImagePtr prepared = widget.testPrepareImageForHeavyFilter(small);

	CHECK(prepared == small);
}

TEST_CASE("LiverPlugin: selectedImagesDeduplicated() keeps both images when they differ", "[unit][plugins][org.custusx.liver]")
{
	cxtest::TestVisServicesPtr services = cxtest::TestVisServices::create();
	cx::PatientModelServicePtr patient = services->patient();

	cx::ImagePtr imageA = createMockImage(patient, "imageA");
	cx::ImagePtr imageB = createMockImage(patient, "imageB");

	QList<cx::ImagePtr> images = cx::LiverSegmentationWidget::selectedImagesDeduplicated(imageA, imageB);

	REQUIRE(images.size() == 2);
	CHECK(images[0]->getUid() == "imageA");
	CHECK(images[1]->getUid() == "imageB");
}

TEST_CASE("LiverPlugin: selectedImagesDeduplicated() skips Volume 2 when it is the same image as Volume 1", "[unit][plugins][org.custusx.liver]")
{
	// Regression test: picking the same volume in both selectors must not
	// queue - and actually run - every checked filter twice against it.
	cxtest::TestVisServicesPtr services = cxtest::TestVisServices::create();
	cx::PatientModelServicePtr patient = services->patient();

	cx::ImagePtr imageA = createMockImage(patient, "imageA");

	QList<cx::ImagePtr> images = cx::LiverSegmentationWidget::selectedImagesDeduplicated(imageA, imageA);

	REQUIRE(images.size() == 1);
	CHECK(images[0]->getUid() == "imageA");
}

TEST_CASE("LiverPlugin: selectedImagesDeduplicated() handles a missing Volume 2", "[unit][plugins][org.custusx.liver]")
{
	cxtest::TestVisServicesPtr services = cxtest::TestVisServices::create();
	cx::PatientModelServicePtr patient = services->patient();

	cx::ImagePtr imageA = createMockImage(patient, "imageA");

	QList<cx::ImagePtr> images = cx::LiverSegmentationWidget::selectedImagesDeduplicated(imageA, cx::ImagePtr());

	REQUIRE(images.size() == 1);
	CHECK(images[0]->getUid() == "imageA");
}

TEST_CASE("LiverPlugin: findMeshForSourceImage() matches only the exact source image", "[unit][plugins][org.custusx.liver]")
{
	cxtest::TestVisServicesPtr services = cxtest::TestVisServices::create();
	cx::PatientModelServicePtr patient = services->patient();

	cx::ImagePtr fullVolume = createMockImage(patient, "fullVolume");
	cx::ImagePtr manualCrop = createMockImage(patient, "manualCrop");
	manualCrop->get_rMd_History()->setParentSpace(fullVolume->getUid());

	cx::MeshPtr cropMesh = createMockMesh(patient, "cropMesh", cx::otLIVER, manualCrop);
	cx::MeshPtr fullVolumeMesh = createMockMesh(patient, "fullVolumeMesh", cx::otLIVER, fullVolume);

	TestLiverVisibilityWidget widget(services);

	CHECK(widget.testFindMeshForSourceImage(cx::otLIVER, fullVolume)->getUid() == fullVolumeMesh->getUid());
	CHECK(widget.testFindMeshForSourceImage(cx::otLIVER, manualCrop)->getUid() == cropMesh->getUid());
}

TEST_CASE("LiverPlugin: findMeshForSourceImage() does not match a mesh belonging to a different (e.g. cropped) volume", "[unit][plugins][org.custusx.liver]")
{
	// Regression test: a mesh segmented from a manual crop of a volume must
	// not be shown when the crop's own source volume is selected instead -
	// they are two different, independently selectable volumes, even though
	// one is a crop of the other.
	cxtest::TestVisServicesPtr services = cxtest::TestVisServices::create();
	cx::PatientModelServicePtr patient = services->patient();

	cx::ImagePtr fullVolume = createMockImage(patient, "fullVolume2");
	cx::ImagePtr manualCrop = createMockImage(patient, "manualCrop2");
	manualCrop->get_rMd_History()->setParentSpace(fullVolume->getUid());

	createMockMesh(patient, "cropMesh2", cx::otLIVER, manualCrop);

	TestLiverVisibilityWidget widget(services);

	CHECK_FALSE(widget.testFindMeshForSourceImage(cx::otLIVER, fullVolume));
}

TEST_CASE("LiverImportWidget: the new CT and MR volumes, and the best of each, are found after an import", "[unit][plugins][org.custusx.liver]")
{
	cx::ImagePtr oldCt = cxtest::Utilities::create3DImage(Eigen::Array3i(5,5,50), 100);
	oldCt->setModality(cx::imCT);
	cx::ImagePtr smallCt = cxtest::Utilities::create3DImage(Eigen::Array3i(5,5,10), 100);
	smallCt->setModality(cx::imCT);
	cx::ImagePtr largeCt = cxtest::Utilities::create3DImage(Eigen::Array3i(5,5,20), 100);
	largeCt->setModality(cx::imCT);
	cx::ImagePtr mr = cxtest::Utilities::create3DImage(Eigen::Array3i(5,5,10), 100);
	mr->setModality(cx::imMR);
	cx::ImagePtr pet = cxtest::Utilities::create3DImage(Eigen::Array3i(5,5,30), 100);
	pet->setModality(cx::imPET);

	std::map<QString, cx::DataPtr> before;
	before[oldCt->getUid()] = oldCt;
	std::map<QString, cx::DataPtr> after = before;
	after[smallCt->getUid()] = smallCt;
	after[largeCt->getUid()] = largeCt;
	after[mr->getUid()] = mr;
	after[pet->getUid()] = pet;

	cx::LiverImportWidget::Imported imported = cx::LiverImportWidget::findImported(before, after);
	CHECK(imported.ct == largeCt);
	CHECK(imported.mr == mr);
	CHECK(imported.volumes.size() == 3);

	cx::LiverImportWidget::Imported nothing = cx::LiverImportWidget::findImported(after, after);
	CHECK_FALSE(nothing.ct);
	CHECK_FALSE(nothing.mr);
}

namespace
{
cx::MeshPtr createEllipsoid(QString uid, cx::Vector3D center, cx::Vector3D radii, cx::Transform3D rMd = cx::Transform3D::Identity())
{
	vtkSmartPointer<vtkSphereSource> sphere = vtkSmartPointer<vtkSphereSource>::New();
	sphere->SetRadius(1);
	sphere->SetThetaResolution(60);
	sphere->SetPhiResolution(60);
	vtkSmartPointer<vtkTransform> scale = vtkSmartPointer<vtkTransform>::New();
	scale->Translate(center.data());
	scale->Scale(radii.data());
	vtkSmartPointer<vtkTransformPolyDataFilter> filter = vtkSmartPointer<vtkTransformPolyDataFilter>::New();
	filter->SetInputConnection(sphere->GetOutputPort());
	filter->SetTransform(scale);
	filter->Update();
	cx::MeshPtr retval(new cx::Mesh(uid, uid, filter->GetOutput()));
	retval->get_rMd_History()->setRegistration(rMd);
	retval->setOrganType(cx::otLIVER);
	return retval;
}

cx::ImagePtr createVolume(QString uid, cx::IMAGE_MODALITY modality, QString frame)
{
	cx::ImagePtr retval = cxtest::Utilities::create3DImage();
	retval->setModality(modality);
	retval->setDicomFrameOfReferenceUid(frame);
	return retval;
}
}

TEST_CASE("LiverRegistrationRunner: every MR series and the top CT of each other exam are registered", "[unit][plugins][org.custusx.liver]")
{
	cx::ImagePtr fixed = createVolume("fixed", cx::imCT, "ct1");
	cx::ImagePtr sameFrame = createVolume("same", cx::imCT, "ct1");
	sameFrame->get_rMd_History()->setParentSpace(fixed->getUid());
	cx::ImagePtr otherCt = createVolume("otherCt", cx::imCT, "ct2");
	cx::ImagePtr otherCtChild = createVolume("otherCtChild", cx::imCT, "ct2");
	otherCtChild->get_rMd_History()->setParentSpace(otherCt->getUid());
	cx::ImagePtr mrTop = createVolume("mrTop", cx::imMR, "mr1");
	cx::ImagePtr mrChild = createVolume("mrChild", cx::imMR, "mr1");
	mrChild->get_rMd_History()->setParentSpace(mrTop->getUid());

	std::vector<cx::ImagePtr> volumes = {fixed, sameFrame, otherCt, otherCtChild, mrTop, mrChild};
	std::vector<cx::ImagePtr> registered = cx::LiverRegistrationRunner::findVolumesToRegister(fixed, volumes);
	REQUIRE(registered.size() == 3);
	CHECK(std::find(registered.begin(), registered.end(), otherCt) != registered.end());
	CHECK(std::find(registered.begin(), registered.end(), mrTop) != registered.end());
	CHECK(std::find(registered.begin(), registered.end(), mrChild) != registered.end());
}

TEST_CASE("LiverRegistrationRunner: the liver parameter files exist", "[unit][plugins][org.custusx.liver]")
{
	REQUIRE(cx::LiverRegistrationRunner::getParameterFiles().size() == 2);
	for (QString file : cx::LiverRegistrationRunner::getParameterFiles())
	{
		INFO(file.toStdString());
		CHECK_FALSE(cx::DataLocations::findConfigFilePath(QFileInfo(file).fileName(), "org.custusx.registration.method.commandline/elastix/par").isEmpty());
	}
}

TEST_CASE("LiverRegistrationRunner: the liver surfaces are registered rigidly", "[unit][plugins][org.custusx.liver]")
{
	cx::Vector3D center(100, 120, 80);
	cx::Vector3D radii(80, 60, 40);
	cx::MeshPtr fixedLiver = createEllipsoid("fixed", center, radii);
	cx::Transform3D moved = cx::createTransformTranslate(cx::Vector3D(12, -7, 5)) * cx::createTransformRotateZ(0.15) * cx::createTransformRotateX(-0.1);
	cx::MeshPtr movingLiver = createEllipsoid("moving", center, radii, moved);

	double distanceBefore = -1;
	double distanceAfter = -1;
	cx::Transform3D delta = cx::LiverRegistrationRunner::registerSurfaces(cx::LiverRegistrationRunner::getLiverInRefSpace(fixedLiver),
																		  cx::LiverRegistrationRunner::getLiverInRefSpace(movingLiver), &distanceBefore, &distanceAfter);
	CHECK(distanceBefore > 3.0);
	CHECK(distanceAfter < 0.5);
	cx::Transform3D result = delta * moved;
	std::vector<cx::Vector3D> points = {center, center + cx::Vector3D(80, 0, 0), center + cx::Vector3D(0, 60, 0), center + cx::Vector3D(0, 0, 40)};
	for (cx::Vector3D point : points)
	{
		CHECK((result.coord(point) - point).norm() < 1.0);
	}
}

TEST_CASE("LiverRegistrationRunner: the liver mask is the liver grown by the dilation", "[unit][plugins][org.custusx.liver]")
{
	cx::ImagePtr image = cxtest::Utilities::create3DImage(Eigen::Array3i(60, 60, 60), 100);
	image->get_rMd_History()->setRegistration(cx::createTransformTranslate(cx::Vector3D(-10, 0, 0)));
	cx::MeshPtr liver = createEllipsoid("liver", cx::Vector3D(20, 30, 30), cx::Vector3D(10, 10, 10));

	for (double dilation : {0.0, 5.0})
	{
		vtkImageDataPtr mask = cx::LiverRegistrationRunner::createMask(cx::LiverRegistrationRunner::copyGeometry(image),
																		cx::LiverRegistrationRunner::getLiverInImageSpace(image, liver), dilation);
		REQUIRE(mask);
		unsigned char* data = static_cast<unsigned char*>(mask->GetScalarPointer());
		double count = std::count(data, data + mask->GetNumberOfPoints(), 1);
		double radius = 10 + dilation;
		double expected = 4.0 / 3.0 * M_PI * radius * radius * radius;
		INFO(QString("dilation %1: %2 voxels, expected about %3").arg(dilation).arg(count).arg(expected).toStdString());
		CHECK(std::abs(count - expected) < 0.15 * expected);
		int index[3] = {30, 30, 30};
		CHECK(*static_cast<unsigned char*>(mask->GetScalarPointer(index)) == 1);
	}
}

TEST_CASE("LiverRegistrationRunner: a mask is written with the header of its image", "[unit][plugins][org.custusx.liver]")
{
	QString folder = cx::DataLocations::getTestDataPath() + "/temp/liver_mask_test";
	QDir().mkpath(folder);
	QFile header(folder + "/image.mhd");
	REQUIRE(header.open(QIODevice::WriteOnly | QIODevice::Text));
	header.write("ObjectType = Image\nNDims = 3\nOffset = 1 2 3\nTransformMatrix = 1 0 0 0 1 0 0 0 1\nElementSpacing = 0.5 0.5 2\n"
				 "DimSize = 2 2 2\nElementType = MET_SHORT\nCompressedData = True\nCompressedDataSize = 42\nElementDataFile = image.zraw\n");
	header.close();
	vtkImageDataPtr mask = vtkImageDataPtr::New();
	mask->SetExtent(0, 1, 0, 1, 0, 1);
	mask->AllocateScalars(VTK_UNSIGNED_CHAR, 1);
	std::fill(static_cast<unsigned char*>(mask->GetScalarPointer()), static_cast<unsigned char*>(mask->GetScalarPointer()) + 8, 1);

	REQUIRE(cx::LiverRegistrationRunner::writeMask(folder + "/image.mhd", mask, folder + "/mask.mhd"));
	QFile written(folder + "/mask.mhd");
	REQUIRE(written.open(QIODevice::ReadOnly | QIODevice::Text));
	QString text = QString::fromUtf8(written.readAll());
	CHECK(text.contains("Offset = 1 2 3"));
	CHECK(text.contains("ElementSpacing = 0.5 0.5 2"));
	CHECK(text.contains("ElementType = MET_UCHAR"));
	CHECK(text.contains("CompressedData = False"));
	CHECK_FALSE(text.contains("CompressedDataSize"));
	CHECK(text.contains("ElementDataFile = mask.raw"));
	CHECK(QFileInfo(folder + "/mask.raw").size() == 8);
	QDir(folder).removeRecursively();
}

TEST_CASE("LiverRegistrationRunner: a moved copy of a CT is registered back by its liver, also deformably and twice", "[integration][plugins][org.custusx.liver]")
{
	cxtest::SessionStorageTestFixture fixture;
	fixture.createSessions();
	fixture.loadSession1();
	cx::RegServicesPtr services = cx::RegServices::create(fixture.mContext);
	cx::LiverRegistrationRunner runner(services);
	if (runner.findElastix().isEmpty())
	{
		WARN("Elastix not found, the deformable registration is not tested");
	}
	else
	{
		cx::FileManagerServicePtr fileManager = cx::FileManagerServiceProxy::create(fixture.mContext);
		std::vector<cx::DataPtr> read = fileManager->read(cx::DataLocations::getTestDataPath() + "/testing/Dicom_series_import");
		REQUIRE(read.size() == 1);
		cx::ImagePtr fixed = std::dynamic_pointer_cast<cx::Image>(read[0]);
		REQUIRE(fixed);
		fixed->setDicomFrameOfReferenceUid("ct1");
		vtkImageDataPtr copyData = vtkImageDataPtr::New();
		copyData->DeepCopy(fixed->getBaseVtkImageData());
		cx::ImagePtr moving(new cx::Image("moved_ct", copyData, "Moved CT"));
		moving->setModality(cx::imCT);
		moving->setDicomFrameOfReferenceUid("ct2");
		cx::Transform3D shift = cx::createTransformTranslate(cx::Vector3D(300, 20, 0));
		moving->get_rMd_History()->setRegistration(shift * fixed->get_rMd());

		double bounds[6];
		fixed->getBaseVtkImageData()->GetBounds(bounds);
		cx::Vector3D center_d((bounds[0] + bounds[1]) / 2, (bounds[2] + bounds[3]) / 2, (bounds[4] + bounds[5]) / 2);
		cx::Vector3D radii(40, 30, 8);
		cx::MeshPtr fixedLiver = createEllipsoid("fixed_liver", center_d, radii, fixed->get_rMd());
		fixedLiver->get_rMd_History()->setParentSpace(fixed->getUid());
		cx::MeshPtr movingLiver = createEllipsoid("moving_liver", center_d, radii, moving->get_rMd());
		movingLiver->get_rMd_History()->setParentSpace(moving->getUid());
		services->patient()->insertData(fixed);
		services->patient()->insertData(moving);
		services->patient()->insertData(fixedLiver);
		services->patient()->insertData(movingLiver);
		fixture.saveSession();

		bool finished = false;
		QObject::connect(&runner, &cx::LiverRegistrationRunner::finished, [&finished]() { finished = true; });
		runner.start(fixed, {moving}, true);
		for (int i = 0; (i < 6000) && !finished; ++i)
		{
			qApp->processEvents();
			QThread::msleep(50);
		}
		REQUIRE(finished);
		cx::Vector3D movedOrigin = moving->get_rMd().coord(cx::Vector3D(0, 0, 0));
		cx::Vector3D fixedOrigin = fixed->get_rMd().coord(cx::Vector3D(0, 0, 0));
		INFO("Distance after registration: " + std::to_string((movedOrigin - fixedOrigin).norm()));
		CHECK((movedOrigin - fixedOrigin).norm() < 1.0);
		CHECK(moving->getParentSpace() == fixed->getUid());
		std::map<QString, cx::DataPtr> all = services->patient()->getDatas();
		bool hasDeformedCopy = false;
		for (std::map<QString, cx::DataPtr>::iterator iter = all.begin(); iter != all.end(); ++iter)
		{
			hasDeformedCopy = hasDeformedCopy || iter->first.startsWith("moved_ct_nl");
		}
		CHECK(hasDeformedCopy);

		finished = false;
		runner.start(fixed, {moving}, true);
		for (int i = 0; (i < 6000) && !finished; ++i)
		{
			qApp->processEvents();
			QThread::msleep(50);
		}
		REQUIRE(finished);
		CHECK((moving->get_rMd().coord(cx::Vector3D(0, 0, 0)) - fixedOrigin).norm() < 1.0);
		CHECK(services->patient()->getData("moved_ct_nl2"));
	}
}

TEST_CASE("LiverRegistrationRunner: the error description is found in an Elastix log", "[unit][plugins][org.custusx.liver]")
{
	QString folder = cx::DataLocations::getTestDataPath() + "/temp/liver_elastix_log_test";
	QDir().mkpath(folder);
	QFile log(folder + "/elastix.log");
	REQUIRE(log.open(QIODevice::WriteOnly | QIODevice::Text));
	log.write("Resolution: 0\nitk::ExceptionObject (0x1)\nDescription: Too many samples map outside moving image buffer\nERROR: elastix failed\n");
	log.close();
	CHECK(cx::LiverRegistrationRunner::findElastixError(folder + "/elastix.log") == "Too many samples map outside moving image buffer");
	CHECK(cx::LiverRegistrationRunner::findElastixError(folder + "/missing.log").isEmpty());
	QDir(folder).removeRecursively();
}

TEST_CASE("LiverRegistrationWidget: original CT and MR volumes can be registered, not deformed copies", "[unit][plugins][org.custusx.liver]")
{
	cx::ImagePtr ct = createVolume("ct", cx::imCT, "ct1");
	cx::ImagePtr mr = createVolume("mr", cx::imMR, "mr1");
	cx::ImagePtr pet = createVolume("pet", cx::imPET, "pet1");
	cx::ImagePtr deformed(new cx::Image("mr_nl1", vtkImageDataPtr()));
	deformed->setModality(cx::imMR);
	CHECK(cx::LiverRegistrationWidget::isRegistrationCandidate(ct));
	CHECK(cx::LiverRegistrationWidget::isRegistrationCandidate(mr));
	CHECK_FALSE(cx::LiverRegistrationWidget::isRegistrationCandidate(pet));
	CHECK_FALSE(cx::LiverRegistrationWidget::isRegistrationCandidate(deformed));
	CHECK_FALSE(cx::LiverRegistrationWidget::isRegistrationCandidate(cx::DataPtr()));
}
