/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "cxDataGroupTreeNode.h"
#include <QIcon>
#include "cxTreeRepository.h"

namespace cx
{

DataGroupTreeNode::DataGroupTreeNode(TreeRepositoryWeakPtr repo, QString parentUid, QString name) :
	TreeNodeImpl(repo),
	mParentUid(parentUid),
	mName(name)
{
}

QString DataGroupTreeNode::createUid(QString parentUid, QString name)
{
	return QString("datagroup_%1_%2").arg(parentUid, name);
}

QVariant DataGroupTreeNode::combineVisibility(const std::vector<QVariant>& states)
{
	int count = 0;
	int shown = 0;
	int full = 0;
	for (const QVariant& state : states)
	{
		count += state.isValid() ? 1 : 0;
		shown += (state.isValid() && (state.toInt() != Qt::Unchecked)) ? 1 : 0;
		full += (state.isValid() && (state.toInt() == Qt::Checked)) ? 1 : 0;
	}
	QVariant retval;
	if (count > 0)
	{
		retval = Qt::CheckState((shown == 0) ? Qt::Unchecked : ((full == count) ? Qt::Checked : Qt::PartiallyChecked));
	}
	return retval;
}

QString DataGroupTreeNode::getUid() const
{
	return createUid(mParentUid, mName);
}

QString DataGroupTreeNode::getName() const
{
	return mName;
}

QString DataGroupTreeNode::getType() const
{
	return "datagroup";
}

TreeNodePtr DataGroupTreeNode::getParent() const
{
	TreeNodePtr retval = this->repo()->getNode(mParentUid);
	if (!retval && !mParentUid.isEmpty())
	{
		retval = this->repo()->getNode(CoordinateSystem(csDATA, mParentUid).toString());
	}
	if (!retval)
	{
		retval = this->repo()->getNode(CoordinateSystem(csREF).toString());
	}
	return retval;
}

QIcon DataGroupTreeNode::getIcon() const
{
	return QIcon(":icons/open_icon_library/document-open-7.png");
}

bool DataGroupTreeNode::isVisibleNode() const
{
	bool retval = false;
	for (const TreeNodePtr& child : this->getChildren())
	{
		retval = retval || child->isVisibleNode();
	}
	return retval;
}

std::vector<TreeNodePtr> DataGroupTreeNode::getGroupChildren() const
{
	TreeNodePtr cached = this->repo()->getNode(this->getUid());
	return cached ? cached->getVisibleChildren() : this->getVisibleChildren();
}

QVariant DataGroupTreeNode::getViewGroupVisibility(int index) const
{
	std::vector<QVariant> states;
	for (const TreeNodePtr& child : this->getGroupChildren())
	{
		states.push_back(child->getViewGroupVisibility(index));
	}
	return combineVisibility(states);
}

void DataGroupTreeNode::setViewGroupVisibility(int index, bool value)
{
	for (const TreeNodePtr& child : this->getGroupChildren())
	{
		QVariant state = child->getViewGroupVisibility(index);
		bool isShown = state.isValid() && (state.toInt() != Qt::Unchecked);
		if (isShown != value)
		{
			child->setViewGroupVisibility(index, value);
		}
	}
}

} // namespace cx
