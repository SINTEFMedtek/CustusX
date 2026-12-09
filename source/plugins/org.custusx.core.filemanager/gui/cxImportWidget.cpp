/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxImportWidget.h"
#include <QEventLoop>
#include "cxBackgroundTasks.h"

#include <set>
#include <QDir>
#include <QKeyEvent>
#include <QGuiApplication>
#include <QScreen>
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


SimpleImportDataDialog::SimpleImportDataDialog(ImportDataTypeWidget* widget, QWidget* parent, ImportProfile profile) :
	QDialog(parent),
	mImportDataTypeWidget(widget),
	mProfile(profile)
{
	this->setAttribute(Qt::WA_DeleteOnClose);

	this->setWindowTitle("Select data for import: Mark the correct type in the data lines");
	QVBoxLayout* layout = new QVBoxLayout(this);

	mSimpleTableWidget = mImportDataTypeWidget->getSimpleTableWidget(mProfile.getRoleNames());
	mPatientLabel = new QLabel(this);
	mPatientLabel->hide();
	mSelectionLabel = new QLabel(this);
	mSelectionLabel->setWordWrap(true);
	mProgressLabel = new QLabel(this);
	mProgressBar = new QProgressBar(this);
	mProgressLabel->hide();
	mProgressBar->hide();
	layout->addWidget(mPatientLabel);
	layout->addWidget(mProgressLabel);
	layout->addWidget(mProgressBar);
	layout->addWidget(mSelectionLabel);

	connect(mSimpleTableWidget, &QTableWidget::cellChanged, this, &SimpleImportDataDialog::cellChangedSlot);
	mSimpleTableWidget->horizontalHeader()->setSectionsClickable(true);
	connect(mSimpleTableWidget->horizontalHeader(), &QHeaderView::sectionClicked, this, &SimpleImportDataDialog::sortByColumn);

	mPreview = new ImportPreviewWidget(this);
	mPreview->setToolTip("The clicked series. Change slice with the slider, the mouse wheel or the left and right arrow keys");
	mSimpleTableWidget->installEventFilter(this);
	connect(mPreview, &ImportPreviewWidget::sliceChangedByUser, mSimpleTableWidget, [this]() { mSimpleTableWidget->setFocus(); });
	QSplitter* splitter = new QSplitter(Qt::Vertical, this);
	splitter->setChildrenCollapsible(false);
	splitter->addWidget(mSimpleTableWidget);
	splitter->addWidget(mPreview);
	layout->addWidget(splitter, 1);
	int visibleRows = 6;
	int tableHeight = mSimpleTableWidget->horizontalHeader()->sizeHint().height() + visibleRows*mSimpleTableWidget->verticalHeader()->defaultSectionSize() + 2*mSimpleTableWidget->frameWidth();
	int previewHeight = 500;
	splitter->setSizes(QList<int>() << tableHeight << previewHeight);
	splitter->setStretchFactor(0, 0);
	splitter->setStretchFactor(1, 1);
	this->resizeToScreen(tableHeight + previewHeight);
	connect(mSimpleTableWidget, &QTableWidget::currentCellChanged, this, [=](int row) { this->showPreview(row); });
	this->checkSuggestedTypes();
	this->updateSelectionText();
	mSimpleTableWidget->setCurrentCell(0, 0);

	QPushButton* importButton = new QPushButton("Import", this);
	QPushButton* cancelButton = new QPushButton("Cancel", this);
	mImportButton = importButton;
	QHBoxLayout* buttonLayout = new QHBoxLayout();
	buttonLayout->addWidget(cancelButton);
	buttonLayout->addWidget(importButton);
	layout->addLayout(buttonLayout);

	connect(importButton, &QPushButton::clicked, this, &SimpleImportDataDialog::importClicked);
	connect(cancelButton, &QPushButton::clicked, this, &SimpleImportDataDialog::cancelClicked);
	importButton->setAutoDefault(false);
	cancelButton->setAutoDefault(false);
	mSimpleTableWidget->setFocus();
}

void SimpleImportDataDialog::resizeToScreen(int contentHeight)
{
	QSize size = this->sizeHint();
	size.setHeight(std::max(size.height(), contentHeight + 100));
	QScreen* screen = QGuiApplication::primaryScreen();
	if (screen)
	{
		QRect available = screen->availableGeometry();
		size.setHeight(std::min(size.height(), int(available.height() * 0.9)));
		size.setWidth(std::min(size.width(), available.width()));
	}
	this->resize(size);
}

