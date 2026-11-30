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
#include <functional>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkTransformPolyDataFilter.h>
#include <vtkTransform.h>
#include <vtkSphereSource.h>
#include <vtkPlane.h>
#include <vtkClipPolyData.h>
#include <QThread>
#include <vtkImageData.h>
#include "cxLiverRegistrationRunner.h"
#include "cxLiverMeshDeformer.h"
#include "cxLayoutData.h"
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

TEST_CASE("LiverVisibilityWidget: the exam lists each volume with its own segmentations and deformed copy", "[unit][plugins][org.custusx.liver]")
{
	cxtest::TestVisServicesPtr services = cxtest::TestVisServices::create();
	cx::PatientModelServicePtr patient = services->patient();

	cx::ImagePtr ct = createMockImage(patient, "ct", cx::imCT);
	cx::ImagePtr mr = createMockImage(patient, "mr", cx::imMR);
	cx::ImagePtr crop = createMockImage(patient, "crop", cx::imCT);
	crop->get_rMd_History()->setParentSpace(ct->getUid());
	cx::ImagePtr mrDeformed = createMockImage(patient, "mr_nl", cx::imMR);
	cx::MeshPtr ctLiver = createMockMesh(patient, "ct_liver", cx::otLIVER, ct);
	cx::MeshPtr cropLiver = createMockMesh(patient, "crop_liver", cx::otLIVER, crop);
	cx::MeshPtr mrLiver = createMockMesh(patient, "mr_liver", cx::otLIVER, mr);
	cx::MeshPtr mrLesions = createMockMesh(patient, "mr_lesions", cx::otLIVER_LESIONS, mr);
	cx::MeshPtr mrLiverDeformed = createMockMesh(patient, "mr_liver_nl", cx::otLIVER, mrDeformed);

	std::vector<cx::LiverExamEntry> exam = cx::LiverVisibilityWidget::buildExam(patient->getDatas());
	REQUIRE(exam.size() == 3);
	CHECK(exam[0].volume == crop);
	CHECK(exam[1].volume == ct);
	CHECK(exam[2].volume == mr);
	REQUIRE(exam[1].meshes.size() == 1);
	CHECK(exam[1].meshes[0] == ctLiver);
	CHECK_FALSE(exam[1].deformed);
	CHECK(exam[0].meshes[0] == cropLiver);
	CHECK(exam[2].meshes.size() == 2);
	CHECK(exam[2].deformed == mrDeformed);
	REQUIRE(exam[2].deformedMeshes.size() == 1);

	CHECK(cx::LiverVisibilityWidget::findCounterpart(mr, exam[2], true) == mrDeformed);
	CHECK(cx::LiverVisibilityWidget::findCounterpart(mrDeformed, exam[2], false) == mr);
	CHECK(cx::LiverVisibilityWidget::findCounterpart(mrLiver, exam[2], true) == mrLiverDeformed);
	CHECK(cx::LiverVisibilityWidget::findCounterpart(mrLiverDeformed, exam[2], false) == mrLiver);
	CHECK_FALSE(cx::LiverVisibilityWidget::findCounterpart(mrLesions, exam[2], true));
	std::vector<cx::LiverExamEntry> found = cx::LiverVisibilityWidget::findEntries(exam, {mrLiverDeformed});
	REQUIRE(found.size() == 1);
	CHECK(found.front().volume == mr);
	CHECK(cx::LiverVisibilityWidget::findEntries(exam, {}).empty());
	CHECK(cx::LiverVisibilityWidget::isListed(mr));
	CHECK(cx::LiverVisibilityWidget::isListed(mrLiver));
	CHECK(cx::LiverVisibilityWidget::createBrowserConfig().dataGroup(mrLiver).isEmpty());

	CHECK(cx::LiverVisibilityWidget::isOverviewStructure(mrLiver));
	CHECK(cx::LiverVisibilityWidget::isOverviewStructure(mrLesions));
	CHECK_FALSE(cx::LiverVisibilityWidget::isLiverSegment(mrLiver));
	QList<cx::ORGAN_TYPE> segmentTypes = cx::LiverSegmentationWidget::organTypesFor(cx::LiverSegmentationWidget::fkLiverSegments);
	REQUIRE_FALSE(segmentTypes.isEmpty());
	cx::MeshPtr segment = createMockMesh(patient, "mr_segment", segmentTypes.first(), mr);
	CHECK(cx::LiverVisibilityWidget::createBrowserConfig().dataGroup(segment) == "Liver segments");
	CHECK(cx::LiverVisibilityWidget::isLiverSegment(segment));
	CHECK_FALSE(cx::LiverVisibilityWidget::isOverviewStructure(segment));
	ct->setDicomFrameOfReferenceUid("ctExam");
	crop->setDicomFrameOfReferenceUid("ctExam");
	mr->get_rMd_History()->setParentSpace(ct->getUid());
	exam = cx::LiverVisibilityWidget::buildExam(patient->getDatas());
	std::vector<cx::LiverExamEntry> chosen = cx::LiverVisibilityWidget::chooseDefaultEntries(exam);
	REQUIRE(chosen.size() == 2);
	CHECK(chosen[0].volume == ct);
	CHECK(chosen[1].volume == mr);
}

