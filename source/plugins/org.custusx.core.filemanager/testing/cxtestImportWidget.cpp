/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "catch.hpp"
#include <memory>
#include <QApplication>
#include <QHeaderView>
#include <QScrollBar>
#include <QTableWidget>
#include "cxMesh.h"
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QUrl>
#include "cxImportWidget.h"
#include "cxDICOMReader.h"
#include "cxImportDataTypeWidget.h"
#include "cxImportPreview.h"
#include <QKeyEvent>
#include <QSlider>
#include <QTimer>
#include <QLabel>
#include <QComboBox>
#include <QPushButton>
#include "cxVisServices.h"
#include "cxFileManagerService.h"
#include "cxImage.h"
#include "cxVolumeHelpers.h"
#include "cxtestUtilities.h"
#include "cxtestSessionStorageTestFixture.h"
#include "cxTreeItemModel.h"
#include "cxBrowserWidget.h"
#include "cxFileManagerServiceProxy.h"
#include "cxDataLocations.h"
#include "cxBackgroundTasks.h"
#include <QTreeView>
#include "cxXmlOptionItem.h"
#include "cxPatientModelService.h"

namespace
{
struct ImportDataTypeWidgetVariables
{
	ImportDataTypeWidgetVariables(std::vector<cx::DataPtr> datas):
		mDatas(datas)
	{
		mImportwidget = new cx::ImportWidget(mFleManager, mVisServices);
	}
	std::vector<cx::DataPtr> mDatas;
	std::vector<cx::DataPtr> mParentCandidates;
	cx::FileManagerServicePtr mFleManager = cx::FileManagerService::getNullObject();
	cx::VisServicesPtr mVisServices = cx::VisServices::getNullObjects();
	cx::ImportWidget* mImportwidget = nullptr;
	QString mFileName;
	cx::IMAGE_MODALITY mModalitySuggestion = cx::imMR;
};

class ImportDataTypeWidgetTest : public cx::ImportDataTypeWidget
{
public:
	ImportDataTypeWidgetTest(ImportDataTypeWidgetVariables& variables) :
		cx::ImportDataTypeWidget(variables.mImportwidget, variables.mVisServices, variables.mDatas, variables.mParentCandidates, variables.mFileName, variables.mModalitySuggestion)
	{}

	void setModality(cx::ImagePtr image, cx::IMAGE_MODALITY modalitySuggestion, cx::IMAGE_SUBTYPE subtype = cx::istUNKNOWN)
	{
		return cx::ImportDataTypeWidget::setModality(image, modalitySuggestion, subtype);
	}

	std::map<QString, QString> getParentCandidateList()
	{
		return cx::ImportDataTypeWidget::getParentCandidateList();
	}

	bool wouldCreateParentCycle(cx::DataPtr data, QString parentId) const
	{
		return cx::ImportDataTypeWidget::wouldCreateParentCycle(data, parentId);
	}
};

}

TEST_CASE("ImportWidget", "[unit]")
{
	cx::FileManagerServicePtr fileManager = cx::FileManagerService::getNullObject();
	cx::VisServicesPtr visServices = cx::VisServices::getNullObjects();
	cx::ImportWidget* widget = new cx::ImportWidget(fileManager, visServices);
	REQUIRE(widget);

	delete widget;
}

TEST_CASE("ImportWidget::shouldWarnNoDICOMFound() only warns for the USB import action", "[unit]")
{
	CHECK_FALSE(cx::ImportWidget::shouldWarnNoDICOMFound(false, false));
	CHECK_FALSE(cx::ImportWidget::shouldWarnNoDICOMFound(false, true));
	CHECK(cx::ImportWidget::shouldWarnNoDICOMFound(true, false));
	CHECK_FALSE(cx::ImportWidget::shouldWarnNoDICOMFound(true, true));
}

TEST_CASE("ImportWidget::addSidebarPaths() adds each path once", "[unit]")
{
	QList<QUrl> urls;
	urls << QUrl::fromLocalFile("/home/user");
	QStringList paths;
	paths << "/media/user/USB STICK" << "/home/user";
	QList<QUrl> result = cx::ImportWidget::addSidebarPaths(urls, paths);
	REQUIRE(result.size() == 2);
	CHECK(result[0] == QUrl::fromLocalFile("/home/user"));
	CHECK(result[1].toLocalFile() == "/media/user/USB STICK");
}

TEST_CASE("ImportDataTypeWidget::setModality", "[unit]")
{
	std::vector<cx::DataPtr> datas;
	cx::ImagePtr image = cxtest::Utilities::create3DImage(Eigen::Array3i(3,3,3), 200);
	CHECK(image->getModality() == cx::imUNKNOWN);
	datas.push_back(image);

	ImportDataTypeWidgetVariables variables(datas);
	ImportDataTypeWidgetTest* widget = new ImportDataTypeWidgetTest(variables);
	REQUIRE(widget);

	CHECK(image->getModality() == cx::imMR);//Init of ImportDataTypeWidgetTest change modality to MR

	image->setModality(cx::imCOUNT);
	widget->setModality(image, cx::imPET);
	CHECK(image->getModality() == cx::imPET);

	image->setModality(cx::imUNKNOWN);
	widget->setModality(image, cx::imCT, cx::istTHORAX_CT);
	CHECK(image->getModality() == cx::imCT);
	CHECK(image->getImageType() == cx::istTHORAX_CT);

	delete widget;
}

TEST_CASE("ImportDataTypeWidget: Data being imported is not a parent candidate for itself", "[unit]")
{
	cx::ImagePtr image = cxtest::Utilities::create3DImage(Eigen::Array3i(3,3,3), 200);
	image->setName("Lever_C_Art");
	cx::ImagePtr other = cxtest::Utilities::create3DImage(Eigen::Array3i(3,3,3), 200);
	other->setName("Lever_C_Pv");

	std::vector<cx::DataPtr> datas;
	datas.push_back(image);
	ImportDataTypeWidgetVariables variables(datas);
	variables.mParentCandidates.push_back(image);
	variables.mParentCandidates.push_back(other);
	std::unique_ptr<ImportDataTypeWidgetTest> widget(new ImportDataTypeWidgetTest(variables));

	std::map<QString, QString> candidates = widget->getParentCandidateList();
	CHECK(candidates.size() == 1);
	CHECK(candidates.count(other->getName()) == 1);
	CHECK(candidates.count(image->getName()) == 0);
}

TEST_CASE("ImportDataTypeWidget: Patient data with the uid of the data being imported is not a parent candidate", "[unit]")
{
	cx::ImagePtr image = cxtest::Utilities::create3DImage(Eigen::Array3i(3,3,3), 200);
	cx::ImagePtr imported(new cx::Image("sameUid", image->getBaseVtkImageData(), "Imported"));
	cx::ImagePtr loaded(new cx::Image("sameUid", image->getBaseVtkImageData(), "Loaded"));

	std::vector<cx::DataPtr> datas;
	datas.push_back(imported);
	ImportDataTypeWidgetVariables variables(datas);
	variables.mParentCandidates.push_back(loaded);
	std::unique_ptr<ImportDataTypeWidgetTest> widget(new ImportDataTypeWidgetTest(variables));

	CHECK(widget->getParentCandidateList().empty());
}

