/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "cxDataTreeNode.h"
#include "cxRegistrationTransform.h"
#include <QRegularExpression>
#include "cxTrackedStream.h"
#include "cxTool.h"
#include "cxStreamPropertiesWidget.h"
#include "cxDataBasicInfoWidget.h"
#include <memory>
#include <set>
#include "cxPatientModelService.h"
#include "cxDefinitions.h"
#include "cxData.h"
#include "cxTreeRepository.h"
#include "cxLogger.h"
#include "cxDataMetric.h"
#include "cxActiveData.h"
#include "cxViewService.h"
#include "cxViewGroupData.h"
#include "cxVisServices.h"
#include <QFont>
#include "cxNavigation.h"
#include "cxBrowserShortcuts.h"
#include <QLabel>
#include "cxMesh.h"
#include "cxMeshInfoWidget.h"
#include "cxImagePropertiesWidget.h"
#include "cxImage.h"
#include "cxSelectDataStringProperty.h"
#include "cxDataMetric.h"
#include "cxMetricUtilities.h"
#include "cxNullDeleter.h"

namespace cx
{


DataTreeNode::DataTreeNode(TreeRepositoryWeakPtr repo, DataPtr data) :
	TreeNodeImpl(repo), mData(data), mParentSpace(data->getParentSpace())
{
	// Not connected to Data::transformChanged: it fires on every position change for metrics.
	connect(mData.get(), &Data::propertiesChanged, this, &TreeNode::changed);
	connect(mData->get_rMd_History().get(), &RegistrationHistory::currentChanged, this, &DataTreeNode::onRegistrationChanged);
	TrackedStreamPtr stream = std::dynamic_pointer_cast<TrackedStream>(mData);
	if (stream)
	{
		connect(stream.get(), &TrackedStream::liveChanged, this, &TreeNode::changed);
		connect(stream.get(), &TrackedStream::newTool, this, &DataTreeNode::onStreamToolChanged);
	}
}

void DataTreeNode::onStreamToolChanged()
{
	TreeRepositoryPtr repository = this->repo();
	if (repository)
	{
		repository->invalidate();
	}
}

void DataTreeNode::onRegistrationChanged()
{
	TreeRepositoryPtr repository = this->repo();
	if (repository && (mData->getParentSpace() != mParentSpace))
	{
		mParentSpace = mData->getParentSpace();
		repository->invalidate();
	}
}

DataTreeNode::~DataTreeNode()
{
}

QString DataTreeNode::getUid() const
{
	return mData->getUid();
}

QString DataTreeNode::getName() const
{
	return mData->getName();
}

QString DataTreeNode::getType() const
{
	return "data";
}

bool DataTreeNode::isVisibleNode() const
{
	QString itemType = "data";
	if (std::dynamic_pointer_cast<Mesh>(mData))
	{
		itemType = "model";
	}
	else if (std::dynamic_pointer_cast<Image>(mData))
	{
		itemType = "image";
	}
	else if (std::dynamic_pointer_cast<DataMetric>(mData))
	{
		itemType = "metric";
	}
	return this->repo()->getVisibleNodeTypes().contains(itemType) && this->repo()->isListed(mData);
}

TreeNodePtr DataTreeNode::getParent() const
{
	TrackedStreamPtr stream = std::dynamic_pointer_cast<TrackedStream>(mData);
	ToolPtr probe = stream ? stream->getProbeTool() : ToolPtr();
	TreeNodePtr retval = probe ? this->repo()->getNode(probe->getUid()) : TreeNodePtr();
	bool inCycle = !retval && this->isInParentCycle();
	if (!retval && !inCycle)
	{
		retval = this->repo()->getDataGroupNode(mData);
	}
	if (!retval && (mData->getParentSpace().isEmpty() || inCycle))
	{
		retval = this->repo()->getNode(CoordinateSystem(csREF).toString());
	}
	else if (!retval)
	{
		retval = this->repo()->getNode(mData->getParentSpace());
		if (!retval)
		{
			retval = this->repo()->getNode(CoordinateSystem(csDATA, mData->getParentSpace()).toString());
		}
	}
	return retval;
}

bool DataTreeNode::isInParentCycle() const
{
	std::set<QString> visited;
	DataPtr current = mData;
	while (current && !visited.count(current->getUid()))
	{
		visited.insert(current->getUid());
		current = this->getServices()->patient()->getData(current->getParentSpace());
	}
	return current && (current->getUid() == mData->getUid());
}

void DataTreeNode::activate()
{
	this->getServices()->patient()->getActiveData()->setActive(mData);
}

QIcon DataTreeNode::getIcon() const
{
	DataMetricPtr metric = std::dynamic_pointer_cast<DataMetric>(mData);
	if (metric)
		return this->addBackgroundColorToIcon(mData->getIcon(), metric->getColor());
	return mData->getIcon();
}

QVariant DataTreeNode::getColor() const
{
	DataMetricPtr metric = std::dynamic_pointer_cast<DataMetric>(mData);
	if (metric)
		return metric->getColor();
	MeshPtr mesh = std::dynamic_pointer_cast<Mesh>(mData);
	if (mesh)
		return mesh->getColor();
	return QVariant();
}

bool DataTreeNode::isColorEditable() const
{
	return std::dynamic_pointer_cast<DataMetric>(mData) || std::dynamic_pointer_cast<Mesh>(mData);
}

void DataTreeNode::setColor(QColor color)
{
	DataMetricPtr metric = std::dynamic_pointer_cast<DataMetric>(mData);
	MeshPtr mesh = std::dynamic_pointer_cast<Mesh>(mData);
	if (metric)
	{
		metric->setColor(color);
	}
	else if (mesh)
	{
		mesh->setColor(color);
	}
}

QVariant DataTreeNode::getFont() const
{
	QVariant retval;
	QString sameType = QString("^%1$").arg(QRegularExpression::escape(mData->getType()));
	if (this->getServices()->patient()->getActiveData()->getActiveUsingRegexp(sameType) == mData)
	{
		QFont font;
		font.setBold(true);
		retval = font;
	}
	return retval;
}

bool DataTreeNode::isDefaultExpanded() const
{
	bool hasChildData = false;
	for (const TreeNodePtr& child : this->getChildren())
	{
		hasChildData = hasChildData || (child->getType() == "data");
	}
	return hasChildData;
}

void DataTreeNode::remove()
{
	this->getServices()->patient()->removeData(mData->getUid());
}

QVariant DataTreeNode::getViewGroupVisibility(int index) const
{
	DataViewProperties props = this->getServices()->view()->getGroup(index)->getProperties(mData->getUid());
	if (props.empty())
		return Qt::CheckState(0);
	if ((props.hasVolume3D() || props.hasSlice3D()) && props.hasSlice2D())
		return Qt::CheckState(2);
	return Qt::CheckState(1);
}

void DataTreeNode::setViewGroupVisibility(int index, bool value)
{
	ViewGroupDataPtr group = this->getServices()->view()->getGroup(index);
	bool wasEmpty = group->getData().empty();
	if (value)
		group->setProperties(mData->getUid(), DataViewProperties::createDefault());
	else
		group->setProperties(mData->getUid(), DataViewProperties());
	if (BrowserShortcuts::shouldFocusViewGroup(value, wasEmpty))
	{
		Navigation::focusViewGroup(this->getServices()->view(), index);
	}
}

std::shared_ptr<QWidget> DataTreeNode::createPropertiesWidget() const
{
	WidgetTypeRepositoryPtr wrepo = this->repo()->getWidgetTypeRepository();

	if (std::dynamic_pointer_cast<Mesh>(mData))
	{
		std::shared_ptr<AllMeshPropertiesWidget> widget = wrepo->find<AllMeshPropertiesWidget>();
		if (!widget)
		{
			StringPropertySelectMeshPtr meshSelector = StringPropertySelectMesh::New(this->getServices()->patient());
			widget.reset( new AllMeshPropertiesWidget(meshSelector,
											 this->getServices(),
											 NULL));
			wrepo->add(widget);
		}
		widget->getSelector()->setValue(mData->getUid());
		return widget;
	}
	if (std::dynamic_pointer_cast<Image>(mData))
	{
		std::shared_ptr<ImagePropertiesWidget> widget = wrepo->find<ImagePropertiesWidget>();
		if (!widget)
		{
			widget.reset (new ImagePropertiesWidget(this->getServices(), NULL));
			wrepo->add(widget);
		}
		return widget;
	}
	if(std::dynamic_pointer_cast<DataMetric>(mData))
	{
		std::shared_ptr<QWidget> widget = wrepo->findMetricWidget(mData);
		if(!widget)
		{
			MetricUtilities utilities(this->getServices());
			widget.reset(utilities.createMetricWidget(mData));
			wrepo->add(widget);
		}
		return widget;

	}
	if (std::dynamic_pointer_cast<TrackedStream>(mData))
	{
		std::shared_ptr<StreamPropertiesWidget> widget = wrepo->find<StreamPropertiesWidget>();
		if (!widget)
		{
			widget.reset(new StreamPropertiesWidget(this->getServices()->patient(), this->getServices()->view(), NULL));
			wrepo->add(widget);
		}
		widget->setStream(mData->getUid());
		return widget;
	}
	DataBasicInfoWidget* info = new DataBasicInfoWidget(this->getServices()->patient(), NULL);
	info->setData(mData);
	return std::shared_ptr<QWidget>(info);
}


} // namespace cx
