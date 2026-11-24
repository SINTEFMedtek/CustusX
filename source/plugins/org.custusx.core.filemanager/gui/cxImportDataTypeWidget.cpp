/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxImportDataTypeWidget.h"
#include <memory>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QTableWidget>
#include <QHeaderView>
#include <QScrollBar>
#include <QApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QCheckBox>
#include <QGroupBox>
#include <QFileInfo>
#include <QStackedWidget>
#include <vtkImageData.h>
#include "cxOptionsWidget.h"
#include "cxFileReaderWriterService.h"
#include "cxFileManagerService.h"
#include "cxLogger.h"
#include "cxImage.h"
#include "cxPointMetric.h"
#include "cxLabeledComboBoxWidget.h"
#include "cxVolumeHelpers.h"
#include "cxImageTF3D.h"
#include "cxImageLUT2D.h"
#include "cxViewService.h"
#include "cxImportWidget.h"
#include "cxCustomMetaImage.h"
#include "cxImportPreview.h"
#include <algorithm>

namespace cx
{

namespace
{
const int sortRole = Qt::UserRole + 1;
const int rowDataRole = Qt::UserRole + 2;

/** Sorts numbers as numbers and check boxes by their state. */
class SortableItem : public QTableWidgetItem
{
public:
	explicit SortableItem(QString text = QString()) : QTableWidgetItem(text) {}
	virtual bool operator<(const QTableWidgetItem& other) const
	{
		QVariant key = this->getSortKey();
		QVariant otherKey = other.data(sortRole).isValid() ? other.data(sortRole) : QVariant(other.text());
		if (this->data(Qt::CheckStateRole).isValid() && other.data(Qt::CheckStateRole).isValid())
		{
			key = int(this->checkState());
			otherKey = int(other.checkState());
		}
		bool numeric = (key.type() != QVariant::String) && (otherKey.type() != QVariant::String);
		return numeric ? (key.toDouble() < otherKey.toDouble()) : (QString::localeAwareCompare(key.toString(), otherKey.toString()) < 0);
	}
private:
	QVariant getSortKey() const
	{
		return this->data(sortRole).isValid() ? this->data(sortRole) : QVariant(this->text());
	}
};

QTableWidgetItem* createNumberItem(QString text, QVariant sortKey)
{
	QTableWidgetItem* retval = new SortableItem(text);
	retval->setData(sortRole, sortKey);
	return retval;
}
}


//From https://stackoverflow.com/questions/8766633/how-to-determine-the-correct-size-of-a-qtablewidget
QSize ImportDataTypeWidget::getQTableWidgetSize(QTableWidget *t, int maxRows)
{
	int w = t->verticalHeader()->width() + 4;
	for (int i = 0; i < t->columnCount(); i++)
		w += t->columnWidth(i);
	int h = t->horizontalHeader()->height() + 4;
	int rows = (maxRows < 0) ? t->rowCount() : std::min(t->rowCount(), maxRows);
	for (int i = 0; i < rows; i++)
		h += t->rowHeight(i);
	return QSize(w, h);
}

void ImportDataTypeWidget::fitQTableWidgetHeightToRows(QTableWidget *t, int maxVisibleRows)
{
	QSize size = getQTableWidgetSize(t, maxVisibleRows);
	size.rheight() += t->horizontalScrollBar()->sizeHint().height();
	t->setMaximumHeight(size.height());
	t->setMinimumHeight(size.height());
}

ImportDataTypeWidget::ImportDataTypeWidget(ImportWidget *parent, VisServicesPtr services, std::vector<DataPtr> data, std::vector<DataPtr> &parentCandidates, QString filename, IMAGE_MODALITY modalitySuggestion, IMAGE_SUBTYPE subtype) :
	BaseWidget(parent, "ImportDataTypeWidget", "Import"),
	mCheckBoxCTColumn(5),
	mCheckBoxPETColumn(mCheckBoxCTColumn+1),
	mCheckBoxPETCTColumn(mCheckBoxPETColumn+1),
	mImportWidget(parent),
	mServices(services),
	mData(data),
	mFilename(filename),
	mParentCandidates(parentCandidates),
	mSelectedIndexInTable(0),
	mPreview(NULL),
	mSelectionButtons(NULL),
	mModalitySuggestion(modalitySuggestion),
	mSubtype(subtype),
	mImageTypeCombo(NULL),
	mModalityCombo(NULL)
{
	mAnatomicalCoordinateSystems = new QComboBox();
	mAnatomicalCoordinateSystems->addItem("LPS"); //CX
	mAnatomicalCoordinateSystems->addItem("RAS"); //NIfTI

	if(isInputFileInNiftiFormat())
		mAnatomicalCoordinateSystems->setCurrentText("RAS");

	mShouldImportParentTransform = new QComboBox();
	mShouldImportParentTransform->addItem("No");
	mShouldImportParentTransform->addItem("Yes");

	mParentCandidatesCB = new QComboBox();

	mShouldConvertDataToUnsigned = new QCheckBox();
	mShouldConvertDataToUnsigned->setCheckState(Qt::Unchecked);

	mStackedWidgetImageParameters = new QStackedWidget;
	mTableWidget = new QTableWidget();
	mTableWidget->setRowCount(0);
	mTableWidget->setColumnCount(7);
	mTableHeader<<"Import"<<"Series num"<<"#"<<"Name"<<"Type"<<"Slice spacing"<<"Space";
	mTableWidget->setHorizontalHeaderLabels(mTableHeader);
	mTableWidget->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
	mTableWidget->verticalHeader()->setVisible(false);
	mTableWidget->setEditTriggers(QAbstractItemView::NoEditTriggers);
	mTableWidget->setSelectionBehavior(QAbstractItemView::SelectRows);
	mTableWidget->setSelectionMode(QAbstractItemView::SingleSelection);
	mTableWidget->setShowGrid(false);
	mTableWidget->setStyleSheet("QTableView {selection-background-color: #ACCEF7;}");
	if (QScreen* primaryScreen = QGuiApplication::primaryScreen())
		mTableWidget->setGeometry(primaryScreen->geometry());
	connect(mTableWidget, &QTableWidget::currentCellChanged, this, &ImportDataTypeWidget::tableItemSelected);
	connect(mTableWidget, &QTableWidget::itemChanged, this, &ImportDataTypeWidget::onItemChanged);
	mTableWidget->horizontalHeader()->setSectionsClickable(true);
	mTableWidget->horizontalHeader()->setToolTip("Click a heading to sort the rows");
	connect(mTableWidget->horizontalHeader(), &QHeaderView::sectionClicked, this, &ImportDataTypeWidget::sortByColumn);

	mCheckBoxWidgetCT = this->createCheckbox("CT");
	mCheckBoxWidgetPET = this->createCheckbox("PET");
	mCheckBoxWidgetPETCT = this->createCheckbox("PET CT");

	for(unsigned i=0; i<mData.size(); ++i)
	{
		this->addDataRow(i);
	}
	this->addPointMetricGroupsToTable();

	mPreview = new QLabel();
	mPreview->setAlignment(Qt::AlignTop | Qt::AlignHCenter);
	mPreview->setToolTip("Middle slice of the selected series");
	mSelectionButtons = this->createSelectionButtons();
	this->updateRecommendations();

	//gui
	QVBoxLayout *topLayout = new QVBoxLayout(this);
	this->setLayout(topLayout);

	QFileInfo fileInfo(filename);
	QString title = fileInfo.fileName();

	QGroupBox *groupBox = new QGroupBox(title);

	QGridLayout *gridLayout = new QGridLayout();
	gridLayout->addWidget(new QLabel("For all data in the file: "), 0, 0, 1, 2);
	gridLayout->addWidget(new QLabel("Specify anatomical coordinate system"), 1, 0);
	gridLayout->addWidget(mAnatomicalCoordinateSystems, 1, 1);
	gridLayout->addWidget(new QLabel("Import parents transform?"), 2, 0);
	gridLayout->addWidget(mShouldImportParentTransform, 2, 1);
	gridLayout->addWidget(new QLabel("Set parent"), 3, 0);
	gridLayout->addWidget(mParentCandidatesCB, 3, 1);
	gridLayout->addWidget(new QLabel("Convert data to unsigned?"), 4, 0);
	gridLayout->addWidget(mShouldConvertDataToUnsigned, 4,1);
	gridLayout->addWidget(mSelectionButtons, 5, 0, 1, 2);
	gridLayout->addWidget(this->createTableAndPreview(), 6, 0, 1, 2);
	gridLayout->addWidget(mStackedWidgetImageParameters, 7, 0, 1, 2);
	gridLayout->setSpacing(1);//Make Widget more compact

	groupBox->setLayout(gridLayout);
	topLayout->addWidget(groupBox, 1);
	topLayout->addStretch();

	connect(mImportWidget, &ImportWidget::readyToImport, this, &ImportDataTypeWidget::prepareDataForImport);
	connect(mImportWidget, &ImportWidget::parentCandidatesUpdated, this, &ImportDataTypeWidget::update);

	if (!mRowData.empty())
	{
		mTableWidget->setCurrentCell(0, mFilenameColumn);
	}
}

QWidget* ImportDataTypeWidget::createTableAndPreview()
{
	QWidget* retval = new QWidget(this);
	QHBoxLayout* layout = new QHBoxLayout(retval);
	layout->setMargin(0);
	layout->addWidget(mTableWidget, 1);
	layout->addWidget(mPreview, 0, Qt::AlignTop);
	return retval;
}

void ImportDataTypeWidget::addDataRow(unsigned index)
{
	DataPtr data = mData[index];
	if(!data)
	{
		CX_LOG_WARNING() << "ImportDataTypeWidget: No data";
	}
	else if(data->getType() == PointMetric::getTypeName())
	{
		QString space = std::dynamic_pointer_cast<PointMetric>(data)->getSpace().toString();
		(mPointMetricGroups[space]).push_back(data);
	}
	else
	{
		mSettingSelection = true;
		int newRowIndex = mTableWidget->rowCount();
		mTableWidget->setRowCount(newRowIndex+1);
		QTableWidgetItem* importItem = this->createImportCheckbox();
		importItem->setData(rowDataRole, int(mRowData.size()));
		mTableWidget->setItem(newRowIndex, mImportColumn, importItem);
		mRowData.push_back(data);
		mTableWidget->setItem(newRowIndex, mNumSlicesColumn, createNumberItem("1", 1));
		mTableWidget->setItem(newRowIndex, mFilenameColumn, new SortableItem(data->getName()));
		mTableWidget->setItem(newRowIndex, mTypeColumn, new SortableItem(data->getType()));
	}
	if (data)
	{
		this->createDataSpecificGui(index, mModalitySuggestion, mSubtype);
	}
	mSettingSelection = false;
}

void ImportDataTypeWidget::addData(DataPtr data)
{
	mData.push_back(data);
	this->addDataRow(mData.size()-1);
	this->updateRecommendations();
	mSelectionButtons->setVisible(mRowData.size() > 1);
	if (mSortColumn >= 0)
	{
		mTableWidget->sortItems(mSortColumn, mSortOrder);
	}
	if (mRowData.size() == 1)
	{
		mTableWidget->setCurrentCell(this->getTableRow(0), mFilenameColumn);
	}
	this->update();
}

void ImportDataTypeWidget::updateRecommendations()
{
	mRowInfos.clear();
	for (const DataPtr& data : mRowData)
	{
		mRowInfos.push_back(ImportSeriesSelection::createInfo(data));
	}
	mRecommended = ImportSeriesSelection::recommend(mRowInfos);
	if (mUserChangedSelection && !mRowData.empty())
	{
		std::vector<bool> selected = this->getRowSelection();
		selected.back() = mRecommended.back().selected;
		this->setRowsSelected(selected);
		this->setRecommendationToolTips();
	}
	else
	{
		this->selectRecommended();
	}
	fitQTableWidgetHeightToRows(mTableWidget, 12);
}

void ImportDataTypeWidget::sortByColumn(int column)
{
	mSortOrder = ((column == mSortColumn) && (mSortOrder == Qt::AscendingOrder)) ? Qt::DescendingOrder : Qt::AscendingOrder;
	mSortColumn = column;
	mTableWidget->sortItems(mSortColumn, mSortOrder);
	mTableWidget->horizontalHeader()->setSortIndicatorShown(true);
	mTableWidget->horizontalHeader()->setSortIndicator(mSortColumn, mSortOrder);
}

void ImportDataTypeWidget::onItemChanged(QTableWidgetItem* item)
{
	if (!mSettingSelection && (item->column() == mImportColumn))
	{
		mUserChangedSelection = true;
	}
}

int ImportDataTypeWidget::getRowDataIndex(int tableRow) const
{
	QTableWidgetItem* item = mTableWidget->item(tableRow, mImportColumn);
	QVariant index = item ? item->data(rowDataRole) : QVariant();
	return index.isValid() ? index.toInt() : -1;
}

int ImportDataTypeWidget::getTableRow(int rowDataIndex) const
{
	int retval = -1;
	for (int row = 0; (row < mTableWidget->rowCount()) && (retval < 0); ++row)
	{
		if (this->getRowDataIndex(row) == rowDataIndex)
		{
			retval = row;
		}
	}
	return retval;
}

QWidget* ImportDataTypeWidget::createSelectionButtons()
{
	QWidget* retval = new QWidget(this);
	QHBoxLayout* layout = new QHBoxLayout(retval);
	layout->setMargin(0);
	layout->addWidget(new QLabel("Select for import:"));

	QPushButton* recommended = new QPushButton("Recommended");
	recommended->setToolTip("Select the largest series for each modality and frame of reference, "
							"and skip series with very few slices");
	connect(recommended, &QPushButton::clicked, this, [=]()
	{
		mUserChangedSelection = false;
		this->selectRecommended();
	});
	layout->addWidget(recommended);

	QPushButton* all = new QPushButton("All");
	connect(all, &QPushButton::clicked, this, &ImportDataTypeWidget::selectAll);
	layout->addWidget(all);

	QPushButton* none = new QPushButton("None");
	connect(none, &QPushButton::clicked, this, &ImportDataTypeWidget::selectNone);
	layout->addWidget(none);
	layout->addStretch();

	retval->setVisible(mRowData.size() > 1);
	return retval;
}

QTableWidgetItem* ImportDataTypeWidget::createImportCheckbox()
{
	QTableWidgetItem* item = new SortableItem();
	item->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
	item->setCheckState(Qt::Checked);
	return item;
}

void ImportDataTypeWidget::selectRecommended()
{
	std::vector<bool> selected;
	for (unsigned index = 0; index < mRowData.size(); ++index)
	{
		selected.push_back((index >= mRecommended.size()) || mRecommended[index].selected);
	}
	this->setRowsSelected(selected);
	this->setRecommendationToolTips();
}

void ImportDataTypeWidget::setRecommendationToolTips()
{
	mSettingSelection = true;
	for (unsigned index = 0; index < mRowData.size(); ++index)
	{
		int row = this->getTableRow(index);
		QString reason = (index < mRecommended.size()) ? mRecommended[index].reason : QString();
		mTableWidget->item(row, mImportColumn)->setToolTip(reason);
		mTableWidget->item(row, mFilenameColumn)->setToolTip(reason);
	}
	mSettingSelection = false;
}

void ImportDataTypeWidget::selectAll()
{
	mUserChangedSelection = true;
	this->setRowsSelected(std::vector<bool>(mRowData.size(), true));
}

void ImportDataTypeWidget::selectNone()
{
	mUserChangedSelection = true;
	this->setRowsSelected(std::vector<bool>(mRowData.size(), false));
}

void ImportDataTypeWidget::setRowsSelected(const std::vector<bool>& selected)
{
	mSettingSelection = true;
	for (unsigned index = 0; (index < mRowData.size()) && (index < selected.size()); ++index)
	{
		mTableWidget->item(this->getTableRow(index), mImportColumn)->setCheckState(selected[index] ? Qt::Checked : Qt::Unchecked);
	}
	mSettingSelection = false;
}

std::vector<bool> ImportDataTypeWidget::getRowSelection() const
{
	std::vector<bool> retval;
	for (unsigned index = 0; index < mRowData.size(); ++index)
	{
		retval.push_back(mTableWidget->item(this->getTableRow(index), mImportColumn)->checkState() == Qt::Checked);
	}
	return retval;
}

bool ImportDataTypeWidget::isSelectedForImport(DataPtr data) const
{
	int row = this->findRow(data);
	return (row < 0) || this->getRowSelection()[row];
}

int ImportDataTypeWidget::findRow(DataPtr data) const
{
	int retval = -1;
	for (unsigned row = 0; row < mRowData.size(); ++row)
	{
		if (mRowData[row] == data)
		{
			retval = row;
		}
	}
	return retval;
}

void ImportDataTypeWidget::setData(std::vector<DataPtr> datas)
{
	mData = datas;
	mUserChangedSelection = true;
	std::vector<bool> selected;
	for (const DataPtr& data : mRowData)
	{
		selected.push_back(std::find(datas.begin(), datas.end(), data) != datas.end());
	}
	this->setRowsSelected(selected);
}

std::vector<DataPtr> ImportDataTypeWidget::getDataSelectedForImport() const
{
	std::vector<DataPtr> retval;
	std::vector<bool> selected = this->getRowSelection();
	for (const DataPtr& data : mData)
	{
		int row = this->findRow(data);
		if (data && ((row < 0) || selected[row]))
		{
			retval.push_back(data);
		}
	}
	return retval;
}

std::vector<QString> ImportDataTypeWidget::getRowUids() const
{
	std::vector<QString> retval;
	for (const DataPtr& data : mRowData)
	{
		retval.push_back(data->getUid());
	}
	return retval;
}

void ImportDataTypeWidget::updatePreview(int row)
{
	ImagePtr image;
	if ((row >= 0) && (row < int(mRowData.size())))
	{
		image = std::dynamic_pointer_cast<Image>(mRowData[row]);
	}
	if (mPreview && image)
	{
		int previewSize = 256;
		QImage preview = ImportPreview::createMiddleSlice(image->getBaseVtkImageData(), image->getInitialWindowWidth(),
														  image->getInitialWindowLevel(), previewSize);
		mPreview->setPixmap(QPixmap::fromImage(preview));
	}
	else if (mPreview)
	{
		mPreview->clear();
	}
}

QTableWidgetItem *ImportDataTypeWidget::createCheckbox(QString text)
{
	//Use checkable QTableItem instead of QCheckBox, as the check boxes seems to disappear when clicking in the table cell outside the check box
	QTableWidgetItem *checkBoxItem = new QTableWidgetItem(text);
	checkBoxItem->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled);
	checkBoxItem->setCheckState(Qt::Unchecked);
	return checkBoxItem;
}