TEST_CASE("ImportDataTypeWidget: Detects parent frames creating a cyclic parent graph", "[unit]")
{
	cx::ImagePtr imageA = cxtest::Utilities::create3DImage(Eigen::Array3i(3,3,3), 200);
	imageA->setName("A");
	cx::ImagePtr imageB = cxtest::Utilities::create3DImage(Eigen::Array3i(3,3,3), 200);
	imageB->setName("B");
	cx::ImagePtr imageC = cxtest::Utilities::create3DImage(Eigen::Array3i(3,3,3), 200);
	imageC->setName("C");
	imageA->get_rMd_History()->setParentSpace(imageB->getUid());

	std::vector<cx::DataPtr> datas;
	datas.push_back(imageB);
	ImportDataTypeWidgetVariables variables(datas);
	variables.mParentCandidates.push_back(imageA);
	variables.mParentCandidates.push_back(imageB);
	variables.mParentCandidates.push_back(imageC);
	std::unique_ptr<ImportDataTypeWidgetTest> widget(new ImportDataTypeWidgetTest(variables));

	CHECK(widget->wouldCreateParentCycle(imageB, imageA->getUid()));
	CHECK(widget->wouldCreateParentCycle(imageB, imageB->getUid()));
	CHECK_FALSE(widget->wouldCreateParentCycle(imageB, imageC->getUid()));
	CHECK_FALSE(widget->wouldCreateParentCycle(imageB, ""));
	CHECK_FALSE(widget->wouldCreateParentCycle(imageC, imageA->getUid()));
}

TEST_CASE("ImportDataTypeWidget::fitQTableWidgetHeightToRows leaves room for a horizontal scrollbar", "[unit][gui][widget]")
{
	QWidget container;
	container.setFixedWidth(150);
	QVBoxLayout* layout = new QVBoxLayout(&container);
	QTableWidget* table = new QTableWidget(1, 2);
	table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
	table->verticalHeader()->setVisible(false);
	table->setItem(0, 0, new QTableWidgetItem("1"));
	table->setItem(0, 1, new QTableWidgetItem(QString(100, 'x')));
	layout->addWidget(table);
	layout->addStretch();

	cx::ImportDataTypeWidget::fitQTableWidgetHeightToRows(table);
	container.show();
	qApp->processEvents();
	table->verticalScrollBar()->setValue(table->verticalScrollBar()->maximum());
	qApp->processEvents();

	REQUIRE(table->horizontalScrollBar()->isVisible());
	QRect lastRow = table->visualRect(table->model()->index(0, 1));
	CHECK(lastRow.bottom() < table->viewport()->height());
}

namespace
{
cx::ImagePtr createCTSeries(int slices)
{
	cx::ImagePtr retval = cxtest::Utilities::create3DImage(Eigen::Array3i(3,3,slices), 100);
	retval->setModality(cx::imCT);
	retval->setDicomFrameOfReferenceUid("1.2.3");
	return retval;
}
}

TEST_CASE("ImportDataTypeWidget: only the recommended series are selected for import", "[unit][org.custusx.core.filemanager]")
{
	cx::ImagePtr overview = createCTSeries(2);
	cx::ImagePtr smaller = createCTSeries(12);
	cx::ImagePtr largest = createCTSeries(20);
	std::vector<cx::DataPtr> datas;
	datas.push_back(overview);
	datas.push_back(smaller);
	datas.push_back(largest);

	ImportDataTypeWidgetVariables variables(datas);
	std::unique_ptr<ImportDataTypeWidgetTest> widget(new ImportDataTypeWidgetTest(variables));

	CHECK_FALSE(widget->isSelectedForImport(overview));
	CHECK_FALSE(widget->isSelectedForImport(smaller));
	CHECK(widget->isSelectedForImport(largest));

}

TEST_CASE("ImportDataTypeWidget: the type column shows the modality of images", "[unit][org.custusx.core.filemanager]")
{
	cx::ImagePtr ct = createCTSeries(12);
	cx::ImagePtr unknown = cxtest::Utilities::create3DImage();
	unknown->setModality(cx::imUNKNOWN);
	cx::MeshPtr mesh = cx::Mesh::create("mesh");
	CHECK(cx::ImportDataTypeWidget::getTypeText(ct) == "CT");
	CHECK(cx::ImportDataTypeWidget::getTypeText(unknown) == unknown->getType());
	CHECK(cx::ImportDataTypeWidget::getTypeText(mesh) == mesh->getType());

	std::vector<cx::DataPtr> datas;
	datas.push_back(ct);
	ImportDataTypeWidgetVariables variables(datas);
	std::unique_ptr<ImportDataTypeWidgetTest> widget(new ImportDataTypeWidgetTest(variables));
	QTableWidget* table = widget->findChild<QTableWidget*>();
	REQUIRE(table);
	CHECK(table->item(0, 4)->text() == "CT");
	ct->setModality(cx::imPET);
	CHECK(table->item(0, 4)->text() == "PET");
}

TEST_CASE("ImportDataTypeWidget: setData selects exactly the given data for import", "[unit][org.custusx.core.filemanager]")
{
	cx::ImagePtr smaller = createCTSeries(12);
	cx::ImagePtr largest = createCTSeries(20);
	std::vector<cx::DataPtr> datas;
	datas.push_back(smaller);
	datas.push_back(largest);

	ImportDataTypeWidgetVariables variables(datas);
	std::unique_ptr<ImportDataTypeWidgetTest> widget(new ImportDataTypeWidgetTest(variables));

	std::vector<cx::DataPtr> chosen;
	chosen.push_back(smaller);
	widget->setData(chosen);
	CHECK(widget->isSelectedForImport(smaller));
	CHECK_FALSE(widget->isSelectedForImport(largest));

	QMetaObject::invokeMethod(widget.get(), "selectAll");
	std::vector<cx::DataPtr> selected = widget->getDataSelectedForImport();
	CHECK(selected.size() == 2);
	CHECK(std::find(selected.begin(), selected.end(), largest) != selected.end());
}

TEST_CASE("ImportDataTypeWidget: series added while reading are selected as recommended", "[unit][org.custusx.core.filemanager]")
{
	cx::ImagePtr smaller = createCTSeries(12);
	cx::ImagePtr largest = createCTSeries(20);
	ImportDataTypeWidgetVariables variables((std::vector<cx::DataPtr>()));
	std::unique_ptr<ImportDataTypeWidgetTest> widget(new ImportDataTypeWidgetTest(variables));

	widget->addData(smaller);
	CHECK(widget->isSelectedForImport(smaller));
	widget->addData(largest);
	CHECK_FALSE(widget->isSelectedForImport(smaller));
	CHECK(widget->isSelectedForImport(largest));
	CHECK(widget->getDatas().size() == 2);
}

