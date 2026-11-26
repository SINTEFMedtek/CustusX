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
class QSplitter;
#include <QPointer>
#include <memory>
#include <map>
#include <vector>

namespace cx
{
class ImportDataTypeWidget;
class DICOMReader;
class ImportPreviewWidget;

class org_custusx_core_filemanager_EXPORT SimpleImportDataDialog : public QDialog
{
	Q_OBJECT
public:
	SimpleImportDataDialog(ImportDataTypeWidget *widget, QWidget* parent=NULL);
	virtual ~SimpleImportDataDialog(){};
	void setPatientText(QString text); ///< The data the patient already has
protected:
	bool eventFilter(QObject* watched, QEvent* event) override; ///< Left and right arrow keys in the table change the preview slice
private slots:
	void importClicked();
	void cancelClicked();
	void cellChangedSlot(int row, int column);
private:
	ImportDataTypeWidget* mImportDataTypeWidget;
	QTableWidget* mSimpleTableWidget;
	ImportPreviewWidget* mPreview;
	QLabel* mSelectionLabel;
	QLabel* mPatientLabel;

	std::vector<DataPtr> getSelectedData();
	void checkSuggestedTypes();
	void showPreview(int row);
	void updateSelectionText();
	QString getMarkedText(QString type, int column) const;
	void resizeToScreen(int contentHeight); ///< Room for the list and a large preview, within the screen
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
	ImportDataTypeWidget* addFiles(QStringList filenames, IMAGE_MODALITY modalitySuggestion = imUNKNOWN, IMAGE_SUBTYPE subtype = istUNKNOWN, bool fromUSB = false, bool dicomInBackground = false, bool oneList = false); ///< oneList: the series of all files in one list
	bool isLoading() const; ///< True while DICOM series are read in the background
	static std::vector<QString> findParentsToClear(std::map<QString, QString> parents, const std::vector<QString>& imported); ///< Imported data whose parent is missing or a descendant. parents: uid to parent uid for all data
	static QStringList removeDirIfSubdirIsIncluded(QStringList importFiles);

signals:
	void readyToImport();
	void finishedImporting();
	void parentCandidatesUpdated();

private slots:
	void addFilesForImportWithDialogTriggerend(IMAGE_MODALITY modalitySuggestion = imUNKNOWN, IMAGE_SUBTYPE subtype = istUNKNOWN, bool fromUSB = false);
	void importButtonClicked();
	void cancelButtonClicked();
	ImportDataTypeWidget *addMoreFilesButtonClicked(IMAGE_MODALITY modalitySuggestion = imUNKNOWN, IMAGE_SUBTYPE subtype = istUNKNOWN, bool fromUSB = false, bool dicomInBackground = false, bool oneList = false);
	void readNextSeries();
	void removeWidget(QWidget *widget);
	void removeRowFromTableAndRemoveFilenameFromImportList();

	void tableItemSelected(int currentRow, int currentColumn, int previousRow, int previousColumn);
	void cleanUpAfterImport();

private:
	QStringList openFileBrowserForSelectingFiles();
	QString generateFileTypeFilter() const;

	bool tryAutoAssignModalitiesForCT(ImportDataTypeWidget* widget);
	QString getPatientCtPetText() const;
	void setImageType(DataPtr data, IMAGE_MODALITY modality, IMAGE_SUBTYPE subtype, std::vector<DataPtr>& chosen);
	QString generateUid(QString filename) const;
	void generateParentCandidates();
	int insertDataIntoTable(QString filename, std::vector<DataPtr> data);
	void clearData();
	void setImportHierarchy(); ///< Parents are found among the data selected in all folders
	void clearInvalidParents(const std::map<QString, DataPtr>& before);
	QSplitter* createFileListSplitter();
	void showRow(int row); ///< Selects the row and shows its series
	void showProgressDialog(QProgressDialog &progress);
	QStringList getUSBPaths(); ///< Mounted USB storage, without any message
	QStringList getUSBPathsOrWarn(); ///< For the USB import action: a message if there is none
	ImportDataTypeWidget* addImportList(QString filename, std::vector<DataPtr> data, IMAGE_MODALITY modalitySuggestion, IMAGE_SUBTYPE subtype);
	void startNextDicomFolder(bool show); ///< show: select the folder and put the focus in its series list
	void finishDicomFolder();
	void setLoading(bool loading);
	void setStatus(QWidget* widget, QString status);
	bool showProgress(QString text, int value, int maximum); ///< Returns false if canceled
	bool isReadingDicom() const; ///< Warns if true

	QTableWidget* mTableWidget;
	QStringList mTableHeader;

	QStackedWidget *mStackedWidget;

	QStringList mFileNames;
	std::vector<DataPtr> mParentCandidates;
	std::vector<DataPtr> mNotImportedData;

	FileManagerServicePtr mFileManager;
	VisServicesPtr mVisServices;

	QVBoxLayout * mTopLayout;
	QPushButton* mImportButton;
	QPushButton* mAddMoreFilesButton;
	QPushButton* mCancelButton;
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