ImportDataTypeWidget::~ImportDataTypeWidget()
{
	disconnect(mImportWidget, &ImportWidget::readyToImport, this, &ImportDataTypeWidget::prepareDataForImport);
	disconnect(mImportWidget, &ImportWidget::parentCandidatesUpdated, this, &ImportDataTypeWidget::update);
}

int ImportDataTypeWidget::findRowIndexContainingButton(QPushButton *button, QTableWidget* tableWidget)
{
	int retval = -1;
	for(int i=0; i<tableWidget->rowCount(); ++i)
	{
		int buttonColumn = 0;
		QWidget *cellWidget = tableWidget->cellWidget(i,buttonColumn);
		if(button == cellWidget)
			retval = i;
	}
	return retval;
}

void ImportDataTypeWidget::createDataSpecificGui(int index, IMAGE_MODALITY modalitySuggestion, IMAGE_SUBTYPE subtype)
{
	QWidget* paramWidget = new QWidget(this);

	ImagePtr image = std::dynamic_pointer_cast<Image>(mData[index]);
	if(image)
	{
		bool isNumber = false;
		int seriesNumber = image->getDicomSeriesNumber().toInt(&isNumber);
		QVariant sortKey = isNumber ? QVariant(seriesNumber) : QVariant(image->getDicomSeriesNumber());
		mTableWidget->setItem(mTableWidget->rowCount()-1, mSeriesNumColumn, createNumberItem(image->getDicomSeriesNumber(), sortKey));
		this->updateTableWithNumberOfSlices(image);
		this->updateTableWithSliceSpacing(image);

		mModalityAdapter = StringPropertyDataModality::New(mServices->patient());
		mModalityCombo = new LabeledComboBoxWidget(this, mModalityAdapter);
		mModalityAdapter->setData(image);

		mImageTypeAdapter = StringPropertyImageType::New(mServices->patient());
		mImageTypeCombo = new LabeledComboBoxWidget(this, mImageTypeAdapter);
		mImageTypeAdapter->setData(image);

		setModality(image, modalitySuggestion, subtype);

		QHBoxLayout* layout = new QHBoxLayout();
		layout->addWidget(mModalityCombo);
		layout->addWidget(mImageTypeCombo);
		paramWidget->setLayout(layout);
	}

	mStackedWidgetImageParameters->insertWidget(index, paramWidget);
}

