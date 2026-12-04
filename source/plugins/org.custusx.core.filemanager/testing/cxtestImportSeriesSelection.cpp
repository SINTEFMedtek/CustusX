/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "catch.hpp"
#include <QDomDocument>
#include <QDomElement>
#include <vtkImageData.h>
#include "cxImportSeriesSelection.h"
#include "cxImportPreview.h"
#include "cxDicomConverter.h"
#include "cxDicomImageReader.h"
#include "cxImage.h"
#include "cxDicomImageInfo.h"
#include "cxtestUtilities.h"

namespace
{
cx::ImportSeriesInfo createSeries(QString modality, QString frameOfReference, int slices, int inPlane = 512)
{
	cx::ImportSeriesInfo retval;
	retval.isImage = true;
	retval.isDicom = true;
	retval.modality = modality;
	retval.frameOfReferenceUid = frameOfReference;
	retval.slices = slices;
	retval.voxels = double(inPlane) * inPlane * slices;
	return retval;
}
}

namespace cxtest
{

TEST_CASE("ImportSeriesSelection: a single series is always selected", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::ImportSeriesInfo> series;
	series.push_back(createSeries("CT", "for1", 1));
	std::vector<cx::ImportSeriesChoice> choices = cx::ImportSeriesSelection::recommend(series);
	REQUIRE(choices.size() == 1);
	CHECK(choices[0].selected);
}

TEST_CASE("ImportSeriesSelection: series with few slices are not selected", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::ImportSeriesInfo> series;
	series.push_back(createSeries("CT", "for1", 3));
	series.push_back(createSeries("CT", "for1", 200));
	std::vector<cx::ImportSeriesChoice> choices = cx::ImportSeriesSelection::recommend(series);
	CHECK_FALSE(choices[0].selected);
	CHECK(choices[0].reason.contains("3 slices"));
	CHECK(choices[1].selected);
}

TEST_CASE("ImportSeriesSelection: the largest series per modality and frame of reference is selected", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::ImportSeriesInfo> series;
	series.push_back(createSeries("CT", "for1", 100));
	series.push_back(createSeries("CT", "for1", 300));
	series.push_back(createSeries("CT", "for1", 300, 256));
	series.push_back(createSeries("MR", "for1", 50));
	series.push_back(createSeries("CT", "for2", 80));
	std::vector<cx::ImportSeriesChoice> choices = cx::ImportSeriesSelection::recommend(series);
	CHECK_FALSE(choices[0].selected);
	CHECK(choices[1].selected);
	CHECK_FALSE(choices[2].selected);
	CHECK(choices[3].selected);
	CHECK(choices[4].selected);
}

TEST_CASE("ImportSeriesSelection: all series are selected when none has many slices", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::ImportSeriesInfo> series;
	series.push_back(createSeries("CR", "for1", 1));
	series.push_back(createSeries("CR", "for1", 1));
	std::vector<cx::ImportSeriesChoice> choices = cx::ImportSeriesSelection::recommend(series);
	CHECK(choices[0].selected);
	CHECK(choices[1].selected);
}

TEST_CASE("ImportSeriesSelection: series without a frame of reference are not compared", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::ImportSeriesInfo> series;
	series.push_back(createSeries("CT", "", 100));
	series.push_back(createSeries("CT", "", 200));
	std::vector<cx::ImportSeriesChoice> choices = cx::ImportSeriesSelection::recommend(series);
	CHECK(choices[0].selected);
	CHECK(choices[1].selected);
}

TEST_CASE("ImportSeriesSelection: the chosen parent never makes a cycle", "[unit][org.custusx.core.filemanager]")
{
	std::vector<QString> uids;
	uids.push_back("child");
	uids.push_back("root");
	uids.push_back("other");
	std::vector<int> parents;
	parents.push_back(1);
	parents.push_back(-1);
	parents.push_back(-1);

	CHECK(cx::ImportSeriesSelection::resolveParent(0, "child", uids, parents) == "root");
	CHECK(cx::ImportSeriesSelection::resolveParent(1, "child", uids, parents) == "");
	CHECK(cx::ImportSeriesSelection::resolveParent(2, "child", uids, parents) == "child");
	CHECK(cx::ImportSeriesSelection::resolveParent(1, "existing", uids, parents) == "existing");
	CHECK(cx::ImportSeriesSelection::resolveParent(2, "other", uids, parents) == "");
}

TEST_CASE("ImportSeriesSelection: data that are not images are always selected", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::ImportSeriesInfo> series;
	series.push_back(cx::ImportSeriesInfo());
	series.push_back(createSeries("CT", "for1", 100));
	series.push_back(createSeries("CT", "for1", 200));
	std::vector<cx::ImportSeriesChoice> choices = cx::ImportSeriesSelection::recommend(series);
	CHECK(choices[0].selected);
	CHECK_FALSE(choices[1].selected);
	CHECK(choices[2].selected);
}

TEST_CASE("ImportSeriesSelection: series get the largest series of the same modality as parent, and the largest CT is on top", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::ImportSeriesInfo> series;
	series.push_back(createSeries("CT", "for1", 100));
	series.push_back(createSeries("CT", "for1", 300));
	series.push_back(createSeries("MR", "for1", 50));
	series.push_back(createSeries("CT", "for2", 80));
	series.push_back(createSeries("CT", "", 80));
	series.push_back(createSeries("CT", "", 90));
	std::vector<bool> selected(series.size(), true);

	std::vector<int> parents = cx::ImportSeriesSelection::findParents(series, selected);
	CHECK(parents[0] == 1);
	CHECK(parents[1] == -1);
	CHECK(parents[2] == 1);
	CHECK(parents[3] == 1);
	CHECK(parents[4] == 1);
	CHECK(parents[5] == 1);
}

TEST_CASE("ImportSeriesSelection: images that aren't from DICOM get no parents", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::ImportSeriesInfo> series;
	series.push_back(createSeries("CT", "", 300));
	series.push_back(createSeries("CT", "", 100));
	series.push_back(createSeries("PET", "", 100, 200));
	series.push_back(createSeries("MR", "for1", 50));
	series[0].isDicom = false;
	series[1].isDicom = false;
	series[2].isDicom = false;
	std::vector<bool> selected(series.size(), true);

	std::vector<int> parents = cx::ImportSeriesSelection::findParents(series, selected);
	CHECK(parents[0] == -1);
	CHECK(parents[1] == -1);
	CHECK(parents[2] == -1);
	CHECK(parents[3] == -1);
}

TEST_CASE("ImportSeriesSelection: DICOM series get their parents also when images that aren't from DICOM are imported with them", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::ImportSeriesInfo> series;
	series.push_back(createSeries("CT", "for1", 200));
	series.push_back(createSeries("MR", "for1", 50));
	series.push_back(createSeries("CT", "", 400));
	series.push_back(createSeries("PET", "petExam", 200, 200));
	series.push_back(createSeries("CT", "", 200));
	series[2].isDicom = false;
	series[4].isDicom = false;
	std::vector<bool> selected(series.size(), true);

	std::vector<int> parents = cx::ImportSeriesSelection::findParents(series, selected);
	CHECK(parents[0] == -1);
	CHECK(parents[1] == 0);
	CHECK(parents[2] == -1);
	CHECK(parents[3] == 0);
	CHECK(parents[4] == -1);
	std::vector<int> petCts = cx::ImportSeriesSelection::pairPetCts(series);
	CHECK(petCts[3] == 0);
}

TEST_CASE("ImportSeriesSelection: without a CT the largest series is on top", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::ImportSeriesInfo> series;
	series.push_back(createSeries("MR", "for1", 100));
	series.push_back(createSeries("PET", "for2", 50));
	series.push_back(createSeries("MR", "for3", 40));
	std::vector<bool> selected(series.size(), true);

	std::vector<int> parents = cx::ImportSeriesSelection::findParents(series, selected);
	CHECK(parents[0] == -1);
	CHECK(parents[1] == 0);
	CHECK(parents[2] == 0);
}

TEST_CASE("ImportSeriesSelection: series not selected for import get no children", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::ImportSeriesInfo> series;
	series.push_back(createSeries("CT", "for1", 100));
	series.push_back(createSeries("CT", "for1", 300));
	series.push_back(createSeries("CT", "for1", 200));
	std::vector<bool> selected;
	selected.push_back(true);
	selected.push_back(false);
	selected.push_back(true);

	std::vector<int> parents = cx::ImportSeriesSelection::findParents(series, selected);
	CHECK(parents[0] == 2);
	CHECK(parents[1] == -1);
	CHECK(parents[2] == -1);
}

TEST_CASE("ImportSeriesSelection: a PET stays under the CT of its own exam", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::ImportSeriesInfo> series;
	series.push_back(createSeries("PET", "petExam", 200, 200));
	series.push_back(createSeries("CT", "petExam", 300, 512));
	series.push_back(createSeries("CT", "thoraxExam", 250, 512));
	series[1].isPetCT = true;
	std::vector<bool> selected(series.size(), true);

	std::vector<int> parents = cx::ImportSeriesSelection::findParents(series, selected);
	CHECK(parents[0] == 1);
	CHECK(parents[1] == 2);
	CHECK(parents[2] == -1);
}

TEST_CASE("ImportSeriesSelection: the CT and PET series are found among overview images", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::ImportSeriesInfo> series;
	series.push_back(createSeries("CT", "thoraxExam", 2));
	series.push_back(createSeries("CT", "thoraxExam", 300));
	series.push_back(createSeries("CT", "thoraxExam", 150));
	series.push_back(createSeries("PET", "petExam", 200, 200));
	series.push_back(createSeries("CT", "petExam", 250));
	series.push_back(createSeries("CT", "petExam", 3));

	cx::ImportCtPetChoice choice = cx::ImportSeriesSelection::chooseCtAndPet(series);
	CHECK(choice.thoraxCt == 1);
	CHECK(choice.pet == 3);
	CHECK(choice.petCt == 4);
}

TEST_CASE("ImportSeriesSelection: without a frame of reference the PET CT has the slice count of the PET", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::ImportSeriesInfo> series;
	series.push_back(createSeries("PET", "", 200, 200));
	series.push_back(createSeries("CT", "", 200));
	series.push_back(createSeries("CT", "", 300));

	cx::ImportCtPetChoice choice = cx::ImportSeriesSelection::chooseCtAndPet(series);
	CHECK(choice.pet == 0);
	CHECK(choice.petCt == 1);
	CHECK(choice.thoraxCt == 2);
}

TEST_CASE("ImportSeriesSelection: the PET CT is found also when it shares the frame of reference of the thorax CT", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::ImportSeriesInfo> series;
	series.push_back(createSeries("PET", "session", 200, 200));
	series.push_back(createSeries("CT", "session", 200, 256));
	series.push_back(createSeries("CT", "session", 400, 512));

	cx::ImportCtPetChoice choice = cx::ImportSeriesSelection::chooseCtAndPet(series);
	CHECK(choice.pet == 0);
	CHECK(choice.petCt == 1);
	CHECK(choice.thoraxCt == 2);
}

TEST_CASE("ImportSeriesSelection: no thorax CT is chosen when two exams are possible", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::ImportSeriesInfo> series;
	series.push_back(createSeries("CT", "exam1", 300));
	series.push_back(createSeries("CT", "exam2", 300));

	cx::ImportCtPetChoice choice = cx::ImportSeriesSelection::chooseCtAndPet(series);
	CHECK(choice.thoraxCt == -1);
	CHECK(choice.pet == -1);
}

TEST_CASE("ImportSeriesSelection: info is read from the image", "[unit][org.custusx.core.filemanager]")
{
	cx::ImagePtr image = cxtest::Utilities::create3DImage(Eigen::Array3i(4, 5, 6), 100);
	image->setModality(cx::imCT);
	image->setDicomFrameOfReferenceUid("1.2.3");

	cx::ImportSeriesInfo info = cx::ImportSeriesSelection::createInfo(image);
	CHECK(info.isImage);
	CHECK(info.modality == "CT");
	CHECK(info.frameOfReferenceUid == "1.2.3");
	CHECK(info.slices == 6);
	CHECK(info.voxels == Approx(120));
	CHECK_FALSE(cx::ImportSeriesSelection::createInfo(cx::DataPtr()).isImage);
}

TEST_CASE("ImportPreview: middle slice is scaled down and windowed", "[unit][org.custusx.core.filemanager]")
{
	cx::ImagePtr image = cxtest::Utilities::create3DImage(Eigen::Array3i(40, 20, 5), 100);
	vtkImageDataPtr volume = image->getBaseVtkImageData();

	QImage preview = cx::ImportPreview::createMiddleSlice(volume, 200, 100, 10);
	CHECK(preview.width() == 10);
	CHECK(preview.height() == 5);
	CHECK(qGray(preview.pixel(0, 0)) == 128);

	QImage dark = cx::ImportPreview::createMiddleSlice(volume, 10, 200, 10);
	CHECK(qGray(dark.pixel(0, 0)) == 0);

	QImage bright = cx::ImportPreview::createMiddleSlice(volume, 10, 0, 10);
	CHECK(qGray(bright.pixel(0, 0)) == 255);
}

TEST_CASE("ImportPreview: color images use the mean of the color components", "[unit][org.custusx.core.filemanager]")
{
	vtkImageDataPtr volume = vtkImageDataPtr::New();
	volume->SetExtent(0, 1, 0, 1, 0, 0);
	volume->AllocateScalars(VTK_UNSIGNED_CHAR, 3);
	for (int j = 0; j <= 1; ++j)
	{
		for (int i = 0; i <= 1; ++i)
		{
			volume->SetScalarComponentFromDouble(i, j, 0, 0, 255);
			volume->SetScalarComponentFromDouble(i, j, 0, 1, 0);
			volume->SetScalarComponentFromDouble(i, j, 0, 2, 0);
		}
	}
	QImage preview = cx::ImportPreview::createMiddleSlice(volume, 255, 127.5, 10);
	CHECK(qGray(preview.pixel(0, 0)) == 85);
}

TEST_CASE("ImportPreview: no preview without an image", "[unit][org.custusx.core.filemanager]")
{
	CHECK(cx::ImportPreview::createMiddleSlice(vtkImageDataPtr(), 100, 50, 256).isNull());
}

TEST_CASE("ImportPreview: each slice can be shown", "[unit][org.custusx.core.filemanager]")
{
	vtkImageDataPtr volume = vtkImageDataPtr::New();
	volume->SetExtent(0, 1, 0, 1, 10, 12);
	volume->AllocateScalars(VTK_UNSIGNED_CHAR, 1);
	for (int k = 10; k <= 12; ++k)
	{
		for (int j = 0; j <= 1; ++j)
		{
			for (int i = 0; i <= 1; ++i)
			{
				volume->SetScalarComponentFromDouble(i, j, k, 0, (k - 10) * 100);
			}
		}
	}
	CHECK(cx::ImportPreview::getSliceCount(volume) == 3);
	CHECK(qGray(cx::ImportPreview::createSlice(volume, 0, 200, 100, 10).pixel(0, 0)) == 0);
	CHECK(qGray(cx::ImportPreview::createSlice(volume, 1, 200, 100, 10).pixel(0, 0)) == 128);
	CHECK(qGray(cx::ImportPreview::createSlice(volume, 2, 200, 100, 10).pixel(0, 0)) == 255);
	CHECK(cx::ImportPreview::createSlice(volume, 3, 200, 100, 10).isNull());
	CHECK(cx::ImportPreview::createSlice(volume, -1, 200, 100, 10).isNull());
}

TEST_CASE("ImportPreview: the left and right arrow keys step one slice", "[unit][org.custusx.core.filemanager]")
{
	CHECK(cx::ImportPreview::getSliceStep(Qt::Key_Right) == 1);
	CHECK(cx::ImportPreview::getSliceStep(Qt::Key_Left) == -1);
	CHECK(cx::ImportPreview::getSliceStep(Qt::Key_Up) == 0);
}

TEST_CASE("DicomConverter: one summary line per series", "[unit][org.custusx.core.filemanager]")
{
	std::map<QString, int> none;
	std::map<QString, int> warnings;
	warnings["missing image orientation, identity orientation used"] = 12;
	std::map<QString, int> notes;
	notes["missing Window Center"] = 12;

	QString ok = cx::DicomConverter::formatSeriesSummary("DICOM series 3 \"Thorax\"", true, "", 0, none, none);
	CHECK(ok == "DICOM series 3 \"Thorax\"");

	QString failed = cx::DicomConverter::formatSeriesSummary("DICOM series 4 \"Scout\"", false, "uneven slice spacing", 2, warnings, notes);
	CHECK(failed == "DICOM series 4 \"Scout\": not imported: uneven slice spacing; 2 localizer images ignored; "
					"missing image orientation, identity orientation used (12 files); missing Window Center (12 files)");
}

TEST_CASE("DicomConverter: only series with problems are logged", "[unit][org.custusx.core.filemanager]")
{
	CHECK(cx::DicomConverter::getSummaryLevel(true, "", false) == cx::DicomConverter::slNONE);
	CHECK(cx::DicomConverter::getSummaryLevel(true, "", true) == cx::DicomConverter::slWARNING);
	CHECK(cx::DicomConverter::getSummaryLevel(false, "no readable images", false) == cx::DicomConverter::slSKIPPED);
	CHECK(cx::DicomConverter::getSummaryLevel(false, "no readable images", true) == cx::DicomConverter::slWARNING);
	CHECK(cx::DicomConverter::getSummaryLevel(false, "gantry tilt 0.1", false) == cx::DicomConverter::slWARNING);
}

TEST_CASE("DicomImageReader: distance between frames", "[unit][org.custusx.core.filemanager]")
{
	QVector<double> x;
	QVector<double> y;
	QVector<double> z;
	x << 0 << 0 << 3;
	y << 0 << 0 << 4;
	z << 0 << 2 << 2;
	CHECK(cx::DicomImageReader::distanceBetweenFrames(x, y, z, 1) == Approx(2));
	CHECK(cx::DicomImageReader::distanceBetweenFrames(x, y, z, 2) == Approx(5));
	CHECK(cx::DicomImageReader::distanceBetweenFrames(x, y, z, 0) == Approx(0));
	CHECK(cx::DicomImageReader::distanceBetweenFrames(x, y, z, 3) == Approx(0));
}


TEST_CASE("ImportSeriesSelection: an original series is recommended before a larger derived one", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::ImportSeriesInfo> series;
	series.push_back(createSeries("CT", "for1", 300));
	series.push_back(createSeries("CT", "for1", 400));
	series[1].isDerived = true;

	std::vector<cx::ImportSeriesChoice> choices = cx::ImportSeriesSelection::recommend(series);
	CHECK(choices[0].selected);
	CHECK_FALSE(choices[1].selected);
	CHECK(choices[1].reason.contains("Derived"));
}

TEST_CASE("ImportSeriesSelection: the thorax CT is the sharp kernel series of a chest exam", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::ImportSeriesInfo> series;
	series.push_back(createSeries("CT", "abdomen", 300));
	series.push_back(createSeries("CT", "chest", 300));
	series.push_back(createSeries("CT", "chest", 300));
	series[0].isAbdomen = true;
	series[1].isChest = true;
	series[2].isChest = true;
	series[2].hasSharpKernel = true;

	cx::ImportCtPetChoice choice = cx::ImportSeriesSelection::chooseCtAndPet(series);
	CHECK(choice.thoraxCt == 2);
}

TEST_CASE("ImportSeriesSelection: without body parts, two CT exams are not guessed between", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::ImportSeriesInfo> series;
	series.push_back(createSeries("CT", "exam1", 300));
	series.push_back(createSeries("CT", "exam2", 300));

	CHECK(cx::ImportSeriesSelection::chooseCtAndPet(series).thoraxCt == -1);
}

TEST_CASE("ImportSeriesSelection: the liver CT is an original abdomen CT with contrast, and the liver MR a T1 with contrast", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::ImportSeriesInfo> series;
	series.push_back(createSeries("CT", "chest", 400));
	series.push_back(createSeries("CT", "abdomen", 300));
	series.push_back(createSeries("CT", "abdomen", 300));
	series.push_back(createSeries("CT", "abdomen", 500));
	series.push_back(createSeries("MR", "mr", 100));
	series.push_back(createSeries("MR", "mr", 80));
	series[0].isChest = true;
	series[1].isAbdomen = true;
	series[2].isAbdomen = true;
	series[2].hasContrast = true;
	series[3].isAbdomen = true;
	series[3].hasContrast = true;
	series[3].isDerived = true;
	series[5].isMRT1 = true;
	series[5].hasContrast = true;

	cx::ImportLiverChoice choice = cx::ImportSeriesSelection::chooseLiverSeries(series);
	CHECK(choice.ct == 2);
	CHECK(choice.mr == 5);
}

TEST_CASE("ImportSeriesSelection: for the liver, the best CT and MR of each exam are recommended", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::ImportSeriesInfo> series;
	series.push_back(createSeries("CT", "ct1", 300));
	series.push_back(createSeries("CT", "ct1", 300));
	series.push_back(createSeries("CT", "ct2", 200));
	series.push_back(createSeries("MR", "mr1", 100));
	series.push_back(createSeries("MR", "mr1", 100));
	series.push_back(createSeries("MR", "mr2", 50));
	series.push_back(createSeries("US", "us", 300));
	series.push_back(createSeries("CT", "ct1", 2));
	series[1].hasContrast = true;
	series[4].isMRT1 = true;

	cx::ImportLiverChoice choice = cx::ImportSeriesSelection::chooseLiverSeries(series);
	CHECK(choice.ct == 1);
	CHECK(choice.mr == 4);
	CHECK(choice.all.size() == 4);

	std::vector<cx::ImportSeriesChoice> recommended = cx::ImportSeriesSelection::recommendForLiver(series);
	std::vector<bool> expected = {false, true, true, false, true, true, false, false};
	for (unsigned i = 0; i < series.size(); ++i)
	{
		INFO(QString("series %1: %2").arg(i).arg(recommended[i].reason).toStdString());
		CHECK(recommended[i].selected == expected[i]);
	}
	CHECK(recommended[6].reason.contains("Only CT, MR and PET"));
}

TEST_CASE("ImportSeriesSelection: for the liver, the N best or all useful CT and MR series can be chosen", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::ImportSeriesInfo> series;
	series.push_back(createSeries("CT", "f1", 300));
	series.push_back(createSeries("CT", "f1", 400));
	series.push_back(createSeries("CT", "f2", 200));
	series.push_back(createSeries("CT", "f1", 300));
	series.push_back(createSeries("MR", "f3", 100));
	series.push_back(createSeries("MR", "f3", 100));
	series.push_back(createSeries("MR", "f4", 100));
	series.push_back(createSeries("MR", "f3", 100));
	series.push_back(createSeries("MR", "f3", 5));
	series[0].hasContrast = true;
	series[3].isDerived = true;
	series[4].hasContrast = true;
	series[4].isMRT1 = true;
	series[7].isMRT1 = true;

	CHECK(cx::ImportSeriesSelection::chooseLiverSeries(series, 0, 0).all == std::vector<int>({0, 2, 4, 6}));
	CHECK(cx::ImportSeriesSelection::chooseLiverSeries(series, 1, 1).all == std::vector<int>({0, 4}));
	CHECK(cx::ImportSeriesSelection::chooseLiverSeries(series, 2, 2).all == std::vector<int>({0, 2, 4, 6}));
	CHECK(cx::ImportSeriesSelection::chooseLiverSeries(series, 3, 3).all == std::vector<int>({0, 2, 1, 4, 6, 7}));
	CHECK(cx::ImportSeriesSelection::chooseLiverSeries(series, -1, -1).all == std::vector<int>({0, 2, 1, 4, 6, 7, 5}));
	CHECK(cx::ImportSeriesSelection::chooseLiverSeries(series, -1, -1).ct == 0);
	CHECK(cx::ImportSeriesSelection::chooseLiverSeries(series, -1, -1).mr == 4);
	std::vector<cx::ImportSeriesChoice> recommended = cx::ImportSeriesSelection::recommendForLiver(series, -1, -1);
	CHECK_FALSE(recommended[3].selected);
	CHECK_FALSE(recommended[8].selected);
	CHECK(recommended[5].selected);
}

TEST_CASE("ImportSeriesSelection: series with thin slices, fine pixels and enough coverage are preferred", "[unit][org.custusx.core.filemanager]")
{
	cx::ImportSeriesInfo ct = createSeries("CT", "f1", 300);
	ct.sliceSpacing = 1;
	ct.pixelSpacing = 0.7;
	ct.coverage = 299;
	CHECK(cx::ImportSeriesSelection::isUseful(ct));
	cx::ImportSeriesInfo thick = ct;
	thick.sliceSpacing = 5;
	CHECK_FALSE(cx::ImportSeriesSelection::isUseful(thick));
	cx::ImportSeriesInfo short_ = ct;
	short_.coverage = 50;
	CHECK_FALSE(cx::ImportSeriesSelection::isUseful(short_));
	cx::ImportSeriesInfo coarse = ct;
	coarse.pixelSpacing = 2;
	CHECK_FALSE(cx::ImportSeriesSelection::isUseful(coarse));
	cx::ImportSeriesInfo mr = createSeries("MR", "f2", 30);
	mr.sliceSpacing = 5;
	mr.pixelSpacing = 1.5;
	mr.coverage = 145;
	CHECK(cx::ImportSeriesSelection::isUseful(mr));
	cx::ImportSeriesInfo unknown = createSeries("CT", "f1", 30);
	CHECK(cx::ImportSeriesSelection::isUseful(unknown));
	cx::ImportSeriesInfo pet = createSeries("PET", "f3", 200);
	pet.sliceSpacing = 4;
	pet.pixelSpacing = 4;
	CHECK(cx::ImportSeriesSelection::isUseful(pet));

	std::vector<cx::ImportSeriesInfo> series = {thick, ct, coarse};
	CHECK(cx::ImportSeriesSelection::preferUseful(series, {0, 1, 2}) == std::vector<int>({1}));
	CHECK(cx::ImportSeriesSelection::preferUseful(series, {0, 2}) == std::vector<int>({0, 2}));

	thick.hasContrast = true;
	thick.voxels = 2 * ct.voxels;
	std::vector<cx::ImportSeriesInfo> liver = {thick, ct, mr};
	CHECK(cx::ImportSeriesSelection::chooseLiverSeries(liver).ct == 1);
	CHECK(cx::ImportSeriesSelection::chooseLiverSeries(liver, -1, -1).all == std::vector<int>({1, 2}));

	thick.isChest = true;
	cx::ImportSeriesInfo otherExam = ct;
	otherExam.frameOfReferenceUid = "f9";
	otherExam.isChest = true;
	otherExam.coverage = 60;
	std::vector<cx::ImportSeriesInfo> lung = {thick, ct, otherExam};
	CHECK(cx::ImportSeriesSelection::chooseCtAndPet(lung).thoraxCt == 1);
}

TEST_CASE("ImportSeriesSelection: for the liver, one CT, more MR series, and each PET with its CT can be chosen", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::ImportSeriesInfo> series;
	series.push_back(createSeries("CT", "ct1", 300));
	series.push_back(createSeries("CT", "ct2", 300));
	series.push_back(createSeries("MR", "mr1", 100));
	series.push_back(createSeries("MR", "mr2", 100));
	series.push_back(createSeries("MR", "mr3", 100));
	series.push_back(createSeries("PET", "petExam", 200, 200));
	series.push_back(createSeries("PET", "petExam", 200, 128));
	series.push_back(createSeries("CT", "petExam", 200));
	series[0].hasContrast = true;
	series[7].isPetCT = true;

	cx::ImportLiverChoice choice = cx::ImportSeriesSelection::chooseLiverSeries(series, 1, -1);
	CHECK(choice.ct == 0);
	CHECK(choice.pets == std::vector<int>({5}));
	CHECK(choice.petCts == std::vector<int>({7}));
	CHECK(choice.all == std::vector<int>({0, 2, 3, 4, 5, 7}));
	std::vector<cx::ImportSeriesChoice> recommended = cx::ImportSeriesSelection::recommendForLiver(series, 1, -1);
	CHECK(recommended[5].reason.contains("PET"));
	CHECK(recommended[7].reason.contains("CT of a PET"));
	CHECK_FALSE(recommended[1].selected);
	CHECK_FALSE(recommended[6].selected);

	series[7].frameOfReferenceUid = "other";
	series[7].slices = 150;
	choice = cx::ImportSeriesSelection::chooseLiverSeries(series, 1, 0);
	CHECK(choice.petCts == std::vector<int>({-1}));
	CHECK(std::find(choice.all.begin(), choice.all.end(), 5) != choice.all.end());
}

TEST_CASE("ImportSeriesSelection: a PET CT sharing the frame of reference of the main CT is chosen for the PET", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::ImportSeriesInfo> series;
	series.push_back(createSeries("CT", "session", 400));
	series.push_back(createSeries("CT", "session", 200, 256));
	series.push_back(createSeries("PET", "session", 200, 200));

	cx::ImportLiverChoice choice = cx::ImportSeriesSelection::chooseLiverSeries(series);
	CHECK(choice.ct == 0);
	CHECK(choice.petCts == std::vector<int>({1}));
	CHECK(choice.all == std::vector<int>({0, 2, 1}));
	std::vector<int> parents = cx::ImportSeriesSelection::findParents(series, std::vector<bool>(series.size(), true));
	CHECK(parents[0] == -1);
	CHECK(parents[1] == 0);
	CHECK(parents[2] == 1);
}

TEST_CASE("ImportSeriesSelection: a PET CT in another frame of reference is found by its slices and coverage", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::ImportSeriesInfo> series;
	series.push_back(createSeries("CT", "ctExam", 400));
	series.push_back(createSeries("CT", "petCtFrame", 200, 256));
	series.push_back(createSeries("PET", "petFrame", 200, 200));
	series[0].coverage = 400;
	series[1].coverage = 600;
	series[2].coverage = 600;

	cx::ImportLiverChoice choice = cx::ImportSeriesSelection::chooseLiverSeries(series);
	CHECK(choice.ct == 0);
	CHECK(choice.petCts == std::vector<int>({1}));
	std::vector<int> parents = cx::ImportSeriesSelection::findParents(series, std::vector<bool>(series.size(), true));
	CHECK(parents[1] == 0);
	CHECK(parents[2] == 1);

	series[1].coverage = 300;
	CHECK(cx::ImportSeriesSelection::chooseLiverSeries(series).petCts == std::vector<int>({-1}));
}

TEST_CASE("ImportSeriesSelection: no liver series without CT or MR", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::ImportSeriesInfo> series;
	series.push_back(createSeries("PET", "pet", 300));
	cx::ImportLiverChoice choice = cx::ImportSeriesSelection::chooseLiverSeries(series);
	CHECK(choice.ct == -1);
	CHECK(choice.mr == -1);
}

TEST_CASE("DicomImageInfo: derived, localizer, contrast, kernel and body part", "[unit][org.custusx.core.filemanager]")
{
	cx::DicomImageInfo info;
	CHECK(info.isEmpty());
	info.imageType = QStringList() << "ORIGINAL" << "PRIMARY" << "AXIAL";
	CHECK_FALSE(info.isDerived());
	info.imageType = QStringList() << "DERIVED" << "SECONDARY" << "MPR";
	CHECK(info.isDerived());
	info.imageType = QStringList() << "ORIGINAL" << "PRIMARY" << "LOCALIZER";
	CHECK(info.isLocalizer());

	info.contrastAgent = "NONE";
	CHECK_FALSE(info.hasContrast());
	info.contrastAgent = "Omnipaque 350";
	CHECK(info.hasContrast());

	info.kernel = "B70f";
	CHECK(info.hasSharpKernel());
	info.kernel = "B31f";
	CHECK_FALSE(info.hasSharpKernel());
	info.kernel = "LUNG";
	CHECK(info.hasSharpKernel());
	info.kernel = "STANDARD";
	CHECK_FALSE(info.hasSharpKernel());

	info.bodyPart = "CHEST";
	CHECK(info.isChest());
	CHECK_FALSE(info.isAbdomen());
	info.bodyPart = "ABDOMEN";
	CHECK(info.isAbdomen());
}

TEST_CASE("DicomImageInfo: MR T1, T2 and FLAIR from the timing", "[unit][org.custusx.core.filemanager]")
{
	cx::DicomImageInfo info;
	CHECK(info.guessMRSubtype() == cx::istEMPTY);
	info.repetitionTime = 500;
	info.echoTime = 15;
	CHECK(info.guessMRSubtype() == cx::istMRT1);
	info.repetitionTime = 4000;
	info.echoTime = 100;
	CHECK(info.guessMRSubtype() == cx::istMRT2);
	info.repetitionTime = 9000;
	info.echoTime = 120;
	info.inversionTime = 2500;
	CHECK(info.guessMRSubtype() == cx::istMRFLAIR);
	info.repetitionTime = 2300;
	info.echoTime = 3;
	info.inversionTime = 900;
	CHECK(info.guessMRSubtype() == cx::istMRT1);
}

TEST_CASE("DicomImageInfo: saved with the image", "[unit][org.custusx.core.filemanager]")
{
	cx::DicomImageInfo info;
	info.imageType = QStringList() << "ORIGINAL" << "PRIMARY";
	info.bodyPart = "CHEST";
	info.contrastAgent = "Omnipaque";
	info.kernel = "B70f";
	info.sliceThickness = 1.25;
	info.repetitionTime = 500;
	info.echoTime = 15;
	info.inversionTime = 0;
	info.scanningSequence = "SE";
	info.radiopharmaceutical = "FDG";

	QDomDocument doc;
	QDomElement node = doc.createElement("data");
	doc.appendChild(node);
	info.addXml(node);
	cx::DicomImageInfo read;
	read.parseXml(node);
	CHECK(read.imageType == info.imageType);
	CHECK(read.bodyPart == "CHEST");
	CHECK(read.contrastAgent == "Omnipaque");
	CHECK(read.kernel == "B70f");
	CHECK(read.sliceThickness == Approx(1.25));
	CHECK(read.repetitionTime == Approx(500));
	CHECK(read.echoTime == Approx(15));
	CHECK(read.scanningSequence == "SE");
	CHECK(read.radiopharmaceutical == "FDG");
	CHECK(read.getSummary() == info.getSummary());
}

TEST_CASE("DicomConverter: the image type from DICOM", "[unit][org.custusx.core.filemanager]")
{
	cx::DicomImageInfo info;
	CHECK(cx::DicomConverter::getImageSubtype(cx::imPET, info) == cx::istPET);
	CHECK(cx::DicomConverter::getImageSubtype(cx::imCT, info) == cx::istEMPTY);
	info.repetitionTime = 500;
	info.echoTime = 15;
	CHECK(cx::DicomConverter::getImageSubtype(cx::imMR, info) == cx::istMRT1);
}

} // namespace cxtest

