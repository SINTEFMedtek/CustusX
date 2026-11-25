/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#ifndef CXIMPORTWIDGET_H
#define CXIMPORTWIDGET_H

#include <QDialog>
#include "cxBaseWidget.h"
#include "cxFileManagerService.h"
#include "org_custusx_core_filemanager_Export.h"

class QTableWidget;
class QStackedWidget;
class QPushButton;
class QProgressDialog;
class QUrl;
class QProgressBar;
class QLabel;
#include <QPointer>
#include <memory>

namespace cx
{
class ImportDataTypeWidget;
class DICOMReader;

class org_custusx_core_filemanager_EXPORT SimpleImportDataDialog : public QDialog
{
	Q_OBJECT
public:
	SimpleImportDataDialog(ImportDataTypeWidget *widget, QWidget* parent=NULL);
	virtual ~SimpleImportDataDialog(){};
private slots:
	void importClicked();
	void cancelClicked();
	void cellChangedSlot(int row, int column);
private:
	ImportDataTypeWidget* mImportDataTypeWidget;
	QTableWidget* mSimpleTableWidget;
	QLabel* mPreview;

	std::vector<DataPtr> getSelectedData();
	void checkSuggestedTypes();
	void showPreview(int row);
	bool isSelectedAndSetType(DataPtr data, int row);
};

class org_custusx_core_filemanager_EXPORT ImportWidget  : public BaseWidget
{
	Q_OBJECT

public:
	ImportWidget(FileManagerServicePtr filemanager, VisServicesPtr services);

	// Pure/stateless - public so it can be unit tested directly.
	static bool shouldWarnNoDICOMFound(bool fromUSB, bool addedDICOM);
	static QList<QUrl> addSidebarPaths(QList<QUrl> urls, QStringList paths); ///< Appends the paths not already in urls

signals:
	void readyToImport();
	void finishedImporting();
	void parentCandidatesUpdated();

private slots:
	void addFilesForImportWithDialogTriggerend(IMAGE_MODALITY modalitySuggestion = imUNKNOWN, IMAGE_SUBTYPE subtype = istUNKNOWN, bool fromUSB = false);
	void importButtonClicked();
	void cancelButtonClicked();
	ImportDataTypeWidget *addMoreFilesButtonClicked(IMAGE_MODALITY modalitySuggestion = imUNKNOWN, IMAGE_SUBTYPE subtype = istUNKNOWN, bool fromUSB = false, bool dicomInBackground = false);
	void readNextSeries();
	void removeWidget(QWidget *widget);
	void removeRowFromTableAndRemoveFilenameFromImportList();

	void tableItemSelected(int currentRow, int currentColumn, int previousRow, int previousColumn);
	void cleanUpAfterImport();

private:
	QStringList openFileBrowserForSelectingFiles();
	QString generateFileTypeFilter() const;

	bool tryAutoAssignModalitiesForCT(ImportDataTypeWidget* widget);
	void setImageType(DataPtr data, IMAGE_MODALITY modality, IMAGE_SUBTYPE subtype, std::vector<DataPtr>& chosen);
	QString generateUid(QString filename) const;
	void generateParentCandidates();
	int insertDataIntoTable(QString filename, std::vector<DataPtr> data);
	void clearData();
	QStringList removeDirIfSubdirIsIncluded(QStringList importFiles);
	void showProgressDialog(QProgressDialog &progress);
	QStringList getUSBPaths();
	void startNextDicomFolder();
	void finishDicomFolder();
	void setLoading(bool loading);
	void setStatus(QWidget* widget, QString status);
	bool showProgress(QString text, int value, int maximum); ///< Returns false if canceled
	bool isReadingDicom() const; ///< Warns if true

	QTableWidget* mTableWidget;
	QStringList mTableHeader;
	int mSelectedIndexInTable;

	QStackedWidget *mStackedWidget;

	QStringList mFileNames;
	std::vector<DataPtr> mParentCandidates;
	std::vector<DataPtr> mNotImportedData;

	FileManagerServicePtr mFileManager;
	VisServicesPtr mVisServices;

	QVBoxLayout * mTopLayout;
	QPushButton* mImportButton;
	QPushButton* mAddMoreFilesButton;
	QProgressBar* mProgressBar;
	QLabel* mProgressLabel;

	std::shared_ptr<DICOMReader> mDicomLoader;
	QStringList mPendingDicomFolders;
	QStringList mPendingSeries;
	QPointer<ImportDataTypeWidget> mLoadingWidget;
	int mSeriesTotal = 0;
	bool mCancelLoading = false;
};

}
#endif // CXIMPORTWIDGET_H