void SimpleImportDataDialog::cellChangedSlot(int row, int column)
{
	int role = this->getRole(column);
	mUserMarked = mUserMarked || ((role >= 0) && !mSettingMarks);
	QTableWidgetItem* item = mSimpleTableWidget->item(row, column);
	if ((role >= 0) && item && (item->checkState() == Qt::Checked))
	{
		for (int other = 0; other < int(mProfile.getRoles().size()); ++other)
		{
			QTableWidgetItem* otherItem = mSimpleTableWidget->item(row, mImportDataTypeWidget->getSimpleTableRoleColumn(other));
			if ((other != role) && otherItem)
			{
				otherItem->setCheckState(Qt::Unchecked);
			}
		}
	}
	this->updateSelectionText();
}

int SimpleImportDataDialog::getRole(int column) const
{
	int retval = -1;
	for (int role = 0; role < int(mProfile.getRoles().size()); ++role)
	{
		retval = (mImportDataTypeWidget->getSimpleTableRoleColumn(role) == column) ? role : retval;
	}
	return retval;
}

void SimpleImportDataDialog::startLoading()
{
	mLoading = true;
	mImportButton->setEnabled(false);
	mImportButton->setToolTip("Wait until all DICOM series are read");
	mProgressLabel->setText("Reading DICOM files...");
	mProgressLabel->show();
	mProgressBar->setRange(0, 0);
	mProgressBar->show();
}

void SimpleImportDataDialog::showProgress(QString text, int value, int maximum)
{
	mProgressLabel->setText(text);
	mProgressBar->setRange(0, maximum);
	mProgressBar->setValue(value);
}

void SimpleImportDataDialog::addNewRows()
{
	bool wasEmpty = (mSimpleTableWidget->rowCount() == 0);
	mSettingMarks = true;
	for (int i = mSimpleTableWidget->rowCount(); i < mImportDataTypeWidget->getRowDataCount(); ++i)
	{
		mImportDataTypeWidget->addSimpleTableRow(mSimpleTableWidget, i);
	}
	mSettingMarks = false;
	this->sort();
	if (wasEmpty && (mSimpleTableWidget->rowCount() > 0))
	{
		mSimpleTableWidget->setCurrentCell(0, 0);
	}
	this->updateSelectionText();
}

void SimpleImportDataDialog::finishLoading()
{
	mLoading = false;
	mProgressLabel->hide();
	mProgressBar->hide();
	mImportButton->setEnabled(true);
	mImportButton->setToolTip("");
	this->addNewRows();
	if (!mUserMarked)
	{
		this->checkSuggestedTypes();
	}
	this->updateSelectionText();
}

bool SimpleImportDataDialog::isLoading() const
{
	return mLoading;
}

void SimpleImportDataDialog::setPatientText(QString text)
{
	mPatientLabel->setText(text);
	mPatientLabel->setVisible(!text.isEmpty());
}

void SimpleImportDataDialog::updateSelectionText()
{
	QStringList parts;
	std::vector<ImportRole> roles = mProfile.getRoles();
	for (int role = 0; role < int(roles.size()); ++role)
	{
		parts << this->getMarkedText(roles[role].name, mImportDataTypeWidget->getSimpleTableRoleColumn(role));
	}
	mSelectionLabel->setText("<b>Marked for import:</b> " + parts.join(" &nbsp; "));
}

QString SimpleImportDataDialog::getMarkedText(QString type, int column) const
{
	QStringList names;
	for (int row = 0; row < mSimpleTableWidget->rowCount(); ++row)
	{
		QTableWidgetItem* item = mSimpleTableWidget->item(row, column);
		QTableWidgetItem* name = mSimpleTableWidget->item(row, 1);
		if (item && name && (item->checkState() == Qt::Checked))
		{
			names << name->text().toHtmlEscaped();
		}
	}
	QString marked = names.isEmpty() ? QString("<i>none</i>") : names.join(", ");
	QString warning = (names.size() > 1) ? QString(" <span style='color:#d07000'>(more than one)</span>") : QString();
	return QString("%1: %2%3").arg(type, marked, warning);
}

void SimpleImportDataDialog::checkSuggestedTypes()
{
	mSettingMarks = true;
	std::vector<int> choice = mProfile.choose(ImportSeriesSelection::createInfos(mImportDataTypeWidget->getRowDatas()));
	for (int role = 0; role < int(choice.size()); ++role)
	{
		this->mark(choice[role], mImportDataTypeWidget->getSimpleTableRoleColumn(role));
	}
	mSettingMarks = false;
}