void ImportDataTypeWidget::setModality(ImagePtr image, IMAGE_MODALITY modalitySuggestion, IMAGE_SUBTYPE subtype)
{
	if(image->getModality() == imUNKNOWN || image->getModality() == imCOUNT)
	{
		if(modalitySuggestion == imUNKNOWN)
		{
			if(isInputFileInNiftiFormat()) // NIfTI files are usually MR? This may not be the case any longer
				mModalityAdapter->setValue(enum2string(imMR));
			else
				return;
		}
		else
			mModalityAdapter->setValue(enum2string(modalitySuggestion));
	}
	mImageTypeAdapter->setValue(enum2string(subtype));
	updateImageType();
}

void ImportDataTypeWidget::updateTableWithNumberOfSlices(ImagePtr image)
{
	int dims[3];
	image->getBaseVtkImageData()->GetDimensions(dims);
	QString numSlices = QString::number(dims[2]);
	QTableWidgetItem *tableItem = mTableWidget->item(mTableWidget->rowCount()-1, mNumSlicesColumn);
	tableItem->setText(numSlices);
	tableItem->setData(sortRole, dims[2]);
}

void ImportDataTypeWidget::updateTableWithSliceSpacing(ImagePtr image)
{
	double spacing = image->getSpacing()[2];
	QString spacingText;
	spacingText.setNum(spacing, 'g', 2);
	mTableWidget->setItem(mTableWidget->rowCount()-1, mSliceSpacingColumn, createNumberItem(spacingText+" mm", spacing));
}

