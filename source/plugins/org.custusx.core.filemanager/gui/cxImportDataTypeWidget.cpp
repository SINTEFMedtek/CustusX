/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxImportDataTypeWidget.h"
#include "cxSettings.h"
#include <memory>
#include <algorithm>
#include <set>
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
#include <QSplitter>
#include <QKeyEvent>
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
	connect(mParentCandidatesCB, QOverload<int>::of(&QComboBox::activated), this, [this](int) { mParentChosenByUser = true; });

	mShouldConvertDataToUnsigned = new QCheckBox();
	mShouldConvertDataToUnsigned->setCheckState(Qt::Unchecked);

	mStackedWidgetImageParameters = new QStackedWidget;
	mTableWidget = new QTableWidget();
	mTableWidget->setRowCount(0);
	mTableWidget->setColumnCount(9);
	mTableHeader<<"Import"<<"Series num"<<"#"<<"Name"<<"Type"<<"Slice spacing"<<"Space"<<"Folder"<<"Details";
	mTableWidget->setHorizontalHeaderLabels(mTableHeader);
	mTableWidget->setColumnHidden(mSourceColumn, true);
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


	for(unsigned i=0; i<mData.size(); ++i)
	{
		this->addDataRow(i);
	}
	this->addPointMetricGroupsToTable();

	mPreview = new ImportPreviewWidget();
	mPreview->setToolTip("The selected series. Change slice with the slider, the mouse wheel or the left and right arrow keys. Drag the line above to resize");
	mTableWidget->installEventFilter(this);
	connect(mPreview, &ImportPreviewWidget::sliceChangedByUser, this, &ImportDataTypeWidget::focusTable);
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
	gridLayout->addWidget(this->createTableAndPreviewSplitter(), 6, 0, 1, 2);
	gridLayout->addWidget(mStackedWidgetImageParameters, 7, 0, 1, 2);
	gridLayout->setRowStretch(6, 1);
	gridLayout->setSpacing(1);//Make Widget more compact

	groupBox->setLayout(gridLayout);
	topLayout->addWidget(groupBox, 1);

	connect(mImportWidget, &ImportWidget::readyToImport, this, &ImportDataTypeWidget::prepareDataForImport);
	connect(mImportWidget, &ImportWidget::parentCandidatesUpdated, this, &ImportDataTypeWidget::update);

	if (!mRowData.empty())
	{
		mTableWidget->setCurrentCell(0, mFilenameColumn);
	}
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
		mTableWidget->setItem(newRowIndex, mTypeColumn, new SortableItem(ImportDataTypeWidget::getTypeText(data)));
		Data* rawData = data.get();
		connect(rawData, &Data::propertiesChanged, this, [this, rawData]() { this->updateTypeText(rawData); });
		if (mSources.count(data->getUid()))
		{
			mTableWidget->setItem(newRowIndex, mSourceColumn, new SortableItem(mSources[data->getUid()]));
		}
		mTableWidget->setItem(newRowIndex, mDetailsColumn, new SortableItem(ImportDataTypeWidget::getDetails(data)));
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
	emit dataAdded();
}

void ImportDataTypeWidget::updateRecommendations()
{
	mRowInfos = ImportSeriesSelection::createInfos(mRowData);
	int liverCts = settings()->value(ImportSeriesSelection::getLiverSeriesSettingKey(imCT), 1).toInt();
	int liverMrs = settings()->value(ImportSeriesSelection::getLiverSeriesSettingKey(imMR), 0).toInt();
	mRecommended = mLiverRecommendations ? ImportSeriesSelection::recommendForLiver(mRowInfos, liverCts, liverMrs) : ImportSeriesSelection::recommend(mRowInfos);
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
	this->updateTableHeight();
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
	for (unsigned row = 0; row < mRowData.size(); ++row)
	{
		bool inData = std::find(mData.begin(), mData.end(), mRowData[row]) != mData.end();
		if (selected[row] && !inData)
		{
			retval.push_back(mRowData[row]);
		}
	}
	return retval;
}