TEST_CASE("ImportDataTypeWidget: a selection made by the user is kept when more series are read", "[unit][org.custusx.core.filemanager]")
{
	cx::ImagePtr smaller = createCTSeries(12);
	cx::ImagePtr largest = createCTSeries(20);
	std::vector<cx::DataPtr> datas;
	datas.push_back(smaller);
	ImportDataTypeWidgetVariables variables(datas);
	std::unique_ptr<ImportDataTypeWidgetTest> widget(new ImportDataTypeWidgetTest(variables));

	widget->setData(std::vector<cx::DataPtr>());
	widget->addData(largest);
	CHECK_FALSE(widget->isSelectedForImport(smaller));
	CHECK(widget->isSelectedForImport(largest));
}

TEST_CASE("ImportDataTypeWidget: sorting the rows keeps the selection of each series", "[unit][org.custusx.core.filemanager]")
{
	cx::ImagePtr largest = createCTSeries(20);
	cx::ImagePtr overview = createCTSeries(2);
	cx::ImagePtr smaller = createCTSeries(12);
	std::vector<cx::DataPtr> datas;
	datas.push_back(largest);
	datas.push_back(overview);
	datas.push_back(smaller);
	ImportDataTypeWidgetVariables variables(datas);
	std::unique_ptr<ImportDataTypeWidgetTest> widget(new ImportDataTypeWidgetTest(variables));
	QTableWidget* table = widget->findChild<QTableWidget*>();
	REQUIRE(table);

	int slicesColumn = 2;
	emit table->horizontalHeader()->sectionClicked(slicesColumn);
	CHECK(table->item(0, slicesColumn)->text() == "2");
	CHECK(table->item(1, slicesColumn)->text() == "12");
	CHECK(table->item(2, slicesColumn)->text() == "20");
	emit table->horizontalHeader()->sectionClicked(slicesColumn);
	CHECK(table->item(0, slicesColumn)->text() == "20");

	CHECK(widget->isSelectedForImport(largest));
	CHECK_FALSE(widget->isSelectedForImport(overview));
	CHECK_FALSE(widget->isSelectedForImport(smaller));
}


namespace
{
QStringList getTreeNames(QAbstractItemModel* model, QModelIndex parent = QModelIndex())
{
	QStringList retval;
	for (int row = 0; row < model->rowCount(parent); ++row)
	{
		for (int column = 0; column < model->columnCount(parent); ++column)
		{
			QModelIndex index = model->index(row, column, parent);
			QString name = model->data(index, Qt::DisplayRole).toString();
			if (!name.isEmpty())
			{
				retval << name;
			}
			retval << getTreeNames(model, index);
		}
	}
	return retval;
}
}

TEST_CASE("ImportWidget: imported series are shown in the browser", "[integration][org.custusx.core.filemanager]")
{
	cxtest::SessionStorageTestFixture fixture;
	fixture.createSessions();
	fixture.loadSession1();
	cx::VisServicesPtr services = fixture.mServices;

	cx::ImagePtr ct = createCTSeries(20);
	ct->setName("CT series");
	cx::ImagePtr mr = cxtest::Utilities::create3DImage(Eigen::Array3i(3,3,20), 100);
	mr->setModality(cx::imMR);
	mr->setName("MR series");
	std::vector<cx::DataPtr> datas;
	datas.push_back(ct);
	datas.push_back(mr);
	std::vector<cx::DataPtr> parentCandidates;

	cx::BrowserWidget browser(NULL, services);
	browser.show();
	qApp->processEvents();
	std::unique_ptr<cx::ImportWidget> importWidget(new cx::ImportWidget(cx::FileManagerService::getNullObject(), services));
	cx::ImportDataTypeWidget* widget = new cx::ImportDataTypeWidget(importWidget.get(), services, datas, parentCandidates, "folder", cx::imCT);
	REQUIRE(widget->isSelectedForImport(ct));
	REQUIRE(widget->isSelectedForImport(mr));
	QMetaObject::invokeMethod(importWidget.get(), "importButtonClicked");

	CHECK(services->patient()->getData(ct->getUid()));
	CHECK(services->patient()->getData(mr->getUid()));
	INFO("CT parent: " + ct->getParentSpace().toStdString() + ", MR parent: " + mr->getParentSpace().toStdString());

	for (int i = 0; i < 10; ++i)
	{
		browser.repaint();
		qApp->processEvents();
	}
	QTreeView* tree = browser.findChild<QTreeView*>();
	REQUIRE(tree);
	QStringList names = getTreeNames(tree->model());
	INFO(QString("tree: %1").arg(names.join(", ")).toStdString());
	CHECK(names.contains("CT series"));
	CHECK(names.contains("MR series"));
}

TEST_CASE("ImportWidget: DICOM series read in the background are shown in the browser after import", "[integration][org.custusx.core.filemanager]")
{
	cxtest::SessionStorageTestFixture fixture;
	fixture.createSessions();
	fixture.loadSession1();
	cx::VisServicesPtr services = fixture.mServices;
	cx::FileManagerServicePtr fileManager = cx::FileManagerServiceProxy::create(fixture.mContext);

	cx::BrowserWidget browser(NULL, services);
	browser.show();
	qApp->processEvents();
	std::unique_ptr<cx::ImportWidget> importWidget(new cx::ImportWidget(fileManager, services));
	QString folder = cx::DataLocations::getTestDataPath() + "/Phantoms/Kaisa/DICOM/";
	importWidget->addFiles(QStringList() << folder, cx::imUNKNOWN, cx::istUNKNOWN, false, true);
	for (int i = 0; (i < 1000) && importWidget->isLoading(); ++i)
	{
		qApp->processEvents();
	}
	REQUIRE_FALSE(importWidget->isLoading());
	QTableWidget* focused = qobject_cast<QTableWidget*>(importWidget->focusWidget());
	REQUIRE(focused);
	CHECK(qobject_cast<cx::ImportDataTypeWidget*>(focused->parentWidget()->parentWidget()->parentWidget()));
	QMetaObject::invokeMethod(importWidget.get(), "importButtonClicked");

	std::map<QString, cx::DataPtr> imported = services->patient()->getDatas();
	REQUIRE_FALSE(imported.empty());
	for (int i = 0; i < 10; ++i)
	{
		browser.repaint();
		qApp->processEvents();
	}
	QTreeView* tree = browser.findChild<QTreeView*>();
	REQUIRE(tree);
	QStringList names = getTreeNames(tree->model());
	INFO(QString("tree: %1").arg(names.join(", ")).toStdString());
	for (std::map<QString, cx::DataPtr>::iterator iter = imported.begin(); iter != imported.end(); ++iter)
	{
		INFO(QString("%1, parent %2").arg(iter->second->getName(), iter->second->getParentSpace()).toStdString());
		CHECK(names.contains(iter->second->getName()));
	}
}

