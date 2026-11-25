/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxImportWidget.h"
#include <memory>

#include <QTreeWidgetItem>

#include <vtkImageData.h>
#include <QFileDialog>
#include <QPushButton>
#include <QLabel>
#include <QTableWidget>
#include <QListView>
#include <QHeaderView>
#include <QApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QStackedWidget>
#include <QProgressDialog>
#include <QTextStream>
#include <QMessageBox>
#include <QUrl>
#include <QTimer>
#include <QProgressBar>
#include <QSplitter>
#include "cxDICOMReader.h"
#include "cxImportPreview.h"
#include "cxImportSeriesSelection.h"
#include "cxForwardDeclarations.h"
#include "cxFileReaderWriterService.h"
#include "cxVisServices.h"
#include "cxLogger.h"
#include "cxPatientModelService.h"
#include "cxProfile.h"
#include "cxImportDataTypeWidget.h"
#include "cxSessionStorageService.h"
#include "cxImage.h"
#include "cxMesh.h"
#include "cxPointMetric.h"
#include "cxUtilHelpers.h"
#include "cxEnumConversion.h"

#ifdef CX_WINDOWS
#include <windows.h>
#include <setupapi.h>
#include <initguid.h>
#include <devguid.h>
#pragma comment(lib, "setupapi.lib")
#endif

