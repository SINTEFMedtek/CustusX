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
#include <QVBoxLayout>
#include <QUrl>
#include "cxImportWidget.h"
#include "cxImportDataTypeWidget.h"
#include "cxVisServices.h"
#include "cxFileManagerService.h"
#include "cxImage.h"
#include "cxtestUtilities.h"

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
	ImportDataTypeWidgetTest(ImportDataTypeWidgetVariables variables) :
		cx::ImportDataTypeWidget(variables.mImportwidget, variables.mVisServices, variables.mDatas, variables.mParentCandidates, variables.mFileName, variables.mModalitySuggestion)
	{}

	void setModality(cx::ImagePtr image, cx::IMAGE_MODALITY modalitySuggestion, cx::IMAGE_SUBTYPE subtype = cx::istUNKNOWN)
	{
		return cx::ImportDataTypeWidget::setModality(image, modalitySuggestion, subtype);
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

