/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#ifndef CXIMPORTDATATYPEWIDGET_H
#define CXIMPORTDATATYPEWIDGET_H

#include "org_custusx_core_filemanager_Export.h"
#include <QPushButton>
#include <QTableWidgetItem>
#include "cxBaseWidget.h"
#include "cxForwardDeclarations.h"
#include "cxLogger.h"
#include "cxVisServices.h"
#include "cxFileManagerService.h"
#include "cxPatientModelService.h"
#include "cxRegistrationTransform.h"
#include "cxDataInterface.h"
#include "cxImportSeriesSelection.h"
class QTableWidget;
class QStackedWidget;
class QSplitter;

namespace cx
{

class ImportWidget;
class ImportPreviewWidget;

class org_custusx_core_filemanager_EXPORT ImportDataTypeWidget : public BaseWidget
{
	Q_OBJECT
public:
	ImportDataTypeWidget(ImportWidget *parent, VisServicesPtr services, std::vector<DataPtr> data, std::vector<DataPtr> &parentCandidates, QString filename, IMAGE_MODALITY modalitySuggestion = imUNKNOWN, IMAGE_SUBTYPE subtype = istUNKNOWN);
	~ImportDataTypeWidget();

	static QSize getQTableWidgetSize(QTableWidget *t, int maxRows = -1);
	static void fitQTableWidgetHeightToRows(QTableWidget *t, int maxVisibleRows = -1); ///< -1: room for all rows
	static int findRowIndexContainingButton(QPushButton *button, QTableWidget *tableWidget);

	//Functions used by SimpleImportDataDialog
	QTableWidget* getSimpleTableWidget(QStringList roleNames = QStringList() << "CT" << "PET" << "PET CT"); ///< Check box columns for the roles
	std::vector<DataPtr> getDatas() {return mData;};
	void setData(std::vector<DataPtr> datas); ///< Also marks exactly these data for import
	void addData(DataPtr data); ///< Adds a row, for series that are read after the widget is shown
	bool isSelectedForImport(DataPtr data) const;
	void setSources(std::map<QString, QString> sources); ///< Data uid to the folder it was read from. Shown in a Folder column
	void setSource(QString uid, QString source); ///< Before the data is added
	void setShowSources(bool show); ///< Show the Folder column also before any source is set
	void addSimpleTableRow(QTableWidget* simpleTableWidget, int rowDataIndex);
	int getRowDataCount() const;
	int getSimpleTableDetailsColumn() const;
	int getSimpleTableRoleColumn(int role) const; ///< The check box column for a role of the import profile
	static QString getDetails(DataPtr data); ///< Image type and DICOM details, for the lists
	static QString getTypeText(DataPtr data); ///< The modality of an image, like CT or PET, else the data type
	static void setPetCtType(DataPtr data, const ImportSeriesInfo& info); ///< A CT in the frame of reference of a PET, without a type, is a PET CT
	DataPtr getRowData(int rowDataIndex) const;
	std::vector<DataPtr> getRowDatas() const; ///< The data shown in the rows, in the order they were added
	int getSimpleTableDataIndex(QTableWidget* simpleTableWidget, int row) const; ///< Index for getRowData, also after sorting
	int findSimpleTableRow(QTableWidget* simpleTableWidget, int rowDataIndex) const;
	void setLiverRecommendations(bool liver); ///< Recommend the best CT and MR of each frame of reference for the liver
	void focusTable(); ///< So the arrow keys select series and slices right away
	std::vector<DataPtr> getDataSelectedForImport() const;
	bool isParentChosenByUser() const; ///< Its data then keeps its own hierarchy under the chosen parent
	void setImportHierarchy(std::vector<DataPtr> datas); ///< The parents are found among these data, selected in all import widgets