namespace cx
{
/*
 * TODOS:
 * * implement coordinate system guess
 * * implement parent guess
 * * implement auto RAS to LPS conversion
 */


SimpleImportDataDialog::SimpleImportDataDialog(ImportDataTypeWidget* widget, QWidget* parent) :
	mImportDataTypeWidget(widget),
	QDialog(parent)
{
	this->setAttribute(Qt::WA_DeleteOnClose);

	this->setWindowTitle("Select data for import: Mark the correct type in the data lines");
	QVBoxLayout* layout = new QVBoxLayout(this);

	mSimpleTableWidget = mImportDataTypeWidget->getSimpleTableWidget();

	connect(mSimpleTableWidget, &QTableWidget::cellChanged, this, &SimpleImportDataDialog::cellChangedSlot);

	layout->addWidget(mSimpleTableWidget, 1);
	mPreview = new QLabel(this);
	mPreview->setAlignment(Qt::AlignCenter);
	mPreview->setToolTip("Middle slice of the clicked series");
	layout->addWidget(mPreview);
	connect(mSimpleTableWidget, &QTableWidget::cellClicked, this, [=](int row, int) { this->showPreview(row); });
	this->checkSuggestedTypes();
	this->showPreview(0);

	QPushButton* importButton = new QPushButton("Import", this);
	QPushButton* cancelButton = new QPushButton("Cancel", this);
	layout->addStretch();
	QHBoxLayout* buttonLayout = new QHBoxLayout();
	buttonLayout->addWidget(cancelButton);
	buttonLayout->addWidget(importButton);
	layout->addLayout(buttonLayout);

	connect(importButton, &QPushButton::clicked, this, &SimpleImportDataDialog::importClicked);
	connect(cancelButton, &QPushButton::clicked, this, &SimpleImportDataDialog::cancelClicked);
	cancelButton->setFocus();
}

void SimpleImportDataDialog::cellChangedSlot(int row, int column)
{
	if(column == mImportDataTypeWidget->mCheckBoxCTColumn)
	{
		if(mSimpleTableWidget->item(row, mImportDataTypeWidget->mCheckBoxCTColumn)->checkState() == Qt::Checked)
		{
			mSimpleTableWidget->item(row, mImportDataTypeWidget->mCheckBoxPETColumn)->setCheckState(Qt::Unchecked);
			mSimpleTableWidget->item(row, mImportDataTypeWidget->mCheckBoxPETCTColumn)->setCheckState(Qt::Unchecked);
		}
	}
	else if(column == mImportDataTypeWidget->mCheckBoxPETColumn)
	{
		if(mSimpleTableWidget->item(row, mImportDataTypeWidget->mCheckBoxPETColumn)->checkState() == Qt::Checked)
		{
			mSimpleTableWidget->item(row, mImportDataTypeWidget->mCheckBoxCTColumn)->setCheckState(Qt::Unchecked);
			mSimpleTableWidget->item(row, mImportDataTypeWidget->mCheckBoxPETCTColumn)->setCheckState(Qt::Unchecked);
		}
	}
	else if(column == mImportDataTypeWidget->mCheckBoxPETCTColumn)
	{
		if(mSimpleTableWidget->item(row, mImportDataTypeWidget->mCheckBoxPETCTColumn)->checkState() == Qt::Checked)
		{
			mSimpleTableWidget->item(row, mImportDataTypeWidget->mCheckBoxCTColumn)->setCheckState(Qt::Unchecked);
			mSimpleTableWidget->item(row, mImportDataTypeWidget->mCheckBoxPETColumn)->setCheckState(Qt::Unchecked);
		}
	}
}

void SimpleImportDataDialog::checkSuggestedTypes()
{
	ImportCtPetChoice choice = ImportSeriesSelection::chooseCtAndPet(ImportSeriesSelection::createInfos(mImportDataTypeWidget->getDatas()));
	int rows = mSimpleTableWidget->rowCount();
	if ((choice.thoraxCt >= 0) && (choice.thoraxCt < rows))
	{
		mSimpleTableWidget->item(choice.thoraxCt, mImportDataTypeWidget->mCheckBoxCTColumn)->setCheckState(Qt::Checked);
	}
	if ((choice.pet >= 0) && (choice.pet < rows))
	{
		mSimpleTableWidget->item(choice.pet, mImportDataTypeWidget->mCheckBoxPETColumn)->setCheckState(Qt::Checked);
	}
	if ((choice.petCt >= 0) && (choice.petCt < rows))
	{
		mSimpleTableWidget->item(choice.petCt, mImportDataTypeWidget->mCheckBoxPETCTColumn)->setCheckState(Qt::Checked);
	}
}

void SimpleImportDataDialog::showPreview(int row)
{
	std::vector<DataPtr> datas = mImportDataTypeWidget->getDatas();
	bool hasRow = (row >= 0) && (row < int(datas.size()));
	ImportPreview::showPreview(mPreview, hasRow ? datas[row] : DataPtr());
}

std::vector<DataPtr> SimpleImportDataDialog::getSelectedData()
{
	std::vector<DataPtr> datas = mImportDataTypeWidget->getDatas();
	std::vector<DataPtr> retval = std::vector<DataPtr>();

	int row = 0;
	for (std::vector<DataPtr>::iterator it = datas.begin(); it != datas.end(); ++it)
	{
		DataPtr data = (*it);
		if(this->isSelectedAndSetType(data, row))
			retval.push_back(data);
		row++;
	}
	return retval;
}

bool SimpleImportDataDialog::isSelectedAndSetType(DataPtr data, int row)
{
	ImagePtr image = std::dynamic_pointer_cast<Image>(data);
	if(!image)
		return false;

	int filenameColumn = 1;

	IMAGE_MODALITY modality = imUNKNOWN;
	IMAGE_SUBTYPE subtype = istUNKNOWN;
	if(mSimpleTableWidget->item(row, mImportDataTypeWidget->mCheckBoxCTColumn)->checkState() == Qt::Checked)
	{
		modality = imCT;
		subtype = istTHORAX_CT;
	}
	else if(mSimpleTableWidget->item(row, mImportDataTypeWidget->mCheckBoxPETColumn)->checkState() == Qt::Checked)
	{
		modality = imPET;
		subtype = istPET;
	}
	else if(mSimpleTableWidget->item(row, mImportDataTypeWidget->mCheckBoxPETCTColumn)->checkState() == Qt::Checked)
	{
		modality = imCT;
		subtype = istPET_CT;
	}
	else
		return false;

//	CX_LOG_DEBUG() << "Setting image " << image->getName() << " modality to: "  << enum2string(modality) << " subtype to: " << enum2string(subtype);
	image->setModality(modality);
	image->setImageType(subtype);
	return true;
}

void SimpleImportDataDialog::importClicked()
{
	std::vector<DataPtr> selectedData = this->getSelectedData();
	if(!selectedData.empty())
	{
		mImportDataTypeWidget->setData(selectedData);
		accept();
	}
}

void SimpleImportDataDialog::cancelClicked()
{
	mImportDataTypeWidget->setData(std::vector<DataPtr>());
	reject();
}

ImportWidget::ImportWidget(cx::FileManagerServicePtr filemanager, cx::VisServicesPtr services) :
	BaseWidget(NULL, "import_widget", "Import"),
	mSelectedIndexInTable(0),
	mFileManager(filemanager),
	mVisServices(services)
{
	//see https://wiki.qt.io/How_to_Use_QTableWidget
	mTableWidget = new QTableWidget();
	mTableWidget->setRowCount(0);
	mTableWidget->setColumnCount(3);
	mTableHeader<<""<<"Status"<<"Filename";
	mTableWidget->setHorizontalHeaderLabels(mTableHeader);
	mTableWidget->horizontalHeader()->setStretchLastSection(true);
	mTableWidget->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
	mTableWidget->verticalHeader()->setVisible(false);
	mTableWidget->setEditTriggers(QAbstractItemView::NoEditTriggers);
	mTableWidget->setSelectionBehavior(QAbstractItemView::SelectRows);
	mTableWidget->setSelectionMode(QAbstractItemView::SingleSelection);
	mTableWidget->setShowGrid(false);
	mTableWidget->setStyleSheet("QTableView {selection-background-color: #ACCEF7;}");
	if (QScreen* primaryScreen = QGuiApplication::primaryScreen())
		mTableWidget->setGeometry(primaryScreen->geometry());
	connect(mTableWidget, &QTableWidget::currentCellChanged, this, &ImportWidget::tableItemSelected);

	mStackedWidget = new QStackedWidget;

	mTopLayout = new QVBoxLayout();
	this->setLayout(mTopLayout);
	QPushButton *addMoreFilesButton = new QPushButton("Add more files...");
	QHBoxLayout *buttonLayout = new QHBoxLayout();
	QPushButton *importButton = new QPushButton("Import");
	mImportButton = importButton;
	mAddMoreFilesButton = addMoreFilesButton;
	QPushButton *cancelButton = new QPushButton("Cancel");
	buttonLayout->addWidget(importButton);
	buttonLayout->addWidget(cancelButton);
	buttonLayout->addWidget(addMoreFilesButton);
	buttonLayout->addStretch();
	mTopLayout->addLayout(buttonLayout);
	mProgressLabel = new QLabel();
	mProgressBar = new QProgressBar();
	mProgressLabel->hide();
	mProgressBar->hide();
	mTopLayout->addWidget(mProgressLabel);
	mTopLayout->addWidget(mProgressBar);
	mTopLayout->addWidget(new QLabel("Supports: "+this->generateFileTypeFilter()));
	mTopLayout->addWidget(mTableWidget);
	mTopLayout->addWidget(mStackedWidget);
	mTopLayout->addStretch();

	connect(addMoreFilesButton, &QPushButton::clicked, this, [=](){this->addMoreFilesButtonClicked(imUNKNOWN, istUNKNOWN, false, true);});
	connect(importButton, &QPushButton::clicked, this, &ImportWidget::importButtonClicked);
	connect(cancelButton, &QPushButton::clicked, this, &ImportWidget::cancelButtonClicked);
	connect(this, &ImportWidget::finishedImporting, this, &ImportWidget::cleanUpAfterImport);

	QAction* addMoreFilesButtonClickedAction = new QAction("AddMoreFilesButtonClickedAction", this);
	this->addAction(addMoreFilesButtonClickedAction);
	connect(addMoreFilesButtonClickedAction, &QAction::triggered, this, [=](){this->addMoreFilesButtonClicked(imUNKNOWN, istUNKNOWN, false, true);});

	//Create actions for setting CT and PET modality, used by Fraxinus
	QAction* addFilesForImportWithDialogAction = new QAction("AddFilesForImportWithDialogAction", this);
	QAction* addFilesForImportWithDialogActionCTThorax = new QAction("AddFilesForImportWithDialogActionCTThorax", this);
	QAction* addFilesForImportWithDialogActionPETCT = new QAction("AddFilesForImportWithDialogActionPETCT", this);
	QAction* addFilesForImportWithDialogActionPET = new QAction("AddFilesForImportWithDialogActionPET", this);
	QAction* addFilesForImportFromUSBActionCTThorax = new QAction("AddFilesForImportFromUSBCT", this);
	this->addAction(addFilesForImportWithDialogAction);
	this->addAction(addFilesForImportWithDialogActionCTThorax);
	this->addAction(addFilesForImportWithDialogActionPETCT);
	this->addAction(addFilesForImportWithDialogActionPET);
	this->addAction(addFilesForImportFromUSBActionCTThorax);
	connect(addFilesForImportWithDialogAction, &QAction::triggered, this, [=](){this->addFilesForImportWithDialogTriggerend();});
	connect(addFilesForImportWithDialogActionCTThorax, &QAction::triggered, this, [=](){this->addFilesForImportWithDialogTriggerend(imCT, istTHORAX_CT);});
	connect(addFilesForImportWithDialogActionPETCT, &QAction::triggered, this, [=](){this->addFilesForImportWithDialogTriggerend(imCT, istPET_CT);});
	connect(addFilesForImportWithDialogActionPET, &QAction::triggered, this, [=](){this->addFilesForImportWithDialogTriggerend(imPET);});
	connect(addFilesForImportFromUSBActionCTThorax, &QAction::triggered, this, [=](){this->addFilesForImportWithDialogTriggerend(imCT, istTHORAX_CT, true);});

	QAction* importButtonClickedAction = new QAction("ImportButtonClickedAction", this);
	this->addAction(importButtonClickedAction);
	connect(importButtonClickedAction, &QAction::triggered, this, &ImportWidget::importButtonClicked);
}

int ImportWidget::insertDataIntoTable(QString fullfilename, std::vector<DataPtr> data)
{
	int newRowIndex = mTableWidget->rowCount();
	mTableWidget->setRowCount(newRowIndex+1);
	mTableWidget->selectRow(mSelectedIndexInTable);
	QString status;
	bool allDataOk = true;
	for(unsigned i=0; i<data.size(); ++i)
	{
		if(!data[i])
			allDataOk = false;
	}
	status = allDataOk ? "ok" : "error";
	QFileInfo fileInfo(fullfilename);
	QString filename = fileInfo.fileName();

	QIcon trashcan(":/icons/open_icon_library/edit-delete-2.png");
	QPushButton *removeButton = new QPushButton(trashcan,"");
	connect(removeButton, &QPushButton::clicked, this, &ImportWidget::removeRowFromTableAndRemoveFilenameFromImportList);

	mTableWidget->setCellWidget(newRowIndex, 0, removeButton);
	mTableWidget->setItem(newRowIndex, 1, new QTableWidgetItem(status));
	QTableWidgetItem *filenameItem = new QTableWidgetItem(filename);
	filenameItem->setData(Qt::ToolTipRole, fullfilename);
	mTableWidget->setItem(newRowIndex, 2, filenameItem);

	return newRowIndex;
}

void ImportWidget::addFilesForImportWithDialogTriggerend(IMAGE_MODALITY modalitySuggestion, IMAGE_SUBTYPE subtype, bool fromUSB)
{
	ImportDataTypeWidget* widget = this->addMoreFilesButtonClicked(modalitySuggestion, subtype, fromUSB);
	if(widget && widget->getDatas().size() > 0)
	{
		if(!this->tryAutoAssignModalitiesForCT(widget))
		{
			SimpleImportDataDialog* dialog = new SimpleImportDataDialog(widget, this);
			dialog->exec();
		}
	}
}

bool ImportWidget::tryAutoAssignModalitiesForCT(ImportDataTypeWidget* widget)
{
	std::vector<DataPtr> datas = widget->getDatas();
	bool allImages = true;
	for(DataPtr& data : datas)
	{
		allImages = allImages && std::dynamic_pointer_cast<Image>(data);
	}
	ImportCtPetChoice choice = ImportSeriesSelection::chooseCtAndPet(ImportSeriesSelection::createInfos(datas));
	PatientModelServicePtr patient = mVisServices->patient();
	bool hasThoraxCt = bool(patient->getImage(imCT, istTHORAX_CT));
	bool hasPet = patient->getImage(imCT, istPET_CT) || patient->getImage(imPET, istPET);

	std::vector<DataPtr> chosen;
	if (allImages && (choice.pet < 0) && (choice.thoraxCt >= 0) && !hasThoraxCt)
	{
		this->setImageType(datas[choice.thoraxCt], imCT, istTHORAX_CT, chosen);
	}
	else if (allImages && (choice.pet >= 0) && (choice.petCt >= 0) && (choice.thoraxCt >= 0) && !hasThoraxCt && !hasPet)
	{
		this->setImageType(datas[choice.pet], imPET, istPET, chosen);
		this->setImageType(datas[choice.petCt], imCT, istPET_CT, chosen);
		this->setImageType(datas[choice.thoraxCt], imCT, istTHORAX_CT, chosen);
	}
	if (!chosen.empty())
	{
		widget->setData(chosen);
	}
	return !chosen.empty();
}

void ImportWidget::setImageType(DataPtr data, IMAGE_MODALITY modality, IMAGE_SUBTYPE subtype, std::vector<DataPtr>& chosen)
{
	ImagePtr image = std::dynamic_pointer_cast<Image>(data);
	image->setModality(modality);
	image->setImageType(subtype);
	chosen.push_back(data);
}

bool ImportWidget::shouldWarnNoDICOMFound(bool fromUSB, bool addedDICOM)
{
	// Only relevant for the USB import action, which only ever expects DICOM
	// data on the stick - the general "add files" dialog also accepts plain
	// image files (.mhd/.raw etc.), which legitimately have no DICOM data.
	return fromUSB && !addedDICOM;
}

ImportDataTypeWidget* ImportWidget::addMoreFilesButtonClicked(IMAGE_MODALITY modalitySuggestion, IMAGE_SUBTYPE subtype, bool fromUSB, bool dicomInBackground)
{
	ImportDataTypeWidget *widget = NULL;
	QStringList filenames;
	if(this->isReadingDicom())
		filenames.clear();
	else if(fromUSB)
		filenames = this->getUSBPaths();
	else
		filenames = this->openFileBrowserForSelectingFiles();

	if(filenames.empty())
		return widget;

	bool addedDICOM = false;

	for(int i = 0; i < filenames.size(); ++i)
	{
		QString filename = filenames[i];
		QString fileType = mFileManager->getFileReaderName(filename);
		if((fileType == "DICOMReader") && dicomInBackground)
		{
			mPendingDicomFolders << filename;
			addedDICOM = true;
			continue;
		}
		if(fileType == "DICOMReader")
		{
			if(addedDICOM)
			{
				CX_LOG_WARNING() << "Several DICOM files or folders were selected. Each is read separately, so a series may be listed more than once.";
			}
			addedDICOM = true;
		}

		mFileNames.push_back(filename);

		std::vector<DataPtr> newData = mFileManager->read(filename);
		if(newData.size() > 0)
		{
			//TODO: Make sure we get no circular parent hierarchies
			int index = this->insertDataIntoTable(filename, newData);
			widget = new ImportDataTypeWidget(this, mVisServices, newData, mParentCandidates, filename, modalitySuggestion, subtype);
			mStackedWidget->insertWidget(index, widget);
			mNotImportedData.insert(mNotImportedData.end(), newData.begin(), newData.end());//Update mNotImportedData with new data
		}
	}

	if(ImportWidget::shouldWarnNoDICOMFound(fromUSB, addedDICOM))
		QMessageBox::information(this, "DICOM not found", "No DICOM data was found");

	this->generateParentCandidates();
	if (!mPendingDicomFolders.empty() && !mDicomLoader)
	{
		this->startNextDicomFolder();
	}
	return widget;
}

void ImportWidget::startNextDicomFolder()
{
	QString folder = mPendingDicomFolders.takeFirst();
	this->setLoading(true);
	mCancelLoading = false;
	mDicomLoader.reset(new DICOMReader(mVisServices->patient(), false));
	mPendingSeries = mDicomLoader->startReadingSeries(folder, [this](QString text, int value, int maximum)
	{
		return this->showProgress(text, value, maximum);
	});
	mSeriesTotal = mPendingSeries.size();
	if (!mCancelLoading)
	{
		mFileNames.push_back(folder);
		std::vector<DataPtr> noData;
		mLoadingWidget = new ImportDataTypeWidget(this, mVisServices, noData, mParentCandidates, folder);
		int index = this->insertDataIntoTable(folder, noData);
		mStackedWidget->insertWidget(index, mLoadingWidget);
		mStackedWidget->setCurrentWidget(mLoadingWidget);
		this->setStatus(mLoadingWidget, QString("reading 0/%1").arg(mSeriesTotal));
	}
	QTimer::singleShot(0, this, &ImportWidget::readNextSeries);
}

void ImportWidget::readNextSeries()
{
	if (mDicomLoader && mLoadingWidget && !mPendingSeries.empty() && !mCancelLoading)
	{
		ImagePtr image = mDicomLoader->readSeries(mPendingSeries.takeFirst(), []() { qApp->processEvents(); });
		if (image && mLoadingWidget)
		{
			mLoadingWidget->addData(image);
			mNotImportedData.push_back(image);
		}
		int read = mSeriesTotal - mPendingSeries.size();
		this->setStatus(mLoadingWidget, QString("reading %1/%2").arg(read).arg(mSeriesTotal));
		this->showProgress(QString("Reading DICOM series %1 of %2...").arg(read + 1).arg(mSeriesTotal), read, mSeriesTotal);
		QTimer::singleShot(0, this, &ImportWidget::readNextSeries);
	}
	else
	{
		this->finishDicomFolder();
	}
}

void ImportWidget::finishDicomFolder()
{
	if (mDicomLoader)
	{
		mDicomLoader->finishReadingSeries();
		mDicomLoader.reset();
	}
	bool hasData = mLoadingWidget && !mLoadingWidget->getDatas().empty();
	this->setStatus(mLoadingWidget, hasData ? "ok" : "no images");
	mLoadingWidget = NULL;
	if (mCancelLoading)
	{
		mPendingDicomFolders.clear();
	}
	if (mPendingDicomFolders.empty())
	{
		this->setLoading(false);
		this->generateParentCandidates();
	}
	else
	{
		this->startNextDicomFolder();
	}
}

bool ImportWidget::showProgress(QString text, int value, int maximum)
{
	mProgressLabel->setText(text);
	mProgressBar->setMaximum(maximum);
	mProgressBar->setValue(value);
	mProgressLabel->show();
	mProgressBar->show();
	qApp->processEvents();
	return !mCancelLoading;
}

void ImportWidget::setLoading(bool loading)
{
	mProgressLabel->setVisible(loading && !mProgressLabel->text().isEmpty());
	mProgressBar->setVisible(loading && (mProgressBar->maximum() > 0));
	if (!loading)
	{
		mProgressLabel->clear();
		mProgressBar->reset();
	}
	mImportButton->setEnabled(!loading);
	mAddMoreFilesButton->setEnabled(!loading);
	mImportButton->setToolTip(loading ? "Wait until all DICOM series are read" : "");
}

void ImportWidget::setStatus(QWidget* widget, QString status)
{
	int row = widget ? mStackedWidget->indexOf(widget) : -1;
	QTableWidgetItem* item = (row >= 0) ? mTableWidget->item(row, 1) : NULL;
	if (item)
	{
		item->setText(status);
	}
}

QList<QUrl> ImportWidget::addSidebarPaths(QList<QUrl> urls, QStringList paths)
{
	for (const QString& path : paths)
	{
		QUrl url = QUrl::fromLocalFile(path);
		if (!urls.contains(url))
		{
			urls.append(url);
		}
	}
	return urls;
}

QStringList ImportWidget::getUSBPaths()
{
	QStringList usbPaths;

#ifdef CX_LINUX
	QFile file("/proc/mounts");
	if (file.open(QIODevice::ReadOnly | QIODevice::Text))
	{
		QTextStream mounts(&file);
		QString line;
		while (!(line = mounts.readLine()).isNull())
		{
			QStringList list = line.split(" ");
			if (list.size() < 3)
				continue;

			QString device = list[0];
			QString mountPoint = list[1];

			if (device.startsWith("/dev/sd") &&
				(mountPoint.startsWith("/media") || mountPoint.startsWith("/run/media")))
			{
				usbPaths.append(mountPoint.replace("\\040", " "));
			}
		}
		file.close();
	}

#endif // CX_LINUX

#ifdef CX_WINDOWS

	WCHAR drives[512];
	DWORD len = GetLogicalDriveStringsW(512, drives);

	for (DWORD i = 0; i < len; )
	{
		QString drive = QString::fromWCharArray(&drives[i]);
		i += drive.length() + 1; // advance to next string

		// Only removable drives
		if (GetDriveTypeW((LPCWSTR)drive.utf16()) != DRIVE_REMOVABLE)
			continue;

		// Now check if the removable drive is actually USB
		bool isUSB = false;

		HDEVINFO hDevInfo = SetupDiGetClassDevsW(
			&GUID_DEVINTERFACE_DISK, nullptr, nullptr,
			DIGCF_PRESENT | DIGCF_DEVICEINTERFACE
		);

		if (hDevInfo == INVALID_HANDLE_VALUE)
			continue;

		SP_DEVICE_INTERFACE_DATA ifaceData;
		ifaceData.cbSize = sizeof(SP_DEVICE_INTERFACE_DATA);

		for (DWORD idx = 0; SetupDiEnumDeviceInterfaces(hDevInfo, nullptr,
			&GUID_DEVINTERFACE_DISK, idx, &ifaceData); idx++)
		{
			DWORD needed = 0;
			SetupDiGetDeviceInterfaceDetailW(hDevInfo, &ifaceData, nullptr, 0, &needed, nullptr);

			PSP_DEVICE_INTERFACE_DETAIL_DATA_W detail =
				(PSP_DEVICE_INTERFACE_DETAIL_DATA_W)malloc(needed);
			detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);

			if (SetupDiGetDeviceInterfaceDetailW(hDevInfo, &ifaceData,
				detail, needed, nullptr, nullptr))
			{
				QString path = QString::fromWCharArray(detail->DevicePath);

				if (path.contains("USBSTOR", Qt::CaseInsensitive))
					isUSB = true;
			}

			free(detail);
			if (isUSB)
				break;
		}

		SetupDiDestroyDeviceInfoList(hDevInfo);

		if (isUSB)
			usbPaths.append(drive);
	}

#endif // CX_WINDOWS