TEST_CASE("ImportSeriesSelection: a CT with the frame of reference of a PET is a PET CT", "[unit][org.custusx.core.filemanager]")
{
	std::vector<cx::DataPtr> datas;
	for (cx::IMAGE_MODALITY modality : {cx::imPET, cx::imCT, cx::imCT})
	{
		cx::ImagePtr image = cxtest::Utilities::create3DImage(Eigen::Array3i(3,3,20), 100);
		image->setModality(modality);
		datas.push_back(image);
	}
	std::static_pointer_cast<cx::Image>(datas[0])->setDicomFrameOfReferenceUid("petframe");
	std::static_pointer_cast<cx::Image>(datas[1])->setDicomFrameOfReferenceUid("petframe");
	std::static_pointer_cast<cx::Image>(datas[2])->setDicomFrameOfReferenceUid("ctframe");

	std::vector<cx::ImportSeriesInfo> infos = cx::ImportSeriesSelection::createInfos(datas);
	CHECK_FALSE(infos[0].isPetCT);
	CHECK(infos[1].isPetCT);
	CHECK_FALSE(infos[2].isPetCT);

	std::static_pointer_cast<cx::Image>(datas[2])->setDicomFrameOfReferenceUid("petframe");
	datas.push_back(cxtest::Utilities::create3DImage(Eigen::Array3i(5,5,40), 100));
	std::static_pointer_cast<cx::Image>(datas[3])->setModality(cx::imCT);
	std::static_pointer_cast<cx::Image>(datas[3])->setDicomFrameOfReferenceUid("petframe");
	infos = cx::ImportSeriesSelection::createInfos(datas);
	CHECK(infos[1].isPetCT);
	CHECK_FALSE(infos[2].isPetCT);
	CHECK_FALSE(infos[3].isPetCT);
}