	const int mCheckBoxCTColumn;
	const int mCheckBoxPETColumn;
	const int mCheckBoxPETCTColumn;

signals:
	void dataAdded();

public slots:
	void update();
	void prepareDataForImport();

private slots:
	virtual void showEvent(QShowEvent *event);
	void pointMetricGroupSpaceChanged(int index);
	void updateImageType();
	void tableItemSelected(int currentRow, int currentColumn, int previousRow, int previousColumn);
	void selectRecommended();
	void selectAll();
	void selectNone();
	void sortByColumn(int column);
	void onItemChanged(QTableWidgetItem* item);

protected:
	bool eventFilter(QObject* watched, QEvent* event) override; ///< Left and right arrow keys in the table change the preview slice
	void setModality(ImagePtr image, IMAGE_MODALITY modalitySuggestion, IMAGE_SUBTYPE subtype = istUNKNOWN);
	QTableWidgetItem *createCheckbox(QString text);
	std::map<QString, QString> getParentCandidateList();
	bool wouldCreateParentCycle(DataPtr data, QString parentId) const;

private:
	void addDataRow(unsigned index);
	void updateRecommendations();
	void setRecommendationToolTips();
	int getRowDataIndex(int tableRow) const; ///< Index into mRowData, or -1 for rows without data
	int getTableRow(int rowDataIndex) const;
	void updateTypeText(Data* data);
	QString getItemText(int row, int column) const;
	void createDataSpecificGui(int index, IMAGE_MODALITY modalitySuggestion, IMAGE_SUBTYPE subtype);
	void updateTableWithNumberOfSlices(ImagePtr image);
	void updateTableWithSliceSpacing(ImagePtr image);

	void updateSpaceComboBox(QComboBox *box, QString space);
	void updateParentCandidatesComboBox();

	void importAllData();
	QWidget* createSelectionButtons();
	QTableWidgetItem* createImportCheckbox();
	void setRowsSelected(const std::vector<bool>& selected);
	std::vector<bool> getRowSelection() const;
	int findRow(DataPtr data) const;
	void updatePreview(int row);
	QSplitter* createTableAndPreviewSplitter();
	void updateTableHeight(); ///< Room for up to 12 rows until the user moves the splitter

	void applyParentTransformImport();
	void applyConversionLPS();
	void applyConversionToUnsigned();

	//Use heuristics to guess a parent frame, based on similarities in name.
	QString getInitialGuessForParentFrame();
	int similatiryMeasure(QString current, QString candidate);
	QStringList splitStringIntoSeparateParts(QString current);
	int countEqualListElements(QStringList first, QStringList second);
	bool excludeElement(QString element);
	QString removeParenthesis(QString current);

	void addPointMetricGroupsToTable();

	bool isInputFileInNiftiFormat();
	bool isSegmentation(QString filename);

	ImportWidget* mImportWidget;
	VisServicesPtr mServices;
	std::vector<DataPtr> mData;
	std::vector<DataPtr> mRowData;
	std::vector<DataPtr> mImportHierarchy;
	bool mParentChosenByUser = false;
	std::vector<ImportSeriesInfo> mRowInfos;
	std::vector<ImportSeriesChoice> mRecommended;
	ImportPreviewWidget* mPreview;
	QSplitter* mSplitter = nullptr;
	bool mSplitterMoved = false;
	QWidget* mSelectionButtons;
	IMAGE_MODALITY mModalitySuggestion;
	IMAGE_SUBTYPE mSubtype;
	bool mUserChangedSelection = false;
	bool mSettingSelection = false;
	int mSortColumn = -1;
	Qt::SortOrder mSortOrder = Qt::AscendingOrder;
	QString mFilename;
	std::vector<DataPtr> &mParentCandidates;

	std::map<QString, QComboBox *> mSpaceCBs;
	std::map<QString, std::vector<DataPtr> > mPointMetricGroups;

	QComboBox *mAnatomicalCoordinateSystems;
	QComboBox *mShouldImportParentTransform;
	QComboBox *mParentCandidatesCB;
	QCheckBox *mShouldConvertDataToUnsigned;

	QTableWidget* mTableWidget;
	QStringList mTableHeader;
	int mSelectedIndexInTable;

	//image specific
	QStackedWidget *mStackedWidgetImageParameters;
	StringPropertyDataModalityPtr mModalityAdapter;
	StringPropertyImageTypePtr mImageTypeAdapter;
	QWidget* mImageTypeCombo;
	QWidget* mModalityCombo;

	int mImportColumn = 0;
	int mSeriesNumColumn = 1;
	int mNumSlicesColumn = 2;
	int mFilenameColumn = 3;
	int mTypeColumn = 4;
	int mSliceSpacingColumn = 5;
	int mSpaceColumn = 6;
	int mSourceColumn = 7;
	int mDetailsColumn = 8;
	std::map<QString, QString> mSources;
	bool mShowSources = false;
	bool mLiverRecommendations = false;
	bool hasSources() const;
	QTableWidgetItem* copySortableItem(int row, int column) const;
	QTableWidgetItem* createRoleCheckbox(QString text) const;

	QStringList mSimpleTableRoleNames;
	bool mSimpleTableHasSources = false; ///< The simple table has a Folder column, fixed when it is created
};

}
#endif // CXIMPORTDATATYPEWIDGET_H