void ImportDataTypeWidget::updatePreview(int row)
{
	if (mPreview)
	{
		bool hasRow = (row >= 0) && (row < int(mRowData.size()));
		mPreview->setData(hasRow ? mRowData[row] : DataPtr());
	}
}

bool ImportDataTypeWidget::eventFilter(QObject* watched, QEvent* event)
{
	bool retval = false;
	if ((watched == mTableWidget) && (event->type() == QEvent::KeyPress))
	{
		int step = ImportPreview::getSliceStep(static_cast<QKeyEvent*>(event)->key());
		if (step != 0)
		{
			mPreview->stepSlice(step);
			retval = true;
		}
	}
	return retval || BaseWidget::eventFilter(watched, event);
}

void ImportDataTypeWidget::setSources(std::map<QString, QString> sources)
{
	mSources = sources;
	mSettingSelection = true;
	for (int row = 0; row < mTableWidget->rowCount(); ++row)
	{
		int index = this->getRowDataIndex(row);
		if (index >= 0)
		{
			mTableWidget->setItem(row, mSourceColumn, new SortableItem(mSources[mRowData[index]->getUid()]));
		}
	}
	mSettingSelection = false;
	mTableWidget->setColumnHidden(mSourceColumn, !this->hasSources());
}

void ImportDataTypeWidget::setSource(QString uid, QString source)
{
	mSources[uid] = source;
}

void ImportDataTypeWidget::setShowSources(bool show)
{
	mShowSources = show;
	mTableWidget->setColumnHidden(mSourceColumn, !this->hasSources());
}

void ImportDataTypeWidget::setLiverRecommendations(bool liver)
{
	mLiverRecommendations = liver;
	this->updateRecommendations();
}

void ImportDataTypeWidget::focusTable()
{
	mTableWidget->setFocus();
}

QSplitter* ImportDataTypeWidget::createTableAndPreviewSplitter()
{
	mSplitter = new QSplitter(Qt::Vertical);
	mSplitter->setChildrenCollapsible(false);
	mSplitter->addWidget(mTableWidget);
	mSplitter->addWidget(mPreview);
	mSplitter->setStretchFactor(0, 0);
	mSplitter->setStretchFactor(1, 1);
	connect(mSplitter, &QSplitter::splitterMoved, this, [this]() { mSplitterMoved = true; });
	this->updateTableHeight();
	return mSplitter;
}