void ImportDataTypeWidget::tableItemSelected(int currentRow, int currentColumn, int previousRow, int previousColumn)
{
	int index = this->getRowDataIndex(currentRow);
	if (index >= 0)
	{
		std::vector<DataPtr>::iterator iter = std::find(mData.begin(), mData.end(), mRowData[index]);
		mStackedWidgetImageParameters->setCurrentIndex(int(iter - mData.begin()));
	}
	if (currentRow != previousRow)
	{
		this->updatePreview(index);
	}
}

void ImportDataTypeWidget::updateImageType()
{
	if((string2enum<IMAGE_SUBTYPE>(mImageTypeAdapter->getValue()) != istUNKNOWN) || (string2enum<IMAGE_SUBTYPE>(mImageTypeAdapter->getValue()) != istCOUNT))
		return;

	// Trying to use convertToImageSubType on file name to find correct subtype.
	// Only trying this if type is unknown
	IMAGE_SUBTYPE imageSubType = convertToImageSubType(mFilename);
	if(mImageTypeAdapter)
		mImageTypeAdapter->setValue(enum2string(imageSubType));
}

std::map<QString, QString> ImportDataTypeWidget::getParentCandidateList()
{
	std::map<QString, QString> parentCandidates;
	for(unsigned i=0; i<mParentCandidates.size(); ++i)
	{
		parentCandidates[mParentCandidates[i]->getName()] = mParentCandidates[i]->getUid();
	}

	return parentCandidates;
}