	// Notify user if nothing found
	if (usbPaths.isEmpty())
	{
		CX_LOG_WARNING("No USB storage found");
		QMessageBox::information(this, "USB not found",
			"Found no USB storage device connected to the computer");
	}

	return usbPaths;
}

void ImportWidget::showProgressDialog(QProgressDialog &progress)
{
	progress.setWindowModality(Qt::WindowModal);
	progress.setMinimumDuration(0);
	//It seems like QProgressDialog won't show correctly for only a few steps, or for a long processing time
	//This helps start the progress bar
	for(int i = 0; i < 100; ++i)
	{
		progress.setValue(i);
		sleep_ms(1);
	}
}

void ImportWidget::importButtonClicked()
{
	if (!this->isReadingDicom())
	{
		this->clearData();
		emit readyToImport();
		emit finishedImporting();

		mVisServices->session()->save();//AutoSave
	}
}

bool ImportWidget::isReadingDicom() const
{
	bool retval = bool(mDicomLoader);
	if (retval)
	{
		reportWarning("Wait until the DICOM series are read, or press Cancel");
	}
	return retval;
}

void ImportWidget::cancelButtonClicked()
{
	mCancelLoading = true;
	mPendingDicomFolders.clear();
	this->clearData();
	emit finishedImporting();
}