TEST_CASE("ImportWidget::findParentsToClear() breaks parent cycles and missing parents", "[unit][org.custusx.core.filemanager]")
{
	std::map<QString, QString> parents;
	parents["old"] = "";
	parents["a1"] = "b2";
	parents["a2"] = "a1";
	parents["b1"] = "a2";
	parents["b2"] = "b1";
	parents["c"] = "old";
	parents["d"] = "missing";
	std::vector<QString> imported = {"a1", "a2", "b1", "b2", "c", "d"};

	std::vector<QString> cleared = cx::ImportWidget::findParentsToClear(parents, imported);
	REQUIRE(cleared.size() == 2);
	CHECK(cleared[0] == "a1");
	CHECK(cleared[1] == "d");
}

TEST_CASE("ImportWidget::findParentsToClear() keeps the parent of data below a parent cycle", "[unit][org.custusx.core.filemanager]")
{
	std::map<QString, QString> parents;
	parents["top"] = "grandchild";
	parents["child"] = "top";
	parents["grandchild"] = "child";
	parents["another"] = "top";
	std::vector<QString> imported = {"another", "child", "grandchild", "top"};

	std::vector<QString> cleared = cx::ImportWidget::findParentsToClear(parents, imported);
	REQUIRE(cleared.size() == 1);
	CHECK(cleared[0] == "child");
}

TEST_CASE("ImportWidget::removeDirIfSubdirIsIncluded() only removes parent folders", "[unit][org.custusx.core.filemanager]")
{
	QString root = cx::DataLocations::getTestDataPath() + "/Phantoms/Kaisa";
	QStringList selected;
	selected << root << root + "/DICOM" << cx::DataLocations::getTestDataPath() + "/Phantoms";
	QStringList result = cx::ImportWidget::removeDirIfSubdirIsIncluded(selected);
	CHECK(result == QStringList() << root + "/DICOM");
	CHECK(cx::ImportWidget::removeDirIfSubdirIsIncluded(QStringList() << "/" << root) == QStringList() << root);
}

TEST_CASE("ImportWidget: two folders are imported as one hierarchy and shown in the browser", "[integration][org.custusx.core.filemanager]")
{
	cxtest::SessionStorageTestFixture fixture;
	fixture.createSessions();
	fixture.loadSession1();
	cx::VisServicesPtr services = fixture.mServices;

	cx::ImagePtr first(new cx::Image("1.2.840.10.20", cx::generateVtkImageData(Eigen::Array3i(3,3,20), cx::Vector3D(1,1,1), 100)));
	first->setModality(cx::imCT);
	first->setName("First folder CT");
	first->setDicomFrameOfReferenceUid("1.2.840.10");
	cx::ImagePtr second(new cx::Image("1.2.840.30.40", cx::generateVtkImageData(Eigen::Array3i(3,3,20), cx::Vector3D(1,1,1), 100)));
	second->setModality(cx::imCT);
	second->setName("Second folder CT");
	second->setDicomFrameOfReferenceUid("1.2.840.30");
	std::vector<cx::DataPtr> parentCandidates;
	parentCandidates.push_back(first);
	parentCandidates.push_back(second);

	cx::BrowserWidget browser(NULL, services);
	browser.show();
	std::unique_ptr<cx::ImportWidget> importWidget(new cx::ImportWidget(cx::FileManagerService::getNullObject(), services));
	QStackedWidget* stack = importWidget->findChild<QStackedWidget*>();
	REQUIRE(stack);
	stack->addWidget(new cx::ImportDataTypeWidget(importWidget.get(), services, std::vector<cx::DataPtr>(1, first), parentCandidates, "first", cx::imCT));
	stack->addWidget(new cx::ImportDataTypeWidget(importWidget.get(), services, std::vector<cx::DataPtr>(1, second), parentCandidates, "second", cx::imCT));
	emit importWidget->parentCandidatesUpdated();
	QMetaObject::invokeMethod(importWidget.get(), "importButtonClicked");

	INFO("first parent: " + first->getParentSpace().toStdString() + ", second parent: " + second->getParentSpace().toStdString());
	CHECK((first->getParentSpace().isEmpty() != second->getParentSpace().isEmpty()));
	for (int i = 0; i < 10; ++i)
	{
		browser.repaint();
		qApp->processEvents();
	}
	QStringList names = getTreeNames(browser.findChild<QTreeView*>()->model());
	CHECK(names.contains("First folder CT"));
	CHECK(names.contains("Second folder CT"));
}

namespace
{
cx::ImagePtr createSeries(QString uid, QString name, cx::IMAGE_MODALITY modality, int slices, QString frameOfReference)
{
	cx::ImagePtr retval(new cx::Image(uid, cx::generateVtkImageData(Eigen::Array3i(3,3,slices), cx::Vector3D(1,1,1), 100)));
	retval->setModality(modality);
	retval->setName(name);
	retval->setDicomFrameOfReferenceUid(frameOfReference);
	return retval;
}
}

TEST_CASE("ImportWidget: a high-res CT in another folder becomes the parent of the PET CT, which is the parent of the PET", "[integration][org.custusx.core.filemanager]")
{
	cxtest::SessionStorageTestFixture fixture;
	fixture.createSessions();
	fixture.loadSession1();
	cx::VisServicesPtr services = fixture.mServices;

	cx::ImagePtr pet = createSeries("1.2.840.10.1", "PET", cx::imPET, 200, "petframe");
	cx::ImagePtr petCt = createSeries("1.2.840.10.2", "PET CT", cx::imCT, 200, "petframe");
	cx::ImagePtr highResCt = createSeries("1.2.840.20.1", "High-res CT", cx::imCT, 400, "ctframe");
	std::vector<cx::DataPtr> petFolder;
	petFolder.push_back(pet);
	petFolder.push_back(petCt);
	std::vector<cx::DataPtr> parentCandidates;

	std::unique_ptr<cx::ImportWidget> importWidget(new cx::ImportWidget(cx::FileManagerService::getNullObject(), services));
	cx::ImportDataTypeWidget* first = new cx::ImportDataTypeWidget(importWidget.get(), services, petFolder, parentCandidates, "pet");
	cx::ImportDataTypeWidget* second = new cx::ImportDataTypeWidget(importWidget.get(), services, std::vector<cx::DataPtr>(1, highResCt), parentCandidates, "ct");
	QStackedWidget* stack = importWidget->findChild<QStackedWidget*>();
	REQUIRE(stack);
	stack->addWidget(first);
	stack->addWidget(second);
	emit importWidget->parentCandidatesUpdated();
	REQUIRE(first->isSelectedForImport(pet));
	REQUIRE(first->isSelectedForImport(petCt));
	QMetaObject::invokeMethod(importWidget.get(), "importButtonClicked");

	CHECK(highResCt->getParentSpace() == "");
	CHECK(petCt->getParentSpace() == highResCt->getUid());
	CHECK(pet->getParentSpace() == petCt->getUid());
	CHECK(petCt->getImageType() == cx::istPET_CT);
	CHECK(highResCt->getImageType() != cx::istPET_CT);
}