void ImportDataTypeWidget::updateSpaceComboBox(QComboBox *box, QString pointMetricGroupId)
{
	box->clear();
	std::map<QString, QString> parentCandidates = this->getParentCandidateList();
	std::map<QString, QString>::iterator it;
	for(it= parentCandidates.begin(); it != parentCandidates.end(); ++it)
	{
		QVariant id(it->second);
		box->addItem(it->first, id);
	}
	std::vector<DataPtr> pointMetricGroup = mPointMetricGroups[pointMetricGroupId];
	QString currentSpace = pointMetricGroup[0]->getSpace();
	box->setCurrentText(currentSpace);
}

void ImportDataTypeWidget::updateParentCandidatesComboBox()
{
	//remember selection
	QString selectedParentId = (mParentCandidatesCB->itemData(mParentCandidatesCB->currentIndex()).toString());

	mParentCandidatesCB->clear();
	std::map<QString, QString> parentCandidates = this->getParentCandidateList();
	std::map<QString, QString>::iterator it;
	QVariant emptyId("");
	mParentCandidatesCB->addItem("", emptyId);
	int selectedIndex = 0;
	for(it= parentCandidates.begin(); it != parentCandidates.end(); ++it)
	{
		QString idString = it->second;
		QVariant id(idString);
		mParentCandidatesCB->addItem(it->first, id);
		if(selectedParentId.compare(idString, Qt::CaseInsensitive) == 0)
			selectedIndex = mParentCandidatesCB->count()-1;
	}

	if(selectedIndex != 0)
		mParentCandidatesCB->setCurrentIndex(selectedIndex);
	else
	{
		//TODO parent guess:
		QString parentGuess = this->getInitialGuessForParentFrame();
		//CX_LOG_DEBUG() << "ParentGuess: " << parentGuess;
		mParentCandidatesCB->setCurrentText(parentGuess);
	}


}