bool SimpleImportDataDialog::eventFilter(QObject* watched, QEvent* event)
{
	bool retval = false;
	if ((watched == mSimpleTableWidget) && (event->type() == QEvent::KeyPress))
	{
		int step = ImportPreview::getSliceStep(static_cast<QKeyEvent*>(event)->key());
		if (step != 0)
		{
			mPreview->stepSlice(step);
			retval = true;
		}
	}
	return retval || QDialog::eventFilter(watched, event);
}

void SimpleImportDataDialog::mark(int rowDataIndex, int column)
{
	int row = mImportDataTypeWidget->findSimpleTableRow(mSimpleTableWidget, rowDataIndex);
	if (row >= 0)
	{
		mSimpleTableWidget->item(row, column)->setCheckState(Qt::Checked);
	}
}

void SimpleImportDataDialog::showPreview(int row)
{
	mPreview->setData(mImportDataTypeWidget->getRowData(mImportDataTypeWidget->getSimpleTableDataIndex(mSimpleTableWidget, row)));
}

void SimpleImportDataDialog::sortByColumn(int column)
{
	mSortOrder = ((column == mSortColumn) && (mSortOrder == Qt::AscendingOrder)) ? Qt::DescendingOrder : Qt::AscendingOrder;
	mSortColumn = column;
	this->sort();
}

void SimpleImportDataDialog::sort()
{
	if (mSortColumn >= 0)
	{
		mSimpleTableWidget->sortItems(mSortColumn, mSortOrder);
		mSimpleTableWidget->horizontalHeader()->setSortIndicatorShown(true);
		mSimpleTableWidget->horizontalHeader()->setSortIndicator(mSortColumn, mSortOrder);
	}
}

bool SimpleImportDataDialog::hasUserMarks() const
{
	return mUserMarked;
}

std::vector<DataPtr> SimpleImportDataDialog::getSelectedData()
{
	std::vector<DataPtr> retval;
	for (int row = 0; row < mSimpleTableWidget->rowCount(); ++row)
	{
		DataPtr data = mImportDataTypeWidget->getRowData(mImportDataTypeWidget->getSimpleTableDataIndex(mSimpleTableWidget, row));
		if(data && this->isSelectedAndSetType(data, row))
		{
			retval.push_back(data);
		}
	}
	return retval;
}

bool SimpleImportDataDialog::isSelectedAndSetType(DataPtr data, int row)
{
	ImagePtr image = std::dynamic_pointer_cast<Image>(data);
	std::vector<ImportRole> roles = mProfile.getRoles();
	int marked = -1;
	for (int role = int(roles.size()) - 1; role >= 0; --role)
	{
		QTableWidgetItem* item = mSimpleTableWidget->item(row, mImportDataTypeWidget->getSimpleTableRoleColumn(role));
		marked = (item && (item->checkState() == Qt::Checked)) ? role : marked;
	}
	if (image && (marked >= 0))
	{
		image->setModality(roles[marked].modality);
		if (roles[marked].subtype != istUNKNOWN)
		{
			image->setImageType(roles[marked].subtype);
		}
	}
	return image && (marked >= 0);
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
	this->reject();
}

void SimpleImportDataDialog::reject()
{
	mImportDataTypeWidget->setData(std::vector<DataPtr>());
	QDialog::reject();
}

ImportWidget::ImportWidget(cx::FileManagerServicePtr filemanager, cx::VisServicesPtr services) :
	BaseWidget(NULL, "import_widget", "Import"),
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
	mCancelButton = cancelButton;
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
	mTopLayout->addWidget(this->createFileListSplitter(), 1);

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
	QAction* liverFolderAction = new QAction("LiverImportFromFolder", this);
	QAction* liverUSBAction = new QAction("LiverImportFromUSB", this);
	this->addAction(liverFolderAction);
	this->addAction(liverUSBAction);
	connect(liverFolderAction, &QAction::triggered, this, [=](){this->addLiverFiles(false, false);});
	connect(liverUSBAction, &QAction::triggered, this, [=](){this->addLiverFiles(true, false);});
	QAction* liverAutoFolderAction = new QAction("LiverAutoImportFromFolder", this);
	QAction* liverAutoUSBAction = new QAction("LiverAutoImportFromUSB", this);
	this->addAction(liverAutoFolderAction);
	this->addAction(liverAutoUSBAction);
	connect(liverAutoFolderAction, &QAction::triggered, this, [=](){this->addLiverFiles(false, true);});
	connect(liverAutoUSBAction, &QAction::triggered, this, [=](){this->addLiverFiles(true, true);});

	QAction* importButtonClickedAction = new QAction("ImportButtonClickedAction", this);
	this->addAction(importButtonClickedAction);
	connect(importButtonClickedAction, &QAction::triggered, this, &ImportWidget::importButtonClicked);
}