TEST_CASE("ImportDataTypeWidget: the arrow keys in the table change the preview slice", "[unit][org.custusx.core.filemanager]")
{
	cx::ImagePtr series = createCTSeries(20);
	ImportDataTypeWidgetVariables variables(std::vector<cx::DataPtr>(1, series));
	std::unique_ptr<ImportDataTypeWidgetTest> widget(new ImportDataTypeWidgetTest(variables));
	QTableWidget* table = widget->findChild<QTableWidget*>();
	cx::ImportPreviewWidget* preview = widget->findChild<cx::ImportPreviewWidget*>();
	REQUIRE(table);
	REQUIRE(preview);
	CHECK(preview->getSlice() == 10);

	QKeyEvent right(QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier);
	QApplication::sendEvent(table, &right);
	CHECK(preview->getSlice() == 11);
	QKeyEvent left(QEvent::KeyPress, Qt::Key_Left, Qt::NoModifier);
	QApplication::sendEvent(table, &left);
	QApplication::sendEvent(table, &left);
	CHECK(preview->getSlice() == 9);
	preview->stepSlice(-100);
	CHECK(preview->getSlice() == 0);
	CHECK(preview->findChild<QSlider*>()->focusPolicy() == Qt::NoFocus);

	widget->show();
	QPushButton* button = widget->findChild<QPushButton*>();
	REQUIRE(button);
	button->setFocus();
	CHECK(widget->focusWidget() == button);
	preview->findChild<QSlider*>()->triggerAction(QAbstractSlider::SliderSingleStepAdd);
	CHECK(preview->getSlice() == 1);
	CHECK(widget->focusWidget() == table);
}

TEST_CASE("ImportWidget: Cancel while reading DICOM stops the reading and keeps the folder", "[integration][org.custusx.core.filemanager]")
{
	cxtest::SessionStorageTestFixture fixture;
	fixture.createSessions();
	fixture.loadSession1();
	cx::FileManagerServicePtr fileManager = cx::FileManagerServiceProxy::create(fixture.mContext);
	std::unique_ptr<cx::ImportWidget> importWidget(new cx::ImportWidget(fileManager, fixture.mServices));
	QString folder = cx::DataLocations::getTestDataPath() + "/Phantoms/Kaisa/DICOM/";
	importWidget->addFiles(QStringList() << folder, cx::imUNKNOWN, cx::istUNKNOWN, false, true);
	REQUIRE(importWidget->isLoading());

	QMetaObject::invokeMethod(importWidget.get(), "cancelButtonClicked");
	for (int i = 0; (i < 1000) && importWidget->isLoading(); ++i)
	{
		qApp->processEvents();
	}
	CHECK_FALSE(importWidget->isLoading());
	QStackedWidget* stack = importWidget->findChild<QStackedWidget*>();
	REQUIRE(stack);
	CHECK(stack->count() == 1);
	QList<QTableWidget*> tables = importWidget->findChildren<QTableWidget*>();
	bool stopped = false;
	for (QTableWidget* table : tables)
	{
		stopped = stopped || (table->item(0, 1) && (table->item(0, 1)->text() == "stopped"));
	}
	CHECK(stopped);

	QMetaObject::invokeMethod(importWidget.get(), "cancelButtonClicked");
	qApp->processEvents();
	CHECK(stack->count() == 0);
}

TEST_CASE("ImportWidget: a parent chosen by the user is kept for the data in that folder", "[integration][org.custusx.core.filemanager]")
{
	cxtest::SessionStorageTestFixture fixture;
	fixture.createSessions();
	fixture.loadSession1();
	cx::VisServicesPtr services = fixture.mServices;
	cx::ImagePtr existing = createSeries("1.2.840.99.1", "Existing", cx::imMR, 30, "oldframe");
	services->patient()->insertData(existing);

	cx::ImagePtr ct = createSeries("1.2.840.10.1", "CT", cx::imCT, 400, "ctframe");
	cx::ImagePtr mr = createSeries("1.2.840.20.1", "MR", cx::imMR, 100, "mrframe");
	std::vector<cx::DataPtr> parentCandidates;
	parentCandidates.push_back(existing);

	std::unique_ptr<cx::ImportWidget> importWidget(new cx::ImportWidget(cx::FileManagerService::getNullObject(), services));
	cx::ImportDataTypeWidget* first = new cx::ImportDataTypeWidget(importWidget.get(), services, std::vector<cx::DataPtr>(1, ct), parentCandidates, "ct");
	cx::ImportDataTypeWidget* second = new cx::ImportDataTypeWidget(importWidget.get(), services, std::vector<cx::DataPtr>(1, mr), parentCandidates, "mr");
	QStackedWidget* stack = importWidget->findChild<QStackedWidget*>();
	REQUIRE(stack);
	stack->addWidget(first);
	stack->addWidget(second);
	emit importWidget->parentCandidatesUpdated();
	QComboBox* parentBox = second->findChild<QComboBox*>();
	int existingIndex = -1;
	QList<QComboBox*> boxes = second->findChildren<QComboBox*>();
	for (QComboBox* box : boxes)
	{
		if (box->findData(existing->getUid()) >= 0)
		{
			parentBox = box;
			existingIndex = box->findData(existing->getUid());
		}
	}
	REQUIRE(existingIndex >= 0);
	parentBox->setCurrentIndex(existingIndex);
	emit parentBox->activated(existingIndex);
	CHECK(second->isParentChosenByUser());
	QMetaObject::invokeMethod(importWidget.get(), "importButtonClicked");

	CHECK(mr->getParentSpace() == existing->getUid());
	CHECK(ct->getParentSpace() != mr->getUid());
}