void ImportDataTypeWidget::importAllData()
{
	QString chosenParent = mParentCandidatesCB->itemData(mParentCandidatesCB->currentIndex()).toString();
	std::vector<bool> selection = this->getRowSelection();
	std::vector<int> parents = ImportSeriesSelection::findParents(mRowInfos, selection);
	std::vector<QString> uids = this->getRowUids();
	std::vector<QString>::iterator chosen = std::find(uids.begin(), uids.end(), chosenParent);
	if ((chosen != uids.end()) && !selection[chosen - uids.begin()])
	{
		reportWarning(QString("The chosen parent %1 is not imported, so it is not used as parent").arg(chosenParent));
		chosenParent = "";
	}
	for(unsigned i=0; i<mData.size(); ++i)
	{
		if(mData[i])
		{
			int row = this->findRow(mData[i]);
			QString parent = (row < 0) ? chosenParent : ImportSeriesSelection::resolveParent(row, chosenParent, uids, parents);
			mData[i]->get_rMd_History()->setParentSpace(parent);

			mServices->patient()->insertData(mData[i]);
			mServices->view()->autoShowData(mData[i]);
		}
	}
}

void ImportDataTypeWidget::applyParentTransformImport()
{
	CX_LOG_DEBUG() << "applyParentTransformImport()";

	QString parentId = (mParentCandidatesCB->itemData(mParentCandidatesCB->currentIndex()).toString());
	DataPtr parent = mServices->patient()->getData(parentId);

	if(!parent)
	{
		CX_LOG_ERROR() << "Could not find parent data with uid: " << parentId;
		return;
	}

	std::vector<DataPtr>::iterator it = mData.begin();
	for(;it!=mData.end(); ++it)
	{
		DataPtr data = (*it);
		data->get_rMd_History()->setRegistration(parent->get_rMd());
		report("Assigned rMd from data [" + parent->getName() + "] to data [" + data->getName() + "]");
	}

	/*
	if (!mTransformFromParentFrameCheckBox->isChecked())
	return;
	if(!mData)
	return;
	DataPtr parent = mPatientModelService->getData(mData->getParentSpace());
	if (!parent)
	return;
	mData->get_rMd_History()->setRegistration(parent->get_rMd());
	report("Assigned rMd from data [" + parent->getName() + "] to data [" + mData->getName() + "]");
	*/
}

void ImportDataTypeWidget::applyConversionLPS()
{
	CX_LOG_DEBUG() << "applyConversionLPS()";

	std::vector<DataPtr>::iterator it = mData.begin();
	for(;it!=mData.end(); ++it)
	{
		DataPtr data = (*it);
		Transform3D sMd = data->get_rMd();
		Transform3D sMr = createTransformFromReferenceToExternal(pcsRAS);
		Transform3D rMd = sMr.inv() * sMd;
		data->get_rMd_History()->setRegistration(rMd);
		report("Nifti import: Converted data " + data->getName() + " from LPS to RAS coordinates.");
	}

	/*
	if (!mNiftiFormatCheckBox->isChecked())
		return;
	if(!mData)
		return;
	Transform3D sMd = mData->get_rMd();
	Transform3D sMr = createTransformFromReferenceToExternal(pcsRAS);
	//  rMd = createTransformRotateZ(M_PI) * rMd;
	Transform3D rMd = sMr.inv() * sMd;
	mData->get_rMd_History()->setRegistration(rMd);
	report("Nifti import: Converted data " + mData->getName() + " from LPS to RAS coordinates.");
	*/

}