int ImportWidget::insertDataIntoTable(QString fullfilename, std::vector<DataPtr> data)
{
	int newRowIndex = mTableWidget->rowCount();
	mTableWidget->setRowCount(newRowIndex+1);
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

void ImportWidget::addFilesForImportWithDialogTriggerend(IMAGE_MODALITY modalitySuggestion, IMAGE_SUBTYPE subtype, bool fromUSB, ImportProfile profile)
{
	QStringList filenames = this->selectFiles(fromUSB);

	if(this->areAllDicom(filenames))
	{
		this->readDicomWithDialog(filenames, modalitySuggestion, subtype, profile);
	}
	else if(!filenames.empty())
	{
		bool dicomInBackground = false;
		bool oneList = true;
		ImportDataTypeWidget* widget = this->addFiles(filenames, modalitySuggestion, subtype, fromUSB, dicomInBackground, oneList);
		if(widget && widget->getDatas().size() > 0)
		{
			if(!this->tryAutoAssignModalitiesForCT(widget))
			{
				SimpleImportDataDialog* dialog = new SimpleImportDataDialog(widget, this, profile);
				dialog->setPatientText(this->getPatientCtPetText());
				dialog->exec();
			}
		}
	}
}

QStringList ImportWidget::selectFiles(bool fromUSB)
{
	QStringList retval;
	if (!this->isReadingDicom())
	{
		retval = fromUSB ? this->getUSBPathsOrWarn() : this->openFileBrowserForSelectingFiles();
	}
	return retval;
}

bool ImportWidget::areAllDicom(QStringList filenames) const
{
	bool retval = !filenames.empty();
	for(const QString& filename : filenames)
	{
		retval = retval && (mFileManager->getFileReaderName(filename) == "DICOMReader");
	}
	return retval;
}

void ImportWidget::readDicomWithDialog(QStringList folders, IMAGE_MODALITY modalitySuggestion, IMAGE_SUBTYPE subtype, ImportProfile profile)
{
	if (!this->isReadingDicom())
	{
		this->startDicomWithDialog(folders, modalitySuggestion, subtype, profile);
	}
}

void ImportWidget::startDicomWithDialog(QStringList folders, IMAGE_MODALITY modalitySuggestion, IMAGE_SUBTYPE subtype, ImportProfile profile)
{
	QStringList names;
	for(const QString& folder : folders)
	{
		names << QFileInfo(QDir::cleanPath(folder)).fileName();
	}
	ImportDataTypeWidget* widget = this->addImportList(names.join(", "), std::vector<DataPtr>(), modalitySuggestion, subtype);
	widget->setShowSources(folders.size() > 1);
	mOneListWidget = widget;
	mPendingDicomFolders = folders;

	SimpleImportDataDialog* dialog = new SimpleImportDataDialog(widget, this, profile);
	dialog->setPatientText(this->getPatientCtPetText());
	connect(this, &ImportWidget::loadingProgress, dialog, &SimpleImportDataDialog::showProgress);
	connect(this, &ImportWidget::loadingFinished, dialog, [this, dialog, widget]()
	{
		if (dialog->isVisible() && !dialog->hasUserMarks() && this->tryAutoAssignModalitiesForCT(widget))
		{
			dialog->accept();
		}
	});
	connect(this, &ImportWidget::loadingFinished, dialog, &SimpleImportDataDialog::finishLoading);
	connect(widget, &ImportDataTypeWidget::dataAdded, dialog, &SimpleImportDataDialog::addNewRows);
	connect(dialog, &QDialog::rejected, this, [this]()
	{
		mCancelLoading = true;
		mPendingDicomFolders.clear();
	});
	dialog->startLoading();
	QTimer::singleShot(0, this, [this]()
	{
		if (mPendingDicomFolders.isEmpty())
		{
			mOneListWidget = NULL;
		}
		else
		{
			this->startNextDicomFolder(false);
		}
	});
	QPointer<ImportDataTypeWidget> list(widget);
	if (dialog->exec() == QDialog::Rejected)
	{
		this->stopDicomWithDialog(list);
	}
}

void ImportWidget::stopDicomWithDialog(QPointer<ImportDataTypeWidget> list)
{
	QPointer<ImportWidget> self(this);
	if (this->isLoading())
	{
		QEventLoop loop;
		connect(this, &ImportWidget::loadingFinished, &loop, &QEventLoop::quit);
		loop.exec();
	}
	if (self && list)
	{
		this->removeImportList(mStackedWidget->indexOf(list));
	}
}

void ImportWidget::addLiverFiles(bool fromUSB, bool importWhenRead)
{
	QStringList filenames = this->selectFiles(fromUSB);

	if(this->areAllDicom(filenames))
	{
		this->readLiverFolders(filenames, importWhenRead);
	}
	else if(!filenames.empty())
	{
		bool dicomInBackground = false;
		bool oneList = true;
		ImportDataTypeWidget* widget = this->addFiles(filenames, imUNKNOWN, istUNKNOWN, fromUSB, dicomInBackground, oneList);
		if (widget)
		{
			widget->setLiverRecommendations(true);
		}
		if (widget && importWhenRead)
		{
			this->importButtonClicked();
		}
	}
}

void ImportWidget::readLiverFolders(QStringList folders, bool importWhenRead)
{
	if (!this->isReadingDicom())
	{
		this->startLiverFolders(folders, importWhenRead);
	}
}

void ImportWidget::startLiverFolders(QStringList folders, bool importWhenRead)
{
	mImportWhenRead = importWhenRead;
	QStringList names;
	for(const QString& folder : folders)
	{
		names << QFileInfo(QDir::cleanPath(folder)).fileName();
	}
	ImportDataTypeWidget* widget = this->addImportList(names.join(", "), std::vector<DataPtr>(), imUNKNOWN, istUNKNOWN);
	widget->setShowSources(folders.size() > 1);
	widget->setLiverRecommendations(true);
	mOneListWidget = widget;
	mPendingDicomFolders = folders;
	this->startNextDicomFolder(false);
}

QString ImportWidget::getPatientCtPetText() const
{
	PatientModelServicePtr patient = mVisServices->patient();
	QStringList existing;
	if (patient->getImage(imCT, istTHORAX_CT))
	{
		existing << "thorax CT";
	}
	if (patient->getImage(imPET, istPET))
	{
		existing << "PET";
	}
	if (patient->getImage(imCT, istPET_CT))
	{
		existing << "PET CT";
	}
	return existing.isEmpty() ? QString() : QString("The patient already has: %1").arg(existing.join(", "));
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
	allImages = allImages && ImportWidget::isUnambiguousCtPet(datas);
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

bool ImportWidget::isUnambiguousCtPet(const std::vector<DataPtr>& datas)
{
	int cts = 0;
	int pets = 0;
	int others = 0;
	for (const DataPtr& data : datas)
	{
		ImagePtr image = std::dynamic_pointer_cast<Image>(data);
		vtkImageDataPtr volume = image ? image->getBaseVtkImageData() : vtkImageDataPtr();
		bool isVolume = volume && (volume->GetDimensions()[2] >= ImportSeriesSelection::mMinimumSlices);
		cts += (isVolume && (image->getModality() == imCT)) ? 1 : 0;
		pets += (image && (image->getModality() == imPET)) ? 1 : 0;
		others += (image && (image->getModality() != imCT) && (image->getModality() != imPET)) ? 1 : 0;
	}
	bool oneCt = (cts == 1) && (pets == 0);
	bool petExam = (cts == 2) && (pets == 1);
	return (others == 0) && (oneCt || petExam);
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

ImportDataTypeWidget* ImportWidget::addMoreFilesButtonClicked(IMAGE_MODALITY modalitySuggestion, IMAGE_SUBTYPE subtype, bool fromUSB, bool dicomInBackground, bool oneList)
{
	QStringList filenames = this->selectFiles(fromUSB);

	ImportDataTypeWidget *widget = NULL;
	if(!filenames.empty())
	{
		widget = this->addFiles(filenames, modalitySuggestion, subtype, fromUSB, dicomInBackground, oneList);
	}
	return widget;
}

ImportDataTypeWidget* ImportWidget::addFiles(QStringList filenames, IMAGE_MODALITY modalitySuggestion, IMAGE_SUBTYPE subtype, bool fromUSB, bool dicomInBackground, bool oneList)
{
	bool addedDICOM = false;
	QStringList readFiles;
	std::vector<std::vector<DataPtr> > readData;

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
			if(addedDICOM && !oneList)
			{
				CX_LOG_WARNING() << "Several DICOM files or folders were selected. Each is read separately, so a series may be listed more than once.";
			}
			addedDICOM = true;
		}

		mFileNames.push_back(filename);

		std::vector<DataPtr> newData = mFileManager->read(filename);
		if(newData.size() > 0)
		{
			readFiles << filename;
			readData.push_back(newData);
		}
	}

	ImportDataTypeWidget *widget = NULL;
	if(oneList && (readFiles.size() > 1))
	{
		QStringList names;
		std::vector<DataPtr> allData;
		std::map<QString, QString> sources;
		for(int i = 0; i < readFiles.size(); ++i)
		{
			QString name = QFileInfo(QDir::cleanPath(readFiles[i])).fileName();
			names << name;
			allData.insert(allData.end(), readData[i].begin(), readData[i].end());
			for(const DataPtr& data : readData[i])
			{
				sources[data->getUid()] = name;
			}
		}
		widget = this->addImportList(names.join(", "), allData, modalitySuggestion, subtype);
		widget->setSources(sources);
	}
	else
	{
		for(int i = 0; i < readFiles.size(); ++i)
		{
			widget = this->addImportList(readFiles[i], readData[i], modalitySuggestion, subtype);
		}
	}

	if(ImportWidget::shouldWarnNoDICOMFound(fromUSB, addedDICOM))
		QMessageBox::information(this, "DICOM not found", "No DICOM data was found");

	this->generateParentCandidates();
	if (!mPendingDicomFolders.empty() && !mDicomLoader)
	{
		this->startNextDicomFolder(true);
	}
	return widget;
}

ImportDataTypeWidget* ImportWidget::addImportList(QString filename, std::vector<DataPtr> data, IMAGE_MODALITY modalitySuggestion, IMAGE_SUBTYPE subtype)
{
	int index = this->insertDataIntoTable(filename, data);
	ImportDataTypeWidget* retval = new ImportDataTypeWidget(this, mVisServices, data, mParentCandidates, filename, modalitySuggestion, subtype);
	mStackedWidget->insertWidget(index, retval);
	this->showRow(index);
	mNotImportedData.insert(mNotImportedData.end(), data.begin(), data.end());
	return retval;
}

void ImportWidget::startNextDicomFolder(bool show)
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
		mLoadingSource = QFileInfo(QDir::cleanPath(folder)).fileName();
		if (mOneListWidget)
		{
			mLoadingWidget = mOneListWidget;
		}
		else
		{
			this->createLoadingWidget(folder, show);
		}
		this->setStatus(mLoadingWidget, QString("reading 0/%1").arg(mSeriesTotal));
	}
	QTimer::singleShot(0, this, &ImportWidget::readNextSeries);
}