TEST_CASE("LiverVisibilityWidget: side by side puts each volume in the next view group of the layout", "[unit][plugins][org.custusx.liver]")
{
	cx::LayoutData layout;
	layout.resetUid("test");
	layout.resize(3, 3);
	layout.setView(0, cx::View::VIEW_3D, cx::LayoutRegion(0, 0));
	layout.setView(2, cx::ptCORONAL, cx::LayoutRegion(0, 1));
	layout.setView(2, cx::ptAXIAL, cx::LayoutRegion(1, 1));
	layout.setView(1, cx::ptAXIAL, cx::LayoutRegion(0, 2));
	layout.setView(3, cx::View::VIEW_3D, cx::LayoutRegion(1, 2));
	layout.setView(3, cx::ptAXIAL, cx::LayoutRegion(2, 2));
	std::vector<int> groups = cx::LiverVisibilityWidget::getVolumeGroups(layout);
	CHECK(groups == std::vector<int>({1, 2, 3}));
	CHECK(cx::LiverVisibilityWidget::getOverviewGroups(layout) == std::vector<int>({0}));
	CHECK(cx::LiverVisibilityWidget::assignViewGroups(2, groups) == std::vector<int>({1, 2}));
	CHECK(cx::LiverVisibilityWidget::assignViewGroups(4, groups) == std::vector<int>({1, 2, 3, -1}));
	CHECK(cx::LiverVisibilityWidget::assignViewGroups(0, groups).empty());
	CHECK(cx::LiverVisibilityWidget::chooseLayout(1).isEmpty());
	CHECK(cx::LiverVisibilityWidget::chooseLayout(2) == "LAYOUT_ORTHOGONAL_3DACS_x2");
	CHECK(cx::LiverVisibilityWidget::chooseLayout(3) == "LAYOUT_ORTHOGONAL_3DACS_x3");
	CHECK(cx::LiverVisibilityWidget::chooseLayout(4) == "LAYOUT_ORTHOGONAL_ACS_x4");
	CHECK(cx::LiverVisibilityWidget::chooseLayout(6) == "LAYOUT_ORTHOGONAL_ACS_x4");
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
	CHECK(imported.volumes.size() == 4);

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

TEST_CASE("LiverRegistrationRunner: a PET CT is registered also in the frame of reference of the fixed CT, and its PET follows it", "[unit][plugins][org.custusx.liver]")
{
	cx::ImagePtr fixed = createVolume("fixed", cx::imCT, "session");
	cx::ImagePtr petCt = createVolume("petCt", cx::imCT, "session");
	petCt->setImageType(cx::istPET_CT);
	petCt->get_rMd_History()->setParentSpace(fixed->getUid());
	cx::ImagePtr pet = createVolume("pet", cx::imPET, "session");
	pet->get_rMd_History()->setParentSpace(petCt->getUid());
	cx::ImagePtr otherPetCt = createVolume("otherPetCt", cx::imCT, "petCtFrame");
	otherPetCt->setImageType(cx::istPET_CT);
	otherPetCt->get_rMd_History()->setParentSpace(fixed->getUid());
	cx::ImagePtr otherPet = createVolume("otherPet", cx::imPET, "petFrame");
	otherPet->get_rMd_History()->setParentSpace(otherPetCt->getUid());

	std::vector<cx::ImagePtr> volumes = {fixed, petCt, pet, otherPetCt, otherPet};
	std::vector<cx::ImagePtr> registered = cx::LiverRegistrationRunner::findVolumesToRegister(fixed, volumes);
	REQUIRE(registered.size() == 2);
	CHECK(std::find(registered.begin(), registered.end(), petCt) != registered.end());
	CHECK(std::find(registered.begin(), registered.end(), otherPetCt) != registered.end());
}

TEST_CASE("LiverVisibilityWidget: a PET is shown on top of its CT in the same view group", "[unit][plugins][org.custusx.liver]")
{
	std::vector<cx::LiverExamEntry> exam(4);
	exam[0].volume = createVolume("ct", cx::imCT, "ct1");
	exam[1].volume = createVolume("petCt", cx::imCT, "pet1");
	exam[2].volume = createVolume("pet", cx::imPET, "pet1");
	exam[2].volume->get_rMd_History()->setParentSpace(exam[1].volume->getUid());
	exam[3].volume = createVolume("mr", cx::imMR, "mr1");
	exam[1].volume->get_rMd_History()->setParentSpace(exam[0].volume->getUid());
	exam[3].volume->get_rMd_History()->setParentSpace(exam[0].volume->getUid());

	std::vector<cx::LiverExamEntry> entries = {exam[0], exam[2], exam[3]};
	std::vector<std::vector<cx::LiverExamEntry> > groups = cx::LiverVisibilityWidget::groupOverlays(exam, entries);
	REQUIRE(groups.size() == 3);
	CHECK(groups[0].size() == 1);
	REQUIRE(groups[1].size() == 2);
	CHECK(groups[1][0].volume == exam[1].volume);
	CHECK(groups[1][1].volume == exam[2].volume);
	CHECK(groups[2][0].volume == exam[3].volume);

	entries = {exam[0], exam[1], exam[2]};
	groups = cx::LiverVisibilityWidget::groupOverlays(exam, entries);
	REQUIRE(groups.size() == 2);
	REQUIRE(groups[1].size() == 2);
	CHECK(groups[1][1].volume == exam[2].volume);

	entries = {exam[3], exam[2], exam[0]};
	groups = cx::LiverVisibilityWidget::groupOverlays(exam, entries);
	REQUIRE(groups.size() == 3);
	CHECK(groups[0][0].volume == exam[0].volume);
	CHECK(groups[1][0].volume == exam[3].volume);
	CHECK(groups[2][0].volume == exam[1].volume);
}

TEST_CASE("LiverRegistrationRunner: the liver parameter files exist", "[unit][plugins][org.custusx.liver]")
{
	REQUIRE(cx::LiverRegistrationRunner::getParameterFiles().size() == 1);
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
	cx::Transform3D moved = cx::createTransformTranslate(cx::Vector3D(30, -20, 15)) * cx::createTransformRotateZ(0.05) * cx::createTransformRotateX(-0.03);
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

TEST_CASE("LiverRegistrationRunner: a partial liver is moved without large rotations", "[unit][plugins][org.custusx.liver]")
{
	cx::Vector3D center(100, 120, 80);
	cx::Vector3D radii(80, 60, 40);
	vtkPolyDataPtr fixedLiver = cx::LiverRegistrationRunner::getLiverInRefSpace(createEllipsoid("fixed", center, radii));
	cx::Transform3D moved = cx::createTransformTranslate(cx::Vector3D(30, -20, 150));
	vtkSmartPointer<vtkPlane> plane = vtkSmartPointer<vtkPlane>::New();
	plane->SetOrigin(center.data());
	plane->SetNormal(1, 0.3, 0.2);
	vtkSmartPointer<vtkClipPolyData> clip = vtkSmartPointer<vtkClipPolyData>::New();
	clip->SetInputData(fixedLiver);
	clip->SetClipFunction(plane);
	clip->Update();
	vtkPolyDataPtr part = clip->GetOutput();
	cx::MeshPtr movingLiver(new cx::Mesh("moving", "moving", part));
	movingLiver->get_rMd_History()->setRegistration(moved);

	cx::Transform3D delta = cx::LiverRegistrationRunner::registerSurfaces(fixedLiver, cx::LiverRegistrationRunner::getLiverInRefSpace(movingLiver), nullptr, nullptr);
	CHECK(cx::LiverRegistrationRunner::getRotationAngle(delta) <= cx::LiverRegistrationRunner::mMaxRotation);
	CHECK(((delta * moved).coord(center) - center).norm() < 3.0);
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
		vtkImageDataPtr petData = vtkImageDataPtr::New();
		petData->DeepCopy(fixed->getBaseVtkImageData());
		cx::ImagePtr pet(new cx::Image("pet", petData, "PET"));
		pet->setModality(cx::imPET);
		pet->get_rMd_History()->setRegistration(moving->get_rMd());
		pet->get_rMd_History()->setParentSpace(moving->getUid());
		services->patient()->insertData(fixed);
		services->patient()->insertData(moving);
		services->patient()->insertData(pet);
		services->patient()->insertData(fixedLiver);
		services->patient()->insertData(movingLiver);
		fixture.saveSession();

		bool finished = false;
		QObject::connect(&runner, &cx::LiverRegistrationRunner::finished, [&finished]() { finished = true; });
		runner.setDeformSegmentations(true);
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
		CHECK_FALSE(services->patient()->getData("moved_ct_nl"));
		CHECK(cx::LiverRegistrationRunner::findChildPet(services->patient(), moving) == pet);
		std::set<QString> petCopies = cx::LiverRegistrationRunner::findCopies(services->patient(), pet);
		INFO("PET copies: " + QStringList(QList<QString>(petCopies.begin(), petCopies.end())).join(", ").toStdString());
		CHECK(petCopies.size() == 1);
		std::vector<cx::MeshPtr> deformedMeshes = cx::LiverRegistrationRunner::findSegmentations(services->patient(), services->patient()->getData<cx::Image>("moved_ct_nl2"));
		REQUIRE(deformedMeshes.size() == 1);
		cx::Vector3D deformedCenter = deformedMeshes[0]->get_rMd().coord(deformedMeshes[0]->boundingBox().center());
		cx::Vector3D fixedCenter = fixedLiver->get_rMd().coord(fixedLiver->boundingBox().center());
		INFO("Deformed liver center distance: " + std::to_string((deformedCenter - fixedCenter).norm()));
		CHECK((deformedCenter - fixedCenter).norm() < 2.0);
		CHECK_FALSE(QDir(services->patient()->getActivePatientFolder() + "/org.custusx.registration.method.commandline/masks").exists());
	}
}

namespace
{
QString writeField(QString folder, std::function<cx::Vector3D(cx::Vector3D)> displacement)
{
	QDir().mkpath(folder);
	QFile header(folder + "/field.mhd");
	header.open(QIODevice::WriteOnly | QIODevice::Text);
	header.write("ObjectType = Image\nNDims = 3\nBinaryData = True\nBinaryDataByteOrderMSB = False\nOffset = 10 20 30\n"
				 "TransformMatrix = 1 0 0 0 1 0 0 0 1\nElementSpacing = 2 2 2\nDimSize = 21 21 21\n"
				 "ElementNumberOfChannels = 3\nElementType = MET_FLOAT\nElementDataFile = field.raw\n");
	header.close();
	std::vector<float> values;
	for (int z = 0; z < 21; ++z)
	{
		for (int y = 0; y < 21; ++y)
		{
			for (int x = 0; x < 21; ++x)
			{
				cx::Vector3D u = displacement(cx::Vector3D(10 + 2 * x, 20 + 2 * y, 30 + 2 * z));
				values.push_back(u[0]);
				values.push_back(u[1]);
				values.push_back(u[2]);
			}
		}
	}
	QFile raw(folder + "/field.raw");
	raw.open(QIODevice::WriteOnly);
	raw.write(reinterpret_cast<const char*>(values.data()), values.size() * sizeof(float));
	raw.close();
	return folder + "/field.mhd";
}
}

TEST_CASE("LiverMeshDeformer: a deformation field is read and inverted", "[unit][plugins][org.custusx.liver]")
{
	QString folder = cx::DataLocations::getTestDataPath() + "/temp/liver_field_test";
	cx::LiverMeshDeformer::Field shift = cx::LiverMeshDeformer::readField(writeField(folder, [](cx::Vector3D) { return cx::Vector3D(5, -3, 2); }));
	REQUIRE(shift.displacement);
	CHECK((cx::LiverMeshDeformer::getDisplacement(shift, cx::Vector3D(25, 35, 45)) - cx::Vector3D(5, -3, 2)).norm() < 1e-4);
	CHECK((cx::LiverMeshDeformer::invert(shift, cx::Vector3D(25, 35, 45)) - cx::Vector3D(20, 38, 43)).norm() < 1e-3);

	cx::LiverMeshDeformer::Field stretch = cx::LiverMeshDeformer::readField(writeField(folder, [](cx::Vector3D p) { return cx::Vector3D(0.1 * (p[0] - 10), 0, 0); }));
	REQUIRE(stretch.displacement);
	CHECK(std::abs(cx::LiverMeshDeformer::getDisplacement(stretch, cx::Vector3D(15, 30, 40))[0] - 0.5) < 1e-4);
	cx::Vector3D inverse = cx::LiverMeshDeformer::invert(stretch, cx::Vector3D(32, 30, 40));
	CHECK((inverse - cx::Vector3D(30, 30, 40)).norm() < 0.02);

	vtkPolyDataPtr points = vtkPolyDataPtr::New();
	vtkPointsPtr coordinates = vtkPointsPtr::New();
	coordinates->InsertNextPoint(2, 0, 0);
	points->SetPoints(coordinates);
	vtkPolyDataPtr moved = cx::LiverMeshDeformer::deform(stretch, points, cx::createTransformTranslate(cx::Vector3D(30, 30, 40)), cx::createTransformTranslate(cx::Vector3D(-30, -30, -40)));
	CHECK(std::abs(moved->GetPoint(0)[0]) < 0.02);
	CHECK_FALSE(cx::LiverMeshDeformer::readField(folder + "/missing.mhd").displacement);
	QDir(folder).removeRecursively();
}

TEST_CASE("LiverMeshDeformer: the field is written on a coarse grid", "[unit][plugins][org.custusx.liver]")
{
	QString folder = cx::DataLocations::getTestDataPath() + "/temp/liver_field_parameters_test";
	QDir().mkpath(folder);
	QFile file(folder + "/TransformParameters.1.txt");
	REQUIRE(file.open(QIODevice::WriteOnly | QIODevice::Text));
	file.write("(Transform \"BSplineTransform\")\n(Size 512 512 101)\n(Spacing 0.5 0.5 1.5)\n(Origin 1 2 3)\n(ResultImageFormat \"nii\")\n");
	file.close();
	REQUIRE(cx::LiverMeshDeformer::writeFieldParameters(folder + "/TransformParameters.1.txt", folder + "/field.txt", 3));
	QFile written(folder + "/field.txt");
	REQUIRE(written.open(QIODevice::ReadOnly | QIODevice::Text));
	QString text = QString::fromUtf8(written.readAll());
	CHECK(text.contains("(Size 87 87 51)"));
	CHECK(text.contains("(Spacing 3 3 3)"));
	CHECK(text.contains("(Origin 1 2 3)"));
	CHECK(text.contains("(Transform \"BSplineTransform\")"));
	CHECK(text.contains("(ResultImageFormat \"mhd\")"));
	CHECK_FALSE(text.contains("nii"));
	QDir(folder).removeRecursively();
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