void ImportDataTypeWidget::applyConversionToUnsigned()
{
	CX_LOG_DEBUG() << "applyConversionToUnsigned()";

	std::vector<DataPtr>::iterator it = mData.begin();
	for(;it!=mData.end(); ++it)
	{
		DataPtr data = (*it);

		ImagePtr image = std::dynamic_pointer_cast<Image>(data);
		if (!image)
			return;

		ImagePtr converted = convertImageToUnsigned(mServices->patient(), image);

		image->setVtkImageData(converted->getBaseVtkImageData());

		ImageTF3DPtr TF3D = converted->getTransferFunctions3D()->createCopy();
		ImageLUT2DPtr LUT2D = converted->getLookupTable2D()->createCopy();
		image->setLookupTable2D(LUT2D);
		image->setTransferFunctions3D(TF3D);
		//mServices->patient()->insertData(image);

		DataPtr convertedData = std::dynamic_pointer_cast<Data>(image);
		(*it) = convertedData;
	}

	/*
	if (!mConvertToUnsignedCheckBox->isChecked())
		return;

	ImagePtr image = std::dynamic_pointer_cast<Image>(mData);
	if (!image)
		return;

	ImagePtr converted = convertImageToUnsigned(mPatientModelService, image);

	image->setVtkImageData(converted->getBaseVtkImageData());

	ImageTF3DPtr TF3D = converted->getTransferFunctions3D()->createCopy();
	ImageLUT2DPtr LUT2D = converted->getLookupTable2D()->createCopy();
	image->setLookupTable2D(LUT2D);
	image->setTransferFunctions3D(TF3D);
	mPatientModelService->insertData(image);
	*/
}

void ImportDataTypeWidget::update()
{
	this->updateParentCandidatesComboBox();

	std::map<QString, QComboBox *>::iterator it;
	for(it=mSpaceCBs.begin(); it != mSpaceCBs.end(); ++it)
	{
		QString id = it->first;
		QComboBox *box = it->second;
		this->updateSpaceComboBox(box,id);
	}
}

void ImportDataTypeWidget::prepareDataForImport()
{
	mData = this->getDataSelectedForImport();
	if(mShouldConvertDataToUnsigned->isChecked())
		this->applyConversionToUnsigned();

	this->importAllData();

	if(mShouldImportParentTransform->currentText() == "Yes")
		this->applyParentTransformImport();
	if(mAnatomicalCoordinateSystems->currentText() != "LPS")
		this->applyConversionLPS();
}

void ImportDataTypeWidget::showEvent(QShowEvent *event)
{
	BaseWidget::showEvent(event);
	this->update();
}

void ImportDataTypeWidget::pointMetricGroupSpaceChanged(int index)
{
	QComboBox *box = qobject_cast<QComboBox*>(QObject::sender());
	QString newSpace = box->currentData().toString();

	QString pointMetricsGroupId;
	std::map<QString, QComboBox *>::iterator it;
	for(it = mSpaceCBs.begin(); it != mSpaceCBs.end(); ++it)
	{
		if(it->second == box)
			pointMetricsGroupId = it->first;
	}
	std::vector<DataPtr> pointMetricGroup = mPointMetricGroups[pointMetricsGroupId];
	for(unsigned i=0; i<pointMetricGroup.size(); ++i)
	{
		CoordinateSystem cs(csDATA, newSpace);
		std::dynamic_pointer_cast<PointMetric>(pointMetricGroup[i])->setSpace(cs);
	}
}

QString ImportDataTypeWidget::getInitialGuessForParentFrame()
{
	int candidateScore = 0;
	QString bestCandidate;
	std::vector<QString> ownUids = this->getRowUids();

	for(unsigned i=0; i < mData.size(); ++i)
	{
		DataPtr data = mData[i];
		std::map<QString, QString> parentCandidates = this->getParentCandidateList();

		std::map<QString, QString>::iterator iter;
		for(iter= parentCandidates.begin(); iter != parentCandidates.end(); ++iter)
		{
			int similarity = similatiryMeasure(data->getUid(), iter->second);
			bool isOwnData = std::find(ownUids.begin(), ownUids.end(), iter->second) != ownUids.end();
			if(similarity > candidateScore && !isSegmentation(iter->second) && !isOwnData)
			{
				candidateScore = similarity;
				bestCandidate = iter->first;
			}
		}
	}

	return bestCandidate;
}

int ImportDataTypeWidget::similatiryMeasure(QString current, QString candidate)
{
	QStringList currentList = splitStringIntoSeparateParts(current);
	QStringList candidateList = splitStringIntoSeparateParts(candidate);
	return countEqualListElements(currentList, candidateList);
}

QStringList ImportDataTypeWidget::splitStringIntoSeparateParts(QString current)
{
	current = removeParenthesis(current);

	QStringList currentParts = current.split(QRegExp("[._-]"));
	currentParts.removeAll("");
	return currentParts;
}

QString ImportDataTypeWidget::removeParenthesis(QString current)
{
		int startParenthesis;
		do
		{
			startParenthesis = current.indexOf("{");
			int endParenthesis = current.indexOf("}");
			current.replace(startParenthesis, endParenthesis-startParenthesis+1, "");
		} while (startParenthesis != -1);
	return current;
}

int ImportDataTypeWidget::countEqualListElements(QStringList first, QStringList second)
{
	int retval = 0;
	int numComparedElements = 0;
	for (int i = 0; i < first.size(); ++i)
	{
		if(excludeElement(first[i]))
			continue;
		++numComparedElements;
		for (int j = 0; j < second.size(); ++j)
		{
			if(first[i].compare(second[j]) == 0)
			{
				++retval;
				break;//Don't count repeating elements
			}
		}
	}

	if (retval == numComparedElements)
		return 0;//Don't match equal list
	return retval;
}

