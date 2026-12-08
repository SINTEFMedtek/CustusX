#include "cxTreeItemModel.h"


#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QStringList>
#include <QVBoxLayout>
#include "cxPatientModelService.h"
#include "cxViewService.h"
#include "cxVisServices.h"
#include "cxRep.h"
#include "cxViewGroupData.h"
#include "cxTypeConversions.h"
#include "cxTreeRepository.h"
#include "cxLogger.h"
#include <QVariant>
#include "cxStringListProperty.h"

namespace cx
{


TreeItemModel::TreeItemModel(XmlOptionFile options, VisServicesPtr services, QObject* parent, BrowserConfig config) :
	QAbstractItemModel(parent),
	mServices(services),
	mOptions(options)
{
	mSelectionModel = NULL;
	mNameIndex = 1;
	mColorIndex = 0;
	mViewGroupIndex = 2;
	mViewGroupCount = 3;
	mActivateCurrent = true;

	this->createShowColumnsProperty(config.columns);
	this->onShowColumnsChanged();

	mRepository = TreeRepository::create(options.descend("repository"), services, config);
	connect(mRepository.get(), &TreeRepository::invalidated, this, &TreeItemModel::beginResetModel);
	connect(mRepository.get(), &TreeRepository::loaded, this, &TreeItemModel::loaded);
	connect(mRepository.get(), &TreeRepository::changed, this, &TreeItemModel::onRepositoryChanged);
}

void TreeItemModel::onRepositoryChanged(TreeNode* node)
{
	int lastColumn = std::max(mColumnCount - 1, 0);
	QModelIndex first = node ? this->indexFromItem(node, 0) : QModelIndex();
	QModelIndex last = node ? this->indexFromItem(node, lastColumn) : QModelIndex();
	if (first.isValid() && last.isValid())
	{
		emit dataChanged(first, last);
	}
	else if (!node)
	{
		emit layoutAboutToBeChanged();
		emit layoutChanged();
	}
}

QModelIndex TreeItemModel::indexFromItem(TreeNode* item, int column) const
{
	QModelIndex retval;
	TreeNodePtr parent = item->getVisibleParent();
	std::vector<TreeNodePtr> siblings = parent ? parent->getVisibleChildren() : std::vector<TreeNodePtr>();
	for (unsigned row = 0; (row < siblings.size()) && !retval.isValid(); ++row)
	{
		if (siblings[row].get() == item)
		{
			retval = this->createIndex(row, column, item);
		}
	}
	return retval;
}


void TreeItemModel::update()
{
	this->beginResetModel();
	mRepository->update();
	this->endResetModel();
}

void TreeItemModel::createShowColumnsProperty(QStringList defaultColumns)
{
	QStringList range = QStringList() << "color";
	std::map<QString, QString> names;
	names["color"] = "Color";
	for (unsigned i = 0; i < std::max<unsigned>(4, mServices->view()->groupCount()); ++i)
	{
		range << QString("vg%1").arg(i);
		names[QString("vg%1").arg(i)] = QString("View Group %1").arg(i);
	}
	QStringList defvals = defaultColumns.isEmpty() ? (QStringList() << "color" << "vg0" << "vg1" << "vg2" << "vg3") : defaultColumns;

	mShowColumnsProperty = StringListProperty::initialize("visible_columns",
														"Columns",
														"Select visible columns",
														defvals,
														range,
														 mOptions.getElement());
	mShowColumnsProperty->setDisplayNames(names);
	connect(mShowColumnsProperty.get(), &Property::changed, this, &TreeItemModel::onShowColumnsChanged);
}

void TreeItemModel::onShowColumnsChanged()
{
	this->beginResetModel();

	int none = 1000;
	QStringList cols = mShowColumnsProperty->getValue();

	mColumnCount = 0;
	mNameIndex = mColumnCount++;
	mColorIndex = cols.contains("color") ? mColumnCount++ : none;
	mViewGroupCount = 0;
	while (cols.contains(QString("vg%1").arg(mViewGroupCount)))
		++mViewGroupCount;
	mViewGroupIndex = (mViewGroupCount>0) ? mColumnCount : none;
	mColumnCount += mViewGroupCount;

	this->endResetModel();
}


void TreeItemModel::setSelectionModel(QItemSelectionModel* selectionModel)
{
	mSelectionModel = selectionModel;
	connect(mSelectionModel, &QItemSelectionModel::currentChanged,
			this, &TreeItemModel::currentItemChangedSlot);
}

TreeItemModel::~TreeItemModel()
{
}

void TreeItemModel::currentItemChangedSlot(const QModelIndex& current, const QModelIndex& previous)
{
	TreeNode *item = this->itemFromIndex(current);
	if (item && mActivateCurrent)
	{
		item->activate();
	}
	if (item)
	{
		emit currentItemChanged();
	}
}

void TreeItemModel::setActivateCurrent(bool on)
{
	mActivateCurrent = on;
}

TreeNodePtr TreeItemModel::getCurrentItem()
{
	QModelIndex mi = mSelectionModel->currentIndex();
	return this->getNodeFromIndex(mi);
}

TreeNodePtr TreeItemModel::getNodeFromIndex(const QModelIndex& index)
{
	TreeNode *item = this->itemFromIndex(index);
	if (!item)
		return TreeNodePtr();
	return mRepository->getNode(item->getUid());
}

TreeNode* TreeItemModel::itemFromIndex(const QModelIndex& index) const
{
	if (!index.isValid())
		return mRepository->getTopNode().get();
	else
		return static_cast<TreeNode*>(index.internalPointer());
}

int TreeItemModel::columnCount(const QModelIndex& parent) const
{
	if (parent.isValid() && (parent.column() != mNameIndex)) // ignore for all but first column
		return 0;
	return mColumnCount;
}

int TreeItemModel::rowCount(const QModelIndex& parent) const
{
	if (parent.isValid() && (parent.column() != mNameIndex)) // ignore for all but first column
		return 0;
	TreeNode *parentItem = this->itemFromIndex(parent);
	return parentItem->getVisibleChildren().size();
}

QVariant TreeItemModel::data(const QModelIndex& index, int role) const
{
	if (role==Qt::DisplayRole)
	{
		if (index.column()==mNameIndex)
		{
			TreeNode *item = this->itemFromIndex(index);
			return item->getName();
		}
	}
	if (role==Qt::CheckStateRole)
	{
		if (this->isViewGroupColumn(index.column()))
		{
			TreeNode *item = this->itemFromIndex(index);
			return item->getViewGroupVisibility(this->viewGroupFromColumn(index.column()));
		}
	}
	if (role==Qt::ToolTipRole || role==Qt::StatusTipRole)
	{
		return this->getToolTip(this->itemFromIndex(index), index.column());
	}
	if (role==Qt::DecorationRole)
	{
		TreeNode *item = this->itemFromIndex(index);
		if (index.column()==mNameIndex)
			return item->getIcon();
		if (index.column()==mColorIndex)
		{
			if (item->getColor().canConvert<QColor>())
					return this->getColorIcon(item->getColor().value<QColor>());
		}
	}
	if (role==Qt::FontRole)
	{
		if (index.column()==mNameIndex)
		{
			TreeNode *item = this->itemFromIndex(index);
			return item->getFont();
		}
	}
	if (role==Qt::ForegroundRole)
	{
		if (index.column()==mNameIndex)
		{
			TreeNode *item = this->itemFromIndex(index);
			{
				QVariant color = item->getColor();
				if (color.canConvert<QColor>())
				{
					QColor oldColor = color.value<QColor>().toHsv();
					QColor newColor = this->adjustColorToContrastWithWhite(oldColor);
					return newColor;
				}
			}
		}
	}
	return QVariant();
}


bool TreeItemModel::setData(const QModelIndex& index, const QVariant& value, int role)
{
	if (role==Qt::CheckStateRole)
	{
		if (this->isViewGroupColumn(index.column()))
		{
			TreeNode *item = this->itemFromIndex(index);
			emit viewGroupAboutToChange(this->viewGroupFromColumn(index.column()), item->getUid());
			item->setViewGroupVisibility(this->viewGroupFromColumn(index.column()), value.value<int>());
		}
		return true;
	}
	return false;
}

Qt::ItemFlags TreeItemModel::flags(const QModelIndex& index) const
{
	if (index.column()>0)
		return Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable;
	else
		return Qt::ItemIsEnabled | Qt::ItemIsSelectable;
}

bool TreeItemModel::isViewGroupColumn(int col) const
{
	return ( (0<=(col-mViewGroupIndex))
			&&
			((col-mViewGroupIndex) < mViewGroupCount)
			);
}
QVariant TreeItemModel::getToolTip(TreeNode* item, int column) const
{
	QVariant retval;
	if (column == mNameIndex)
	{
		retval = QString("%1 of type %2").arg(item->getName(), item->getType());
	}
	else if (this->isViewGroupColumn(column))
	{
		retval = QString("Show %1 in view group %2 (key %2)").arg(item->getName(), QString::number(this->viewGroupFromColumn(column)));
	}
	else if (this->isColorColumn(column) && item->isColorEditable())
	{
		retval = QString("Click to change the color of %1").arg(item->getName());
	}
	return retval;
}

bool TreeItemModel::isColorColumn(int col) const
{
	return (col >= 0) && (col == mColorIndex);
}

int TreeItemModel::viewGroupFromColumn(int col) const
{
	return (col-mViewGroupIndex);
}

QVariant TreeItemModel::headerData(int section, Qt::Orientation orientation, int role) const
{
	QVariant retval;
	if ((orientation == Qt::Horizontal) && (role == Qt::DisplayRole))
	{
		retval = this->getHeaderText(section);
	}
	if ((orientation == Qt::Horizontal) && (role == Qt::ToolTipRole) && this->isViewGroupColumn(section))
	{
		int group = this->viewGroupFromColumn(section);
		QString active = (group == this->getActiveViewGroup()) ? " (active)" : "";
		retval = QString("Visibility in view group %1%2.\n"
						 "Click here to make it the active view group.\n"
						 "Toggle the selected items with key %1, or with space/double-click for the active view group.")
				.arg(group).arg(active);
	}
	if ((orientation == Qt::Horizontal) && (role == Qt::FontRole) && this->isViewGroupColumn(section)
			&& (this->viewGroupFromColumn(section) == this->getActiveViewGroup()))
	{
		QFont font;
		font.setBold(true);
		retval = font;
	}
	return retval;
}

QVariant TreeItemModel::getHeaderText(int section) const
{
	QVariant retval;
	if (section==mNameIndex)
	{
		retval = "    Item";
	}
	else if (section==mColorIndex)
	{
		retval = "";
	}
	else if (this->isViewGroupColumn(section))
	{
		retval = QString("V%1").arg(this->viewGroupFromColumn(section));
	}
	return retval;
}

int TreeItemModel::getViewGroupForColumn(int column) const
{
	return this->isViewGroupColumn(column) ? this->viewGroupFromColumn(column) : -1;
}

bool TreeItemModel::hasViewGroupColumn(int group) const
{
	return (group >= 0) && (group < mViewGroupCount);
}

int TreeItemModel::getActiveViewGroup() const
{
	int retval = mServices->view()->getActiveGroupId();
	if (retval < 0)
	{
		retval = 0;
	}
	return retval;
}

void TreeItemModel::onActiveViewGroupChanged()
{
	if (mColumnCount > 0)
	{
		emit headerDataChanged(Qt::Horizontal, 0, mColumnCount-1);
	}
}

QModelIndex TreeItemModel::index(int row, int column, const QModelIndex& parent) const
{
	TreeNode *parentItem = this->itemFromIndex(parent);
	std::vector<TreeNodePtr> children = parentItem->getVisibleChildren();
	if (row < children.size())
	{
		return createIndex(row, column, children[row].get());
	}
	else
	{
		return QModelIndex();
	}
}

QModelIndex TreeItemModel::parent(const QModelIndex& index) const
{
	TreeNode *childItem = this->itemFromIndex(index);

	if (!childItem)
		return QModelIndex();

	TreeNode *parentItem = childItem->getVisibleParent().get();

	if (parentItem == mRepository->getTopNode().get())
		return QModelIndex();

	// find row of parent within grandparent
	TreeNodePtr grandParent = parentItem->getVisibleParent();
	int row = 0;
	if (grandParent)
	{
		std::vector<TreeNodePtr> parentSiblings = grandParent->getVisibleChildren();
		for (row=0; row<parentSiblings.size(); ++row)
			if (parentItem==parentSiblings[row].get())
				break;
	}

	return createIndex(row, mNameIndex, parentItem);
}

QIcon TreeItemModel::getColorIcon(QColor color) const
{
	QImage image(QSize(128,128), QImage::Format_RGBA8888);
	QPainter painter(&image);
	painter.fillRect(image.rect(), QColor("white"));
	painter.setBrush(QBrush(color));
	painter.drawRoundedRect(image.rect(), 75, 75, Qt::RelativeSize);
	return QIcon(QPixmap::fromImage(image));
}

QColor TreeItemModel::adjustColorToContrastWithWhite(QColor color) const
{
	// use some tricks in HSV space to get contrasting colors while
	// keeping the original color as much as possible.
	// for colors: strengthen the saturation: s' = s+(1-s)/2
	// for for grayscale: lower value, or give up for whites:
	//           if s<0.1: v = max(0.7, v)
	double h = color.hueF();
	double s = color.hsvSaturationF();
	double v = color.valueF();

	double isChromatic = s > 0.1; // our definition
	if (isChromatic)
	{
		s = s+(1.0-s)/2;
	}
	else
	{
		v = std::min(0.6, v);
	}

	return QColor::fromHsvF(h,s,v);
}


}//end namespace cx