TEST_CASE("SimpleImportDataDialog: shows the marked series, and the arrow keys change the previewed series", "[unit][org.custusx.core.filemanager]")
{
	cx::ImagePtr ct = createSeries("1.2.840.10.1", "Thorax CT", cx::imCT, 40, "ctframe");
	cx::ImagePtr small = createSeries("1.2.840.10.2", "Other MR", cx::imMR, 20, "otherframe");
	std::vector<cx::DataPtr> datas;
	datas.push_back(ct);
	datas.push_back(small);
	ImportDataTypeWidgetVariables variables(datas);
	std::unique_ptr<ImportDataTypeWidgetTest> widget(new ImportDataTypeWidgetTest(variables));
	std::unique_ptr<cx::SimpleImportDataDialog> dialog(new cx::SimpleImportDataDialog(widget.get()));
	dialog->setAttribute(Qt::WA_DeleteOnClose, false);

	QString marked;
	for (QLabel* label : dialog->findChildren<QLabel*>())
	{
		marked = label->text().contains("Marked for import") ? label->text() : marked;
	}
	INFO(marked.toStdString());
	CHECK(marked.contains("CT: Thorax CT"));
	CHECK(marked.contains("PET: <i>none</i>"));

	QTableWidget* table = dialog->findChild<QTableWidget*>();
	cx::ImportPreviewWidget* preview = dialog->findChild<cx::ImportPreviewWidget*>();
	REQUIRE(table);
	REQUIRE(preview);
	CHECK(table->minimumHeight() < cx::ImportDataTypeWidget::getQTableWidgetSize(table).height() + 1);
	CHECK(preview->findChild<QSlider*>()->maximum() == 39);
	table->setCurrentCell(1, 0);
	CHECK(preview->findChild<QSlider*>()->maximum() == 19);
}

TEST_CASE("ImportWidget: the series of several folders read for the Fraxinus import actions are in one list", "[integration][org.custusx.core.filemanager]")
{
	cxtest::SessionStorageTestFixture fixture;
	fixture.createSessions();
	fixture.loadSession1();
	cx::FileManagerServicePtr fileManager = cx::FileManagerServiceProxy::create(fixture.mContext);
	std::unique_ptr<cx::ImportWidget> importWidget(new cx::ImportWidget(fileManager, fixture.mServices));
	QString folder = cx::DataLocations::getTestDataPath() + "/Phantoms/Kaisa/DICOM/";
	bool fromUSB = false;
	bool dicomInBackground = false;
	bool oneList = true;
	cx::ImportDataTypeWidget* widget = importWidget->addFiles(QStringList() << folder << folder, cx::imUNKNOWN, cx::istUNKNOWN, fromUSB, dicomInBackground, oneList);

	REQUIRE(widget);
	QStackedWidget* stack = importWidget->findChild<QStackedWidget*>();
	REQUIRE(stack);
	CHECK(stack->count() == 1);
	CHECK(widget->getDatas().size() == 2);
	std::unique_ptr<QTableWidget> table(widget->getSimpleTableWidget());
	REQUIRE(table->columnCount() == widget->mCheckBoxPETCTColumn + 3);
	CHECK(table->item(0, widget->mCheckBoxPETCTColumn + 1)->text() == "DICOM");
}

TEST_CASE("ImportWidget: the Fraxinus dialog shows the DICOM series while they are read", "[integration][org.custusx.core.filemanager]")
{
	cxtest::SessionStorageTestFixture fixture;
	fixture.createSessions();
	fixture.loadSession1();
	cx::FileManagerServicePtr fileManager = cx::FileManagerServiceProxy::create(fixture.mContext);
	std::unique_ptr<cx::ImportWidget> importWidget(new cx::ImportWidget(fileManager, fixture.mServices));
	QString folder = cx::DataLocations::getTestDataPath() + "/Phantoms/Kaisa/DICOM/";

	int rowsWhileLoading = -1;
	int rowsAfterLoading = -1;
	int columns = -1;
	int lists = -1;
	int expectedColumns = 0;
	bool wasLoading = false;
	QTimer timer;
	QObject::connect(&timer, &QTimer::timeout, [&]()
	{
		cx::SimpleImportDataDialog* dialog = importWidget->findChild<cx::SimpleImportDataDialog*>();
		QTableWidget* table = dialog ? dialog->findChild<QTableWidget*>() : nullptr;
		if (dialog && table && dialog->isVisible())
		{
			wasLoading = wasLoading || dialog->isLoading();
			rowsWhileLoading = dialog->isLoading() ? table->rowCount() : rowsWhileLoading;
			if (!dialog->isLoading())
			{
				rowsAfterLoading = table->rowCount();
				columns = table->columnCount();
				QStackedWidget* stack = importWidget->findChild<QStackedWidget*>();
				lists = stack->count();
				cx::ImportDataTypeWidget* widget = qobject_cast<cx::ImportDataTypeWidget*>(stack->widget(0));
				expectedColumns = widget ? widget->mCheckBoxPETCTColumn + 3 : 0;
				dialog->reject();
			}
		}
	});
	timer.start(10);
	importWidget->readDicomWithDialog(QStringList() << folder << folder, cx::imCT, cx::istTHORAX_CT);
	timer.stop();

	CHECK(wasLoading);
	CHECK(rowsAfterLoading == 2);
	CHECK(lists == 1);
	CHECK(columns == expectedColumns);
	CHECK_FALSE(importWidget->isLoading());
	CHECK(importWidget->getImportListCount() == 0);
}

TEST_CASE("SimpleImportDataDialog: sorting by a heading keeps the marks with their series", "[unit][org.custusx.core.filemanager]")
{
	cx::ImagePtr ct = createSeries("1.2.840.10.1", "B thorax CT", cx::imCT, 40, "ctframe");
	cx::ImagePtr mr = createSeries("1.2.840.10.2", "A MR", cx::imMR, 20, "otherframe");
	std::vector<cx::DataPtr> datas;
	datas.push_back(ct);
	datas.push_back(mr);
	ImportDataTypeWidgetVariables variables(datas);
	std::unique_ptr<ImportDataTypeWidgetTest> widget(new ImportDataTypeWidgetTest(variables));
	std::unique_ptr<cx::SimpleImportDataDialog> dialog(new cx::SimpleImportDataDialog(widget.get()));
	dialog->setAttribute(Qt::WA_DeleteOnClose, false);
	QTableWidget* table = dialog->findChild<QTableWidget*>();
	REQUIRE(table);

	int nameColumn = 1;
	int slicesColumn = 2;
	emit table->horizontalHeader()->sectionClicked(nameColumn);
	CHECK(table->item(0, nameColumn)->text() == "A MR");
	CHECK(table->item(1, widget->mCheckBoxCTColumn)->checkState() == Qt::Checked);
	emit table->horizontalHeader()->sectionClicked(slicesColumn);
	CHECK(table->item(0, slicesColumn)->text() == "20");
	emit table->horizontalHeader()->sectionClicked(slicesColumn);
	CHECK(table->item(0, slicesColumn)->text() == "40");
	CHECK(table->item(0, widget->mCheckBoxCTColumn)->checkState() == Qt::Checked);

	cx::ImportPreviewWidget* preview = dialog->findChild<cx::ImportPreviewWidget*>();
	table->setCurrentCell(1, 0);
	CHECK(preview->findChild<QSlider*>()->maximum() == 19);
	QMetaObject::invokeMethod(dialog.get(), "importClicked");
	CHECK(widget->isSelectedForImport(ct));
	CHECK_FALSE(widget->isSelectedForImport(mr));
	CHECK(ct->getImageType() == cx::istTHORAX_CT);
}