bool ImportDataTypeWidget::excludeElement(QString element)
{
	if (isSegmentation(element))
		return true;
	return false;
}

void ImportDataTypeWidget::addPointMetricGroupsToTable()
{
	QString type, name;
	int groupnr = 0;
	std::map<QString, std::vector<DataPtr> >::iterator it = mPointMetricGroups.begin();
	for(; it != mPointMetricGroups.end(); ++it)
	{
		groupnr +=1;

		QString space = it->first;
		std::vector<DataPtr> datas = it->second;
		DataPtr data = datas[0];
		if(datas.empty() || !data)
		{
			continue;
		}

		QComboBox *spaceCB = new QComboBox();
		mSpaceCBs[space] = spaceCB;
		connect(spaceCB, SIGNAL(currentIndexChanged(int)), this, SLOT(pointMetricGroupSpaceChanged(int)));
		this->updateSpaceComboBox(spaceCB, space);

		type = data->getType();
		name = "Point metric group "+QString::number(groupnr);

		int newRowIndex = mTableWidget->rowCount();
		mTableWidget->setRowCount(newRowIndex+1);
		mTableWidget->setItem(newRowIndex, mNumSlicesColumn, new QTableWidgetItem(QString::number(datas.size())));
		mTableWidget->setItem(newRowIndex, mFilenameColumn, new QTableWidgetItem(name));
		mTableWidget->setItem(newRowIndex, mTypeColumn, new QTableWidgetItem(type));
		mTableWidget->setCellWidget(newRowIndex, mSpaceColumn, spaceCB);
	}
}

bool ImportDataTypeWidget::isInputFileInNiftiFormat()
{
	if(mFilename.endsWith(".nii", Qt::CaseInsensitive) || mFilename.endsWith(".nii.gz", Qt::CaseInsensitive))
		return true;
	return false;
}

bool ImportDataTypeWidget::isSegmentation(QString filename)
{
	if(filename.contains("label", Qt::CaseInsensitive))
		return true;
	if(filename.contains("seg", Qt::CaseInsensitive))
		return true;
	return false;
}

QTableWidget* ImportDataTypeWidget::getSimpleTableWidget()
{
	QTableWidget* simpleTableWidget = new QTableWidget();
	simpleTableWidget->setRowCount(0);
	simpleTableWidget->setColumnCount(mCheckBoxPETCTColumn+1);
	QStringList tableHeader;
	tableHeader<<"Series num"<<"Name"<<"Num slices"<<"Slice spacing"<<"Modality"<<"CT"<<"PET"<<"PET CT";
	simpleTableWidget->setHorizontalHeaderLabels(tableHeader);
	simpleTableWidget->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
	simpleTableWidget->verticalHeader()->setVisible(false);
	simpleTableWidget->setEditTriggers(QAbstractItemView::NoEditTriggers);
//	simpleTableWidget->setSelectionBehavior(QAbstractItemView::SelectRows);
//	simpleTableWidget->setSelectionMode(QAbstractItemView::SingleSelection);
	simpleTableWidget->setSelectionMode(QAbstractItemView::NoSelection);
	simpleTableWidget->setShowGrid(true);
	simpleTableWidget->setStyleSheet("QTableView {selection-background-color: #ACCEF7;}");
	if (QScreen* primaryScreen = QGuiApplication::primaryScreen())
		simpleTableWidget->setGeometry(primaryScreen->geometry());


	simpleTableWidget->setRowCount(mTableWidget->rowCount());
	for(int i = 0; i < mTableWidget->rowCount(); ++i)
	{
		int index = this->getRowDataIndex(i);
		ImagePtr image = (index >= 0) ? std::dynamic_pointer_cast<Image>(mRowData[index]) : ImagePtr();
		QString modality;
		if(image)
			modality = enum2string(image->getModality());

		simpleTableWidget->setItem(i, 0, new QTableWidgetItem(mTableWidget->item(i, mSeriesNumColumn)->text()));
		simpleTableWidget->setItem(i, 1, new QTableWidgetItem(mTableWidget->item(i, mFilenameColumn)->text()));
		simpleTableWidget->setItem(i, 2, new QTableWidgetItem(mTableWidget->item(i, mNumSlicesColumn)->text()));
		simpleTableWidget->setItem(i, 3, new QTableWidgetItem(mTableWidget->item(i, mSliceSpacingColumn)->text()));
		simpleTableWidget->setItem(i, 4, new QTableWidgetItem(modality));
		simpleTableWidget->setItem(i, mCheckBoxCTColumn, new QTableWidgetItem(*mCheckBoxWidgetCT));
		simpleTableWidget->setItem(i, mCheckBoxPETColumn, new QTableWidgetItem(*mCheckBoxWidgetPET));
		simpleTableWidget->setItem(i, mCheckBoxPETCTColumn, new QTableWidgetItem(*mCheckBoxWidgetPETCT));
	}
	simpleTableWidget->setMinimumSize(getQTableWidgetSize(simpleTableWidget));

	return simpleTableWidget;
}

}//cx
