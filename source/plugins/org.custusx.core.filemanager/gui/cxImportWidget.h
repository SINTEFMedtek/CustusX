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
#include "cxImportSeriesSelection.h"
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
class BackgroundTask;
class ImportDataTypeWidget;
class DICOMReader;
class ImportPreviewWidget;

class org_custusx_core_filemanager_EXPORT SimpleImportDataDialog : public QDialog
{
	Q_OBJECT
public:
	SimpleImportDataDialog(ImportDataTypeWidget *widget, QWidget* parent=NULL, ImportProfile profile = ImportProfile::ctPet());
	virtual ~SimpleImportDataDialog(){};
	void setPatientText(QString text); ///< The data the patient already has
	void startLoading(); ///< Import is disabled until finishLoading
	bool isLoading() const;
	void reject() override; ///< Nothing is imported, also when the dialog is closed
	bool hasUserMarks() const; ///< The user has marked or unmarked a CT, PET or PET CT
public slots:
	void showProgress(QString text, int value, int maximum);
	void addNewRows(); ///< For the series read since the last call
	void finishLoading(); ///< Marks the automatic CT/PET choice, unless the user has marked series
protected:
	bool eventFilter(QObject* watched, QEvent* event) override; ///< Left and right arrow keys in the table change the preview slice
private slots:
	void importClicked();
	void cancelClicked();
	void cellChangedSlot(int row, int column);
private:
	ImportDataTypeWidget* mImportDataTypeWidget;
	ImportProfile mProfile;
	QTableWidget* mSimpleTableWidget;
	ImportPreviewWidget* mPreview;
	QLabel* mSelectionLabel;
	QLabel* mPatientLabel;
	QLabel* mProgressLabel;
	QProgressBar* mProgressBar;
	QPushButton* mImportButton;
	bool mLoading = false;
	bool mUserMarked = false;
	bool mSettingMarks = false;
	int mSortColumn = -1;
	Qt::SortOrder mSortOrder = Qt::AscendingOrder;

	std::vector<DataPtr> getSelectedData();
	void checkSuggestedTypes();
	void showPreview(int row);
	void mark(int rowDataIndex, int column);
	int getRole(int column) const; ///< The role of a check box column, or -1
	void sortByColumn(int column);
	void sort();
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
	int getImportListCount() const; ///< The files and folders in the import list
	QList<QWidget*> getImportLists() const; ///< The widget of each file or folder in the import list
	void readLiverFolders(QStringList folders, bool importWhenRead = false); ///< Into one list in this widget, in the background, with the series for the liver recommended. importWhenRead: the recommended series are imported when all are read
	void readDicomWithDialog(QStringList folders, IMAGE_MODALITY modalitySuggestion, IMAGE_SUBTYPE subtype, ImportProfile profile = ImportProfile::ctPet()); ///< The series are shown in the dialog while they are read
	static std::vector<QString> findParentsToClear(std::map<QString, QString> parents, const std::vector<QString>& imported); ///< Imported data whose parent is missing or a descendant. parents: uid to parent uid for all data
	static QStringList removeDirIfSubdirIsIncluded(QStringList importFiles);
	static bool isUnambiguousCtPet(const std::vector<DataPtr>& datas); ///< One CT, or one PET and two CTs, not counting CT localizers, so the Fraxinus import can choose without asking

signals:
	void readyToImport();
	void finishedImporting();
	void parentCandidatesUpdated();
	void loadingProgress(QString text, int value, int maximum);
	void loadingFinished(); ///< All DICOM folders are read
	void importListRemoved(); ///< The user removed an import list without importing

private slots:
	void addFilesForImportWithDialogTriggerend(IMAGE_MODALITY modalitySuggestion = imUNKNOWN, IMAGE_SUBTYPE subtype = istUNKNOWN, bool fromUSB = false, ImportProfile profile = ImportProfile::ctPet());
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
	void startDicomWithDialog(QStringList folders, IMAGE_MODALITY modalitySuggestion, IMAGE_SUBTYPE subtype, ImportProfile profile);
	void stopDicomWithDialog(QPointer<ImportDataTypeWidget> list); ///< Waits until the reading has stopped, and removes the dialog's list
	void removeImportList(int index); ///< The list of one file or folder
	QStringList selectFiles(bool fromUSB); ///< From the USB sticks or a file dialog. None while DICOM is read
	void startLiverFolders(QStringList folders, bool importWhenRead);
	void addLiverFiles(bool fromUSB, bool importWhenRead);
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
	bool areAllDicom(QStringList filenames) const;
	void createLoadingWidget(QString folder, bool show);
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
	std::shared_ptr<BackgroundTask> mReadingTask; ///< Shown in the status bar while DICOM series are read
	QStringList mPendingDicomFolders;
	QStringList mPendingSeries;
	QPointer<ImportDataTypeWidget> mLoadingWidget;
	QPointer<ImportDataTypeWidget> mOneListWidget; ///< All folders are read into this list
	QString mLoadingSource;
	bool mImportWhenRead = false;
	int mSeriesTotal = 0;
	bool mCancelLoading = false;
};

}
#endif // CXIMPORTWIDGET_H