TEST_CASE("ImportWidget: the Fraxinus dialog closes by itself when the automatic choice succeeds", "[integration][org.custusx.core.filemanager]")
{
	cxtest::SessionStorageTestFixture fixture;
	fixture.createSessions();
	fixture.loadSession1();
	cx::FileManagerServicePtr fileManager = cx::FileManagerServiceProxy::create(fixture.mContext);
	std::unique_ptr<cx::ImportWidget> importWidget(new cx::ImportWidget(fileManager, fixture.mServices));
	QString folder = cx::DataLocations::getTestDataPath() + "/testing/Dicom_series_import";

	bool closedByTest = false;
	QTimer::singleShot(60000, [&]()
	{
		cx::SimpleImportDataDialog* dialog = importWidget->findChild<cx::SimpleImportDataDialog*>();
		if (dialog && dialog->isVisible())
		{
			closedByTest = true;
			dialog->reject();
		}
	});
	importWidget->readDicomWithDialog(QStringList() << folder, cx::imCT, cx::istTHORAX_CT);

	QStackedWidget* stack = importWidget->findChild<QStackedWidget*>();
	cx::ImportDataTypeWidget* widget = qobject_cast<cx::ImportDataTypeWidget*>(stack->widget(0));
	REQUIRE(widget);
	CHECK_FALSE(closedByTest);
	REQUIRE(widget->getDataSelectedForImport().size() == 1);
	cx::ImagePtr image = std::dynamic_pointer_cast<cx::Image>(widget->getDataSelectedForImport()[0]);
	REQUIRE(image);
	CHECK(image->getImageType() == cx::istTHORAX_CT);
	INFO(image->getDicomImageInfo().getSummary().toStdString());
	CHECK(image->getDicomImageInfo().imageType.contains("ORIGINAL"));
}

TEST_CASE("ImportWidget: the Fraxinus import chooses by itself only for one CT, or one PET with two CTs", "[unit][org.custusx.core.filemanager]")
{
	cx::ImagePtr ct1 = createSeries("1.2.840.20.1", "CT 1", cx::imCT, 40, "frame1");
	cx::ImagePtr ct2 = createSeries("1.2.840.20.2", "CT 2", cx::imCT, 40, "frame2");
	cx::ImagePtr ct3 = createSeries("1.2.840.20.3", "CT 3", cx::imCT, 60, "frame3");
	cx::ImagePtr pet = createSeries("1.2.840.20.4", "PET", cx::imPET, 40, "frame2");
	CHECK(cx::ImportWidget::isUnambiguousCtPet({ct1}));
	CHECK(cx::ImportWidget::isUnambiguousCtPet({ct1, ct2, pet}));
	CHECK_FALSE(cx::ImportWidget::isUnambiguousCtPet({ct1, ct2}));
	CHECK_FALSE(cx::ImportWidget::isUnambiguousCtPet({ct1, ct2, ct3, pet}));
	CHECK_FALSE(cx::ImportWidget::isUnambiguousCtPet({pet}));
	cx::ImagePtr localizer = createSeries("1.2.840.20.5", "Localizer", cx::imCT, 2, "frame1");
	CHECK(cx::ImportWidget::isUnambiguousCtPet({ct1, localizer}));
	CHECK(cx::ImportWidget::isUnambiguousCtPet({ct1, ct2, pet, localizer}));
}

TEST_CASE("ImportDataTypeWidget: the type suggested by an import action doesn't replace a type from DICOM", "[unit][org.custusx.core.filemanager]")
{
	cx::ImagePtr pet = createSeries("1.2.840.10.1", "PET", cx::imPET, 40, "petframe");
	pet->setImageType(cx::istPET);
	cx::ImagePtr ct = createSeries("1.2.840.10.2", "CT", cx::imCT, 40, "ctframe");
	ct->setImageType(cx::istEMPTY);
	std::vector<cx::DataPtr> datas;
	datas.push_back(pet);
	datas.push_back(ct);
	ImportDataTypeWidgetVariables variables(datas);
	std::unique_ptr<cx::ImportDataTypeWidget> widget(new cx::ImportDataTypeWidget(variables.mImportwidget, variables.mVisServices, datas, variables.mParentCandidates, "", cx::imCT, cx::istTHORAX_CT));

	CHECK(pet->getImageType() == cx::istPET);
	CHECK(ct->getImageType() == cx::istTHORAX_CT);
}

TEST_CASE("ImportWidget: liver folders are read into the import list with the CT recommended", "[integration][org.custusx.core.filemanager]")
{
	cxtest::SessionStorageTestFixture fixture;
	fixture.createSessions();
	fixture.loadSession1();
	cx::FileManagerServicePtr fileManager = cx::FileManagerServiceProxy::create(fixture.mContext);
	std::unique_ptr<cx::ImportWidget> importWidget(new cx::ImportWidget(fileManager, fixture.mServices));
	QString folder = cx::DataLocations::getTestDataPath() + "/testing/Dicom_series_import";
	bool shownWhileReading = false;
	QObject::connect(importWidget.get(), &cx::ImportWidget::loadingProgress, [&shownWhileReading]()
	{
		shownWhileReading = shownWhileReading || cx::BackgroundTasks::getInstance()->getNames().contains("Reading DICOM");
	});

	importWidget->readLiverFolders(QStringList() << folder);
	for (int i = 0; (i < 1000) && importWidget->isLoading(); ++i)
	{
		qApp->processEvents();
	}
	REQUIRE_FALSE(importWidget->isLoading());
	CHECK(shownWhileReading);
	CHECK_FALSE(cx::BackgroundTasks::getInstance()->getNames().contains("Reading DICOM"));
	CHECK_FALSE(importWidget->findChild<cx::SimpleImportDataDialog*>());
	QStackedWidget* stack = importWidget->findChild<QStackedWidget*>();
	REQUIRE(stack->count() == 1);
	cx::ImportDataTypeWidget* widget = qobject_cast<cx::ImportDataTypeWidget*>(stack->widget(0));
	REQUIRE(widget);
	REQUIRE(widget->getDataSelectedForImport().size() == 1);
	CHECK(std::dynamic_pointer_cast<cx::Image>(widget->getDataSelectedForImport()[0])->getModality() == cx::imCT);
}

TEST_CASE("ImportWidget: liver folders can be imported automatically when all series are read", "[integration][org.custusx.core.filemanager]")
{
	cxtest::SessionStorageTestFixture fixture;
	fixture.createSessions();
	fixture.loadSession1();
	cx::FileManagerServicePtr fileManager = cx::FileManagerServiceProxy::create(fixture.mContext);
	std::unique_ptr<cx::ImportWidget> importWidget(new cx::ImportWidget(fileManager, fixture.mServices));
	QString folder = cx::DataLocations::getTestDataPath() + "/testing/Dicom_series_import";
	bool finished = false;
	QObject::connect(importWidget.get(), &cx::ImportWidget::finishedImporting, [&finished]() { finished = true; });
	size_t before = fixture.mServices->patient()->getDatas().size();

	bool importWhenRead = true;
	importWidget->readLiverFolders(QStringList() << folder, importWhenRead);
	for (int i = 0; (i < 2000) && !finished; ++i)
	{
		qApp->processEvents();
	}
	REQUIRE(finished);
	CHECK(fixture.mServices->patient()->getDatas().size() == before + 1);
}