void ImportWidget::createLoadingWidget(QString folder, bool show)
{
	std::vector<DataPtr> noData;
	mLoadingWidget = new ImportDataTypeWidget(this, mVisServices, noData, mParentCandidates, folder);
	int index = this->insertDataIntoTable(folder, noData);
	mStackedWidget->insertWidget(index, mLoadingWidget);
	if (show)
	{
		this->showRow(index);
	}
}

void ImportWidget::readNextSeries()
{
	if (mDicomLoader && mLoadingWidget && !mPendingSeries.empty() && !mCancelLoading)
	{
		ImagePtr image = mDicomLoader->readSeries(mPendingSeries.takeFirst(), []() { qApp->processEvents(); });
		if (image && mLoadingWidget && !mCancelLoading)
		{
			mLoadingWidget->setSource(image->getUid(), mLoadingSource);
			mLoadingWidget->addData(image);
			mNotImportedData.push_back(image);
		}
		int read = mSeriesTotal - mPendingSeries.size();
		this->setStatus(mLoadingWidget, QString("reading %1/%2").arg(read).arg(mSeriesTotal));
		QString text = (read < mSeriesTotal) ? QString("Reading DICOM series %1 of %2...").arg(read + 1).arg(mSeriesTotal) : QString("Read %1 DICOM series").arg(mSeriesTotal);
		this->showProgress(text, read, mSeriesTotal);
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
	bool stopped = mCancelLoading && !mPendingSeries.isEmpty();
	this->setStatus(mLoadingWidget, stopped ? "stopped" : (hasData ? "ok" : "no images"));
	mPendingSeries.clear();
	mLoadingWidget = NULL;
	if (mCancelLoading)
	{
		mPendingDicomFolders.clear();
	}
	if (mPendingDicomFolders.empty())
	{
		mOneListWidget = NULL;
		this->setLoading(false);
		this->generateParentCandidates();
		emit loadingFinished();
		bool onlyThisList = (this->getImportListCount() == 1);
		bool importNow = mImportWhenRead && !mCancelLoading && onlyThisList;
		if (mImportWhenRead && !onlyThisList)
		{
			report("The import list has other data too, so press Import to import all of it");
		}
		mImportWhenRead = false;
		if (importNow)
		{
			QTimer::singleShot(0, this, &ImportWidget::importButtonClicked);
		}
	}
	else
	{
		this->startNextDicomFolder(false);
	}
}

bool ImportWidget::showProgress(QString text, int value, int maximum)
{
	mProgressLabel->setText(text);
	mProgressBar->setMaximum(maximum);
	mProgressBar->setValue(value);
	mProgressLabel->show();
	mProgressBar->show();
	emit loadingProgress(text, value, maximum);
	qApp->processEvents();
	return !mCancelLoading;
}

void ImportWidget::setLoading(bool loading)
{
	if (loading && !mReadingTask)
	{
		mReadingTask = std::make_shared<BackgroundTask>("Reading DICOM");
	}
	else if (!loading)
	{
		mReadingTask.reset();
	}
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
	mCancelButton->setToolTip(loading ? "Stop reading. The series already read are kept" : "Remove all files from the import list");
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

QStringList ImportWidget::getUSBPathsOrWarn()
{
	QStringList retval = this->getUSBPaths();
	if (retval.isEmpty())
	{
		CX_LOG_WARNING("No USB storage found");
		QMessageBox::information(this, "USB not found", "Found no USB storage device connected to the computer");
	}
	return retval;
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
		std::map<QString, DataPtr> before = mVisServices->patient()->getDatas();
		this->setImportHierarchy();
		emit readyToImport();
		this->clearInvalidParents(before);
		emit finishedImporting();

		mVisServices->session()->save();//AutoSave
	}
}

bool ImportWidget::isLoading() const
{
	return bool(mDicomLoader);
}

int ImportWidget::getImportListCount() const
{
	return mStackedWidget->count();
}

QList<QWidget*> ImportWidget::getImportLists() const
{
	QList<QWidget*> retval;
	for (int i = 0; i < mStackedWidget->count(); ++i)
	{
		retval << mStackedWidget->widget(i);
	}
	return retval;
}

bool ImportWidget::isReadingDicom() const
{
	bool retval = this->isLoading();
	if (retval)
	{
		reportWarning("Wait until the DICOM series are read, or press Cancel");
	}
	return retval;
}

void ImportWidget::cancelButtonClicked()
{
	if (this->isLoading())
	{
		mCancelLoading = true;
		mPendingDicomFolders.clear();
		report("Reading of DICOM series stopped. The series already read can be imported");
	}
	else
	{
		this->clearData();
		emit finishedImporting();
	}
}

QSplitter* ImportWidget::createFileListSplitter()
{
	QSplitter* retval = new QSplitter(Qt::Vertical);
	retval->setChildrenCollapsible(false);
	retval->addWidget(mTableWidget);
	retval->addWidget(mStackedWidget);
	retval->setStretchFactor(0, 0);
	retval->setStretchFactor(1, 1);
	int rowHeight = mTableWidget->verticalHeader()->defaultSectionSize();
	int headerHeight = mTableWidget->horizontalHeader()->sizeHint().height();
	int frame = 2*mTableWidget->frameWidth();
	mTableWidget->setMinimumHeight(headerHeight + rowHeight + frame);
	retval->setSizes(QList<int>() << (headerHeight + 3*rowHeight + frame) << 1000);
	return retval;
}

void ImportWidget::setImportHierarchy()
{
	std::vector<ImportDataTypeWidget*> widgets;
	std::vector<DataPtr> selected;
	for (int i = 0; i < mStackedWidget->count(); ++i)
	{
		ImportDataTypeWidget* widget = qobject_cast<ImportDataTypeWidget*>(mStackedWidget->widget(i));
		if (widget && !widget->isParentChosenByUser())
		{
			widgets.push_back(widget);
			std::vector<DataPtr> datas = widget->getDataSelectedForImport();
			selected.insert(selected.end(), datas.begin(), datas.end());
		}
	}
	for (ImportDataTypeWidget* widget : widgets)
	{
		widget->setImportHierarchy(selected);
	}
}

void ImportWidget::clearInvalidParents(const std::map<QString, DataPtr>& before)
{
	std::map<QString, DataPtr> all = mVisServices->patient()->getDatas();
	std::map<QString, QString> parents;
	std::vector<QString> imported;
	for (std::map<QString, DataPtr>::iterator iter = all.begin(); iter != all.end(); ++iter)
	{
		parents[iter->first] = iter->second->getParentSpace();
		std::map<QString, DataPtr>::const_iterator previous = before.find(iter->first);
		if ((previous == before.end()) || (previous->second != iter->second))
		{
			imported.push_back(iter->first);
		}
	}
	for (const QString& uid : findParentsToClear(parents, imported))
	{
		reportWarning(QString("Import: %1 is not placed under %2, as that data is not imported or would become its own child").arg(all[uid]->getName(), parents[uid]));
		all[uid]->get_rMd_History()->setParentSpace("");
	}
}

std::vector<QString> ImportWidget::findParentsToClear(std::map<QString, QString> parents, const std::vector<QString>& imported)
{
	std::vector<QString> retval;
	for (const QString& uid : imported)
	{
		QString parent = parents[uid];
		bool clear = !parent.isEmpty() && !parents.count(parent);
		std::set<QString> visited;
		visited.insert(uid);
		while (!clear && !parent.isEmpty() && parents.count(parent) && !visited.count(parent))
		{
			visited.insert(parent);
			parent = parents[parent];
		}
		clear = clear || (parent == uid);
		if (clear)
		{
			parents[uid] = "";
			retval.push_back(uid);
		}
	}
	return retval;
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
	this->removeImportList(ImportDataTypeWidget::findRowIndexContainingButton(button, mTableWidget));
}

void ImportWidget::removeImportList(int rowindex)
{
	if((rowindex >= 0) && (rowindex < mStackedWidget->count()))
	{
		int filenamecolumn = 2;
		mFileNames.removeAll(mTableWidget->item(rowindex, filenamecolumn)->data(Qt::ToolTipRole).toString());
		QWidget *widgetToRemove = mStackedWidget->widget(rowindex);
		if (widgetToRemove == mLoadingWidget)
		{
			mLoadingWidget = NULL;
		}
		disconnect(this, nullptr, widgetToRemove, nullptr);
		mStackedWidget->removeWidget(widgetToRemove);
		widgetToRemove->deleteLater();
		mTableWidget->removeRow(rowindex);
		this->tableItemSelected(mTableWidget->currentRow(), 0, 0, 0);
		emit importListRemoved();
	}
}

void ImportWidget::tableItemSelected(int currentRow, int currentColumn, int previousRow, int previousColumn)
{
	if((currentRow >= 0) && (currentRow < mStackedWidget->count()))
	{
		mStackedWidget->setCurrentIndex(currentRow);
	}
}

void ImportWidget::showRow(int row)
{
	mTableWidget->setCurrentCell(row, 2);
	this->tableItemSelected(row, 2, -1, -1);
	ImportDataTypeWidget* widget = qobject_cast<ImportDataTypeWidget*>(mStackedWidget->widget(row));
	if (widget)
	{
		widget->focusTable();
	}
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
		{
			retval << importFiles[i];//Insert all files
		}
		else
		{
			allDirs << importFiles[i];
		}
	}

	QStringList removeDirs;
	for(int i = 0; i < importFiles.size(); ++i)
	{
		for(int j = 0; j < allDirs.size(); ++j)
		{
			QString dir = QDir::cleanPath(allDirs[j]);
			if(QDir::cleanPath(importFiles[i]).startsWith(dir.endsWith("/") ? dir : dir + "/") && (QDir::cleanPath(importFiles[i]) != dir))
			{
				removeDirs << allDirs[j];
			}
		}
	}
	for(int i = 0; i < allDirs.size(); ++i)
	{
		bool addDir = true;
		for(int j  = 0; j < removeDirs.size(); ++j)
		{
			if(allDirs[i] == removeDirs[j])
			{
				addDir = false;
			}
		}
		if(addDir)
		{
			retval << allDirs[i];
		}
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