void ImportWidget::clearData()
{
	mParentCandidates.clear();
	mNotImportedData.clear();
}

void ImportWidget::removeWidget(QWidget *widget)
{
	mTopLayout->removeWidget(widget);
	widget->deleteLater();
}

void ImportWidget::removeRowFromTableAndRemoveFilenameFromImportList()
{
	QPushButton *button = qobject_cast<QPushButton*>(QObject::sender());
	int rowindex = ImportDataTypeWidget::findRowIndexContainingButton(button, mTableWidget);
	int filenamecolumn = 2;
	QString fullfilename = mTableWidget->item(rowindex, filenamecolumn)->data(Qt::ToolTipRole).toString();
	if(rowindex != -1)
		mTableWidget->removeRow(rowindex);
	int numberOfRemovedEntries = mFileNames.removeAll(fullfilename);

	QWidget *widgetToRemove = mStackedWidget->widget(rowindex);
	mStackedWidget->removeWidget(widgetToRemove);
}

void ImportWidget::tableItemSelected(int currentRow, int currentColumn, int previousRow, int previousColumn)
{
	if(currentRow == mSelectedIndexInTable)
		return;

	mStackedWidget->setCurrentIndex(currentRow);
	mSelectedIndexInTable = currentRow;
}

void ImportWidget::cleanUpAfterImport()
{
	//clear data
	//mData.clear();
	mFileNames.clear();

	//reset table
	mTableWidget->clear();
	mTableWidget->setRowCount(0);
	mTableWidget->setHorizontalHeaderLabels(mTableHeader);
	//clear the stacked widget
	for(int i=mStackedWidget->count()-1; i>=0; --i)
	{
		QWidget *widgetToRemove = mStackedWidget->widget(i);
		mStackedWidget->removeWidget(widgetToRemove);
		delete widgetToRemove;
	}
}