TEST_CASE("ImportWidget: image, mesh and point files are imported, without parents between them", "[integration][org.custusx.core.filemanager]")
{
	cxtest::SessionStorageTestFixture fixture;
	fixture.createSessions();
	fixture.loadSession1();
	cx::FileManagerServicePtr fileManager = cx::FileManagerServiceProxy::create(fixture.mContext);
	std::unique_ptr<cx::ImportWidget> importWidget(new cx::ImportWidget(fileManager, fixture.mServices));
	QString path = cx::DataLocations::getTestDataPath();
	QStringList files;
	files << path + "/Phantoms/Kaisa/MetaImage/Kaisa.mhd";
	files << path + "/testing/default_volume/Default.mhd";
	files << path + "/testing/NIfTI/Case1-T1.nii";
	files << path + "/testing/videographics/funnel_Y_axis.stl";
	files << path + "/testing/metrics_export_import/metric_tags_with_labels.tag";
	importWidget->addFiles(files);
	QStackedWidget* stack = importWidget->findChild<QStackedWidget*>();
	REQUIRE(stack);
	CHECK(stack->count() == files.size());

	std::map<QString, cx::DataPtr> before = fixture.mServices->patient()->getDatas();
	QMetaObject::invokeMethod(importWidget.get(), "importButtonClicked");
	std::map<QString, cx::DataPtr> after = fixture.mServices->patient()->getDatas();

	QStringList imported;
	for (std::map<QString, cx::DataPtr>::iterator iter = after.begin(); iter != after.end(); ++iter)
	{
		if (!before.count(iter->first))
		{
			imported << iter->second->getType() + " " + iter->second->getName() + " parent: " + iter->second->getParentSpace();
			if (iter->second->getType() == "image" || iter->second->getType() == "mesh")
			{
				INFO(imported.last().toStdString());
				CHECK(iter->second->getParentSpace().isEmpty());
			}
		}
	}
	INFO(imported.join("\n").toStdString());
	CHECK(imported.filter("image ").size() == 3);
	CHECK(imported.filter("mesh ").size() == 1);
	CHECK(imported.filter("pointMetric ").size() > 0);
}

TEST_CASE("ImportWidget: removing an import list tells it", "[integration][org.custusx.core.filemanager]")
{
	cxtest::SessionStorageTestFixture fixture;
	fixture.createSessions();
	fixture.loadSession1();
	cx::FileManagerServicePtr fileManager = cx::FileManagerServiceProxy::create(fixture.mContext);
	std::unique_ptr<cx::ImportWidget> importWidget(new cx::ImportWidget(fileManager, fixture.mServices));
	QString path = cx::DataLocations::getTestDataPath();
	importWidget->addFiles(QStringList() << path + "/testing/default_volume/Default.mhd" << path + "/testing/NIfTI/Case1-T1.nii");
	int removed = 0;
	QObject::connect(importWidget.get(), &cx::ImportWidget::importListRemoved, [&removed]() { ++removed; });

	QTableWidget* table = nullptr;
	for (QTableWidget* candidate : importWidget->findChildren<QTableWidget*>())
	{
		table = qobject_cast<QPushButton*>(candidate->cellWidget(0, 0)) ? candidate : table;
	}
	REQUIRE(table);
	REQUIRE(table->rowCount() == 2);
	QList<QWidget*> lists = importWidget->getImportLists();
	REQUIRE(lists.size() == 2);
	QPushButton* remove = qobject_cast<QPushButton*>(table->cellWidget(0, 0));
	REQUIRE(remove);
	remove->click();
	CHECK(removed == 1);
	CHECK(importWidget->getImportLists() == (QList<QWidget*>() << lists[1]));
	remove = qobject_cast<QPushButton*>(table->cellWidget(0, 0));
	REQUIRE(remove);
	remove->click();
	CHECK(removed == 2);
	CHECK(importWidget->getImportListCount() == 0);
}

TEST_CASE("ImportWidget: cancelling the Fraxinus dialog removes its list, and a following import imports only the other lists", "[integration][org.custusx.core.filemanager]")
{
	cxtest::SessionStorageTestFixture fixture;
	fixture.createSessions();
	fixture.loadSession1();
	cx::FileManagerServicePtr fileManager = cx::FileManagerServiceProxy::create(fixture.mContext);
	std::unique_ptr<cx::ImportWidget> importWidget(new cx::ImportWidget(fileManager, fixture.mServices));
	QString folder = cx::DataLocations::getTestDataPath() + "/testing/Dicom_series_import";
	importWidget->addFiles(QStringList() << cx::DataLocations::getTestDataPath() + "/testing/default_volume/Default.mhd");
	REQUIRE(importWidget->getImportListCount() == 1);
	QWidget* other = importWidget->getImportLists()[0];

	QTimer cancel;
	QObject::connect(&cancel, &QTimer::timeout, [&]()
	{
		cx::SimpleImportDataDialog* dialog = importWidget->findChild<cx::SimpleImportDataDialog*>();
		if (dialog && dialog->isVisible())
		{
			dialog->reject();
		}
	});
	cancel.start(1);
	importWidget->readDicomWithDialog(QStringList() << folder, cx::imCT, cx::istTHORAX_CT);
	cancel.stop();
	CHECK_FALSE(importWidget->isLoading());
	CHECK(importWidget->getImportLists() == (QList<QWidget*>() << other));

	int finished = 0;
	QObject::connect(importWidget.get(), &cx::ImportWidget::finishedImporting, [&finished]() { ++finished; });
	std::map<QString, cx::DataPtr> before = fixture.mServices->patient()->getDatas();
	QMetaObject::invokeMethod(importWidget.get(), "importButtonClicked");
	CHECK(finished == 1);
	CHECK(fixture.mServices->patient()->getDatas().size() == before.size() + 1);
}

TEST_CASE("DICOMReader: a cancelled reading is reported", "[integration][org.custusx.core.filemanager]")
{
	cxtest::SessionStorageTestFixture fixture;
	fixture.createSessions();
	fixture.loadSession1();
	QString folder = cx::DataLocations::getTestDataPath() + "/testing/Dicom_series_import";
	cx::DICOMReader reader(fixture.mServices->patient(), false);
	reader.startReadingSeries(folder, [](QString, int, int) { return true; });
	CHECK_FALSE(reader.wasReadingCancelled());
	reader.startReadingSeries(folder, [](QString, int, int) { return false; });
	CHECK(reader.wasReadingCancelled());
	reader.finishReadingSeries();
}