void ImportDataTypeWidget::updateTableHeight()
{
	int scrollBar = mTableWidget->horizontalScrollBar()->sizeHint().height();
	int minimumRowsHeight = getQTableWidgetSize(mTableWidget, 3).height() + scrollBar;
	int rowsHeight = getQTableWidgetSize(mTableWidget, 12).height() + scrollBar;
	mTableWidget->setMinimumHeight(minimumRowsHeight);
	if (mSplitter && !mSplitterMoved)
	{
		int total = mSplitter->sizes().value(0) + mSplitter->sizes().value(1);
		int preview = std::max(total - rowsHeight, mPreview->sizeHint().height());
		mSplitter->setSizes(QList<int>() << rowsHeight << preview);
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
	paramWidget->setProperty("dataUid", mData[index]->getUid());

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
	bool hasType = (image->getImageType() != istUNKNOWN) && (image->getImageType() != istEMPTY) && (image->getImageType() != istCOUNT);
	bool suggestionFits = (modalitySuggestion == imUNKNOWN) || (image->getModality() == modalitySuggestion);
	if ((subtype != istUNKNOWN) && !hasType && suggestionFits)
	{
		mImageTypeAdapter->setValue(enum2string(subtype));
	}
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
	for (int i = 0; (index >= 0) && (i < mStackedWidgetImageParameters->count()); ++i)
	{
		if (mStackedWidgetImageParameters->widget(i)->property("dataUid").toString() == mRowData[index]->getUid())
		{
			mStackedWidgetImageParameters->setCurrentIndex(i);
		}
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
		// Data can't be its own parent, also not another object with the same uid
		QString uid = mParentCandidates[i]->getUid();
		bool isImported = std::any_of(mData.begin(), mData.end(), [uid](DataPtr data) { return data && data->getUid() == uid; });
		if (!isImported)
		{
			parentCandidates[mParentCandidates[i]->getName()] = uid;
		}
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

bool ImportDataTypeWidget::isParentChosenByUser() const
{
	return mParentChosenByUser && !mParentCandidatesCB->currentData().toString().isEmpty();
}

void ImportDataTypeWidget::setImportHierarchy(std::vector<DataPtr> datas)
{
	mImportHierarchy = datas;
}

void ImportDataTypeWidget::importAllData()
{
	QString chosenParent = mParentCandidatesCB->itemData(mParentCandidatesCB->currentIndex()).toString();
	bool hasHierarchy = !mImportHierarchy.empty();
	std::vector<DataPtr> rows = hasHierarchy ? mImportHierarchy : mRowData;
	std::vector<bool> selection = hasHierarchy ? std::vector<bool>(rows.size(), true) : this->getRowSelection();
	// The types may have been changed since the rows were added
	std::vector<ImportSeriesInfo> infos = ImportSeriesSelection::createInfos(rows);
	std::vector<int> parents = ImportSeriesSelection::findParents(infos, selection);
	std::vector<QString> uids;
	for (const DataPtr& data : rows)
	{
		uids.push_back(data->getUid());
	}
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
			std::vector<QString>::iterator found = std::find(uids.begin(), uids.end(), mData[i]->getUid());
			int row = (found == uids.end()) ? -1 : int(found - uids.begin());
			QString parent = (row < 0) ? chosenParent : ImportSeriesSelection::resolveParent(row, chosenParent, uids, parents);
			if(this->wouldCreateParentCycle(mData[i], parent))
			{
				CX_LOG_WARNING() << QString("Import: Not setting parent frame of %1, as it would create a cyclic parent graph").arg(mData[i]->getName());
				parent = "";
			}
			mData[i]->get_rMd_History()->setParentSpace(parent);
			if (row >= 0)
			{
				ImportDataTypeWidget::setPetCtType(mData[i], infos[row]);
			}

			mServices->patient()->insertData(mData[i]);
			mServices->view()->autoShowData(mData[i]);
		}
	}
}

void ImportDataTypeWidget::setPetCtType(DataPtr data, const ImportSeriesInfo& info)
{
	ImagePtr image = std::dynamic_pointer_cast<Image>(data);
	bool hasType = image && (image->getImageType() != istUNKNOWN) && (image->getImageType() != istEMPTY);
	if (image && !hasType && info.isPetCT)
	{
		image->setImageType(istPET_CT);
	}
}

bool ImportDataTypeWidget::wouldCreateParentCycle(DataPtr data, QString parentId) const
{
	std::map<QString, DataPtr> candidates;
	for(unsigned i=0; i<mParentCandidates.size(); ++i)
	{
		candidates[mParentCandidates[i]->getUid()] = mParentCandidates[i];
	}

	bool retval = false;
	std::set<QString> visited;
	QString current = parentId;
	while(!retval && !current.isEmpty() && !visited.count(current))
	{
		visited.insert(current);
		retval = (current == data->getUid());
		current = candidates.count(current) ? candidates[current]->getParentSpace() : QString();
	}
	return retval;
}

void ImportDataTypeWidget::applyParentTransformImport()
{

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

	for(unsigned i=0; i < mData.size(); ++i)
	{
		DataPtr data = mData[i];
		std::map<QString, QString> parentCandidates = this->getParentCandidateList();

		std::map<QString, QString>::iterator iter;
		for(iter= parentCandidates.begin(); iter != parentCandidates.end(); ++iter)
		{
			int similarity = similatiryMeasure(data->getUid(), iter->second);
			bool isInPatient = bool(mServices->patient()->getData(iter->second));
			if(similarity > candidateScore && !isSegmentation(iter->second) && isInPatient)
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

QString ImportDataTypeWidget::getItemText(int row, int column) const
{
	QTableWidgetItem* item = mTableWidget->item(row, column);
	return item ? item->text() : QString();
}

QTableWidget* ImportDataTypeWidget::getSimpleTableWidget(QStringList roleNames)
{
	mSimpleTableRoleNames = roleNames;
	mSimpleTableHasSources = this->hasSources();
	QTableWidget* simpleTableWidget = new QTableWidget();
	simpleTableWidget->setRowCount(0);
	simpleTableWidget->setColumnCount(this->getSimpleTableDetailsColumn()+1);
	QStringList tableHeader;
	tableHeader<<"Series num"<<"Name"<<"Num slices"<<"Slice spacing"<<"Modality"<<mSimpleTableRoleNames;
	if (mSimpleTableHasSources)
	{
		tableHeader<<"Folder";
	}
	tableHeader<<"Details";
	simpleTableWidget->setHorizontalHeaderLabels(tableHeader);
	simpleTableWidget->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
	simpleTableWidget->verticalHeader()->setVisible(false);
	simpleTableWidget->setEditTriggers(QAbstractItemView::NoEditTriggers);
	simpleTableWidget->setSelectionMode(QAbstractItemView::NoSelection);
	simpleTableWidget->setShowGrid(true);
	simpleTableWidget->setStyleSheet("QTableView {selection-background-color: #ACCEF7;}");

	for(unsigned i = 0; i < mRowData.size(); ++i)
	{
		this->addSimpleTableRow(simpleTableWidget, i);
	}
	simpleTableWidget->setMinimumHeight(getQTableWidgetSize(simpleTableWidget, 3).height());

	return simpleTableWidget;
}

void ImportDataTypeWidget::addSimpleTableRow(QTableWidget* simpleTableWidget, int rowDataIndex)
{
	int i = simpleTableWidget->rowCount();
	simpleTableWidget->setRowCount(i+1);
	int row = this->getTableRow(rowDataIndex);
	ImagePtr image = std::dynamic_pointer_cast<Image>(mRowData[rowDataIndex]);
	QString modality = image ? enum2string(image->getModality()) : QString();

	QTableWidgetItem* first = this->copySortableItem(row, mSeriesNumColumn);
	first->setData(rowDataRole, rowDataIndex);
	simpleTableWidget->setItem(i, 0, first);
	simpleTableWidget->setItem(i, 1, this->copySortableItem(row, mFilenameColumn));
	simpleTableWidget->setItem(i, 2, this->copySortableItem(row, mNumSlicesColumn));
	simpleTableWidget->setItem(i, 3, this->copySortableItem(row, mSliceSpacingColumn));
	simpleTableWidget->setItem(i, 4, new SortableItem(modality));
	for (int role = 0; role < mSimpleTableRoleNames.size(); ++role)
	{
		simpleTableWidget->setItem(i, this->getSimpleTableRoleColumn(role), this->createRoleCheckbox(mSimpleTableRoleNames[role]));
	}
	if (mSimpleTableHasSources)
	{
		simpleTableWidget->setItem(i, this->getSimpleTableRoleColumn(mSimpleTableRoleNames.size()), new SortableItem(mSources[mRowData[rowDataIndex]->getUid()]));
	}
	simpleTableWidget->setItem(i, this->getSimpleTableDetailsColumn(), new SortableItem(ImportDataTypeWidget::getDetails(mRowData[rowDataIndex])));
	simpleTableWidget->setMinimumWidth(getQTableWidgetSize(simpleTableWidget).width());
}

QTableWidgetItem* ImportDataTypeWidget::copySortableItem(int row, int column) const
{
	QTableWidgetItem* source = ((row >= 0) && (column >= 0)) ? mTableWidget->item(row, column) : NULL;
	SortableItem* retval = new SortableItem(source ? source->text() : QString());
	if (source && source->data(sortRole).isValid())
	{
		retval->setData(sortRole, source->data(sortRole));
	}
	return retval;
}

QTableWidgetItem* ImportDataTypeWidget::createRoleCheckbox(QString text) const
{
	SortableItem* retval = new SortableItem(text);
	retval->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled);
	retval->setCheckState(Qt::Unchecked);
	return retval;
}

int ImportDataTypeWidget::getSimpleTableRoleColumn(int role) const
{
	return mCheckBoxCTColumn + role;
}

int ImportDataTypeWidget::getSimpleTableDataIndex(QTableWidget* simpleTableWidget, int row) const
{
	QTableWidgetItem* item = ((row >= 0) && (row < simpleTableWidget->rowCount())) ? simpleTableWidget->item(row, 0) : NULL;
	bool hasIndex = item && item->data(rowDataRole).isValid();
	return hasIndex ? item->data(rowDataRole).toInt() : -1;
}

int ImportDataTypeWidget::findSimpleTableRow(QTableWidget* simpleTableWidget, int rowDataIndex) const
{
	int retval = -1;
	for (int row = 0; row < simpleTableWidget->rowCount(); ++row)
	{
		retval = (this->getSimpleTableDataIndex(simpleTableWidget, row) == rowDataIndex) ? row : retval;
	}
	return retval;
}

DataPtr ImportDataTypeWidget::getRowData(int rowDataIndex) const
{
	bool valid = (rowDataIndex >= 0) && (rowDataIndex < int(mRowData.size()));
	return valid ? mRowData[rowDataIndex] : DataPtr();
}

std::vector<DataPtr> ImportDataTypeWidget::getRowDatas() const
{
	return mRowData;
}

int ImportDataTypeWidget::getRowDataCount() const
{
	return int(mRowData.size());
}

int ImportDataTypeWidget::getSimpleTableDetailsColumn() const
{
	return this->getSimpleTableRoleColumn(mSimpleTableRoleNames.size()) + (mSimpleTableHasSources ? 1 : 0);
}

QString ImportDataTypeWidget::getTypeText(DataPtr data)
{
	ImagePtr image = std::dynamic_pointer_cast<Image>(data);
	bool hasModality = image && (image->getModality() != imUNKNOWN) && (image->getModality() != imCOUNT);
	return hasModality ? enum2string(image->getModality()) : data->getType();
}

void ImportDataTypeWidget::updateTypeText(Data* data)
{
	std::vector<DataPtr>::iterator iter = std::find_if(mRowData.begin(), mRowData.end(), [data](const DataPtr& row) { return row.get() == data; });
	int row = (iter != mRowData.end()) ? this->getTableRow(int(iter - mRowData.begin())) : -1;
	QTableWidgetItem* item = (row >= 0) ? mTableWidget->item(row, mTypeColumn) : NULL;
	if (item)
	{
		item->setText(ImportDataTypeWidget::getTypeText(*iter));
	}
}

QString ImportDataTypeWidget::getDetails(DataPtr data)
{
	ImagePtr image = std::dynamic_pointer_cast<Image>(data);
	QStringList parts;
	if (image)
	{
		IMAGE_SUBTYPE type = image->getImageType();
		if ((type != istUNKNOWN) && (type != istEMPTY) && (type != istCOUNT))
		{
			parts << enum2string(type);
		}
		QString summary = image->getDicomImageInfo().getSummary();
		if (!summary.isEmpty())
		{
			parts << summary;
		}
	}
	return parts.join(", ");
}

bool ImportDataTypeWidget::hasSources() const
{
	return mShowSources || !mSources.empty();
}

}//cx