QStringList ImportWidget::openFileBrowserForSelectingFiles()
{
	QString file_type_filter = generateFileTypeFilter();

	QFileDialog dialog(this->parentWidget(), QString(tr("Select Medical Image file(s)/folder(s) for import")), QDir::homePath(), tr(file_type_filter.toStdString().c_str()));
	dialog.setFileMode(QFileDialog::Directory);

	// Select multiple files and directories at the same time in QFileDialog
	//https://www.qtcentre.org/threads/43841-QFileDialog-to-select-files-AND-folders
	dialog.setOption(QFileDialog::DontUseNativeDialog, true);
	dialog.setSidebarUrls(addSidebarPaths(dialog.sidebarUrls(), this->getUSBPaths()));
	QListView* sidebar = dialog.findChild<QListView*>("sidebar");
	if (sidebar)
	{
		sidebar->setMinimumWidth(std::max(150, sidebar->sizeHintForColumn(0) + 2*sidebar->frameWidth() + 10));
	}
	QListView *l = dialog.findChild<QListView*>("listView");
	if (l)
		l->setSelectionMode(QAbstractItemView::MultiSelection);
	QTreeView *t = dialog.findChild<QTreeView*>();
	if (t)
		t->setSelectionMode(QAbstractItemView::MultiSelection);

	QStringList fileName;
	if (dialog.exec())
		fileName = dialog.selectedFiles();
	fileName = removeDirIfSubdirIsIncluded(fileName);

	if (fileName.empty())
	{
		report("Import canceled");
	}

	return fileName;
}

