/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "cxTreeRepository.h"
#include <algorithm>
#include <set>
#include "cxBrowserShortcuts.h"
#include <memory>
#include "cxPatientModelService.h"
#include "cxDefinitions.h"
#include "cxData.h"
#include "cxTreeNode.h"
#include "cxDataTreeNode.h"
#include "cxDataGroupTreeNode.h"
#include "cxSpaceTreeNode.h"
#include "cxGroupTreeNode.h"
#include "cxTopTreeNode.h"
#include "cxToolTreeNode.h"
#include "cxLogger.h"
#include "cxTrackingService.h"
#include "cxActiveData.h"
#include "cxVisServices.h"
#include "cxViewServiceTreeNode.h"
#include "cxViewGroupTreeNode.h"
#include "cxViewService.h"
#include "cxViewGroupData.h"
#include "cxStringListProperty.h"
#include "cxStringProperty.h"
#include "cxWidgetTreeNode.h"
#include "cxManageClippersWidget.h"
#include "cxMetricWidget.h"
#include "cxConsoleWidget.h"

namespace cx
{

std::shared_ptr<QWidget> WidgetTypeRepository::findMetricWidget(DataPtr data)
{
	for (unsigned i=0; i<mWidgets.size(); ++i)
	{
		std::shared_ptr<SingleMetricWidget> w = std::dynamic_pointer_cast<SingleMetricWidget>(mWidgets[i]);
		if(w && w->getData() && data && w->getData()->getUid() == data->getUid())
			return w;
	}
	return std::shared_ptr<QWidget>();
}

void WidgetTypeRepository::add(std::shared_ptr<QWidget> widget)
{
	mWidgets.push_back(widget);
}

//---------------------------------------------------------
//---------------------------------------------------------
//---------------------------------------------------------

TreeRepositoryPtr TreeRepository::create(XmlOptionFile options, VisServicesPtr services, BrowserConfig config)
{
	TreeRepositoryPtr retval(new TreeRepository(options, services, config));
	retval->mSelf = retval;
	retval->insertTopNode();
	return retval;
}

TreeRepository::TreeRepository(XmlOptionFile options, VisServicesPtr services, BrowserConfig config) :
	mInvalid(true),
	mServices(services),
	mOptions(options),
	mConfig(config)
{
	this->createVisibilityProperty();

	mWidgetTypeRepository.reset(new WidgetTypeRepository());

	this->startListen();
}

void TreeRepository::createVisibilityProperty()
{
	QStringList allNodeTypes = QStringList() << "image" << "model" << "metric" << "data" << "tool"
											 << "view" << "clipper" << "metrictools" << "console";
	QStringList defaultNodeTypes = allNodeTypes;
	defaultNodeTypes.removeAll("clipper");
	mVisibilityProperty = StringListProperty::initialize("visible_item_types",
														"Item types",
														"Select which types of items to list",
														defaultNodeTypes,
														allNodeTypes,
														 mOptions.getElement());
	std::map<QString, QString> names;
	names["image"] = "Images";
	names["model"] = "Models";
	names["metric"] = "Metrics";
	names["data"] = "Streams and other data";
	names["tool"] = "Tools";
	names["view"] = "View groups";
	names["clipper"] = "Clippers";
	names["metrictools"] = "Metric tools";
	names["console"] = "Console";
	mVisibilityProperty->setDisplayNames(names);
	connect(mVisibilityProperty.get(), &StringListProperty::changed, this, &TreeRepository::invalidate);
}

TreeRepository::~TreeRepository()
{
	this->stopListen();
}

void TreeRepository::update()
{
	if (mInvalid)
		this->rebuild();
	mInvalid = true;
}

void TreeRepository::invalidate()
{
	mInvalid = true;
	emit invalidated();
}

void TreeRepository::startListen()
{
	connect(this->getServices()->patient().get(), &PatientModelService::patientChanged, this, &TreeRepository::loaded);
	connect(this->getServices()->patient().get(), &PatientModelService::dataAddedOrRemoved, this, &TreeRepository::invalidate);
	connect(this->getServices()->tracking().get(), &TrackingService::stateChanged, this, &TreeRepository::loaded);
	connect(this->getServices()->patient()->getActiveData().get(), &ActiveData::activeDataChanged, this, &TreeRepository::onChanged);
	for (unsigned i=0; i<this->getServices()->view()->groupCount(); ++i)
	{
		connect(this->getServices()->view()->getGroup(i).get(), &ViewGroupData::dataViewPropertiesChanged, this, &TreeRepository::onChanged);
	}
}

void TreeRepository::stopListen()
{
	disconnect(this->getServices()->patient().get(), &PatientModelService::patientChanged, this, &TreeRepository::loaded);
	disconnect(this->getServices()->patient().get(), &PatientModelService::dataAddedOrRemoved, this, &TreeRepository::invalidate);
	disconnect(this->getServices()->tracking().get(), &TrackingService::stateChanged, this, &TreeRepository::loaded);
	disconnect(this->getServices()->patient()->getActiveData().get(), &ActiveData::activeDataChanged, this, &TreeRepository::onChanged);
	for (unsigned i=0; i<this->getServices()->view()->groupCount(); ++i)
	{
		disconnect(this->getServices()->view()->getGroup(i).get(), &ViewGroupData::dataViewPropertiesChanged, this, &TreeRepository::onChanged);
	}
}

std::vector<TreeNodePtr> TreeRepository::getNodes()
{
	return mNodes;
}

TreeNodePtr TreeRepository::getNode(QString uid)
{
	for (unsigned i=0; i<mNodes.size(); ++i)
	{
		if (mNodes[i]->getUid()==uid)
			return mNodes[i];
	}
	return TreeNodePtr();
}

TreeNodePtr TreeRepository::getTopNode()
{
	std::vector<TreeNodePtr> all = this->getNodes();
	for (unsigned i=0; i<all.size(); ++i)
		if (all[i]->getUid() == "node::invisible_top")
			return all[i];
	CX_LOG_CHANNEL_DEBUG("CA") << "invalid tree - did not find top node";
	return TreeNodePtr();
}

VisServicesPtr TreeRepository::getServices()
{
	return mServices;
}

WidgetTypeRepositoryPtr TreeRepository::getWidgetTypeRepository()
{
	return mWidgetTypeRepository;
}

QStringList TreeRepository::getVisibleNodeTypes() const
{
	return mVisibilityProperty->getValue();
}

QStringList TreeRepository::getAllNodeTypes() const
{
	return mVisibilityProperty->getValueRange();
}

void TreeRepository::insertTopNode()
{
	this->appendNode(new TopTreeNode(mSelf));
}

void TreeRepository::rebuild()
{
	for (unsigned i=0; i<mNodes.size(); ++i)
		disconnect(mNodes[i].get(), &TreeNode::changed, this, &TreeRepository::onChanged);
	mNodes.clear();

	this->insertTopNode();
	this->insertSpaceNode(CoordinateSystem(csREF));

	std::map<QString, DataPtr> source = this->getServices()->patient()->getDatas();
	std::vector<DataPtr> sorted = this->getSortedData(source);
	for (const DataPtr& data : sorted)
	{
		this->insertDataNode(data);
	}
	for (const DataPtr& data : sorted)
	{
		this->insertDataGroupNode(data);
	}
	for (std::map<QString, DataPtr>::const_iterator iter = source.begin(); iter != source.end(); ++iter)
	{
		QString space = iter->second->getParentSpace();
		if (space.isEmpty())
			continue;
		if (source.count(space))
			continue;
		this->insertSpaceNode(CoordinateSystem(csDATA, space));
	}
	if (!mConfig.dataOnly)
	{
		this->insertNonDataNodes();
	}
}

void TreeRepository::insertNonDataNodes()
{
	this->insertSpaceNode(CoordinateSystem(csPATIENTREF));

	std::map<QString, ToolPtr> tools = this->getServices()->tracking()->getTools();
	for (std::map<QString, ToolPtr>::const_iterator iter = tools.begin(); iter != tools.end(); ++iter)
	{
		this->insertToolNode(iter->second);
	}

	this->insertGroupNode("view");
	for (unsigned i=0; i<this->getServices()->view()->groupCount(); ++i)
	{
		this->appendNode(new ViewGroupTreeNode(mSelf, i));
	}
	this->insertWidgetNodes();
}

bool TreeRepository::isListed(DataPtr data) const
{
	return data && (!mConfig.dataFilter || mConfig.dataFilter(data));
}

void TreeRepository::insertDataGroupNode(DataPtr data)
{
	QString group = (mConfig.dataGroup && this->isListed(data)) ? mConfig.dataGroup(data) : QString();
	if (!group.isEmpty())
	{
		this->appendNode(new DataGroupTreeNode(mSelf, data->getParentSpace(), group));
	}
}

TreeNodePtr TreeRepository::getDataGroupNode(DataPtr data)
{
	QString group = (mConfig.dataGroup && data) ? mConfig.dataGroup(data) : QString();
	return group.isEmpty() ? TreeNodePtr() : this->getNode(DataGroupTreeNode::createUid(data->getParentSpace(), group));
}

std::vector<DataPtr> TreeRepository::getSortedData(const std::map<QString, DataPtr>& source) const
{
	std::vector<DataPtr> retval;
	std::set<QString> parents;
	for (std::map<QString, DataPtr>::const_iterator iter = source.begin(); iter != source.end(); ++iter)
	{
		retval.push_back(iter->second);
		if (this->isListed(iter->second))
		{
			parents.insert(iter->second->getParentSpace());
		}
	}
	std::stable_sort(retval.begin(), retval.end(), [&parents](const DataPtr& a, const DataPtr& b)
	{
		return BrowserShortcuts::isSortedBefore(parents.count(a->getUid()) > 0, a->getType(), a->getName(),
												parents.count(b->getUid()) > 0, b->getType(), b->getName());
	});
	return retval;
}

void TreeRepository::insertWidgetNodes()
{
	VisServicesPtr services = this->getServices();
	WidgetTypeRepositoryPtr widgets = mWidgetTypeRepository;
	this->appendNode(new WidgetTreeNode(mSelf, "clipper", "Clippers", QIcon(":/icons/cut.png"), [=]()
	{
		return widgets->findOrCreate<ClippingPropertiesWidget>([=]() { return new ClippingPropertiesWidget(services, NULL); });
	}));
	this->appendNode(new WidgetTreeNode(mSelf, "metrictools", "Metric tools", QIcon(":/icons/metric.png"), [=]()
	{
		return widgets->findOrCreate<MetricWidget>([=]() { return new MetricWidget(services, NULL); });
	}));
	this->appendNode(new WidgetTreeNode(mSelf, "console", "Console", QIcon(":/icons/message_levels/dialog-information-4.png"), [=]()
	{
		return widgets->findOrCreate<ConsoleWidget>([=]() { return new ConsoleWidget(NULL, "browser_console", "Console"); });
	}));
}

void TreeRepository::insertGroupNode(QString groupname)
{
	if (this->getNodeForGroup(groupname))
		return;
	if (groupname=="view")
		this->appendNode(new ViewServiceTreeNode(mSelf));
	else
		this->appendNode(new GroupTreeNode(mSelf, groupname));
}

TreeNodePtr TreeRepository::getNodeForGroup(QString groupname)
{
	return this->getNode(QString("group_%1").arg(groupname));
}

void TreeRepository::insertToolNode(ToolPtr tool)
{
	if (this->getNode(tool->getUid()))
		return;
	this->appendNode(new ToolTreeNode(mSelf, tool));
}

void TreeRepository::insertDataNode(DataPtr data)
{
	if (this->getNode(data->getUid()))
		return;

	this->appendNode(new DataTreeNode(mSelf, data));

}

void TreeRepository::appendNode(TreeNode* rawNode)
{
	TreeNodePtr bnode(rawNode);
	TreeNodePtr node(new CachedTreeNode(bnode));

	if (!this->getNode(node->getUid()))
	{
		// TODO need a more detailed change policy: invalidate only when parent/childe
		// structure is changed.
		connect(node.get(), &TreeNode::changed, this, &TreeRepository::onChanged);
		mNodes.push_back(node);
	}
}

void TreeRepository::onChanged()
{
	TreeNode* node = dynamic_cast<TreeNode*>(sender());
	emit changed(node);
}

void TreeRepository::insertSpaceNode(CoordinateSystem space)
{
	if (this->getNode(space.toString()) || this->getNode(space.mRefObject))
		return;
	this->appendNode(new SpaceTreeNode(mSelf, space));
}


} // namespace cx