QStringList ImportWidget::removeDirIfSubdirIsIncluded(QStringList importFiles)
{
	QStringList retval;
	QStringList allDirs;
	for(int i = 0; i < importFiles.size(); ++i)
	{
		if(!QFileInfo(importFiles[i]).isDir())
			retval << importFiles[i];//Insert all files
		else
			allDirs << importFiles[i];
	}

	QStringList removeDirs;
	for(int i = 0; i < importFiles.size(); ++i)
	{
		for(int j = 0; j < allDirs.size(); ++j)
		{
			if(i != j)
				if(importFiles[i].contains(allDirs[j]))
					removeDirs << allDirs[j];
		}
	}
	for(int i = 0; i < allDirs.size(); ++i)
	{
		bool addDir = true;
		for(int j  = 0; j < removeDirs.size(); ++j)
		{
			if(allDirs[i] == removeDirs[j])
				addDir = false;
		}
		if(addDir)
			retval << allDirs[i];
	}
	return retval;
}

QString ImportWidget::generateFileTypeFilter() const
{
	QString file_type_filter;
	std::vector<FileReaderWriterServicePtr> mesh_readers = mVisServices->file()->getImportersForDataType(Mesh::getTypeName());
	std::vector<FileReaderWriterServicePtr> image_readers = mVisServices->file()->getImportersForDataType(Image::getTypeName());
	std::vector<FileReaderWriterServicePtr> point_metric_readers = mVisServices->file()->getImportersForDataType(PointMetric::getTypeName());
	std::vector<FileReaderWriterServicePtr> readers;
	readers.insert( readers.end(), mesh_readers.begin(), mesh_readers.end() );
	readers.insert( readers.end(), image_readers.begin(), image_readers.end() );
	readers.insert( readers.end(), point_metric_readers.begin(), point_metric_readers.end() );

	file_type_filter = "Image/Mesh/PointMetrics (";
	for(unsigned i=0; i<readers.size(); ++i)
	{
		QString suffix = readers[i]->getFileSuffix();
		if(!suffix.isEmpty())
		file_type_filter.append("*."+suffix+" ");
	}
	while(file_type_filter.endsWith( ' ' ))
		file_type_filter.chop(1);
	file_type_filter.append(")");

	return file_type_filter;
}

void ImportWidget::generateParentCandidates()
{
	for(unsigned i=0; i<mNotImportedData.size(); ++i)
	{
		if(!mNotImportedData[i])
		{
			CX_LOG_WARNING() << "ImportWidget::generateParentCandidates(): No data";
			continue;
		}
		if(mNotImportedData[i]->getType() != PointMetric::getTypeName())
			mParentCandidates.push_back(mNotImportedData[i]);
	}
	std::map<QString, DataPtr> loadedData = mVisServices->patient()->getDatas();
	std::map<QString, DataPtr>::iterator it = loadedData.begin();
	for(; it!=loadedData.end(); ++it)
	{
		mParentCandidates.push_back(it->second);
	}
	emit parentCandidatesUpdated();
}


}
