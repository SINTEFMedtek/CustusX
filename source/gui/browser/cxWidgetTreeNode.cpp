/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "cxWidgetTreeNode.h"
#include "cxTreeRepository.h"

namespace cx
{

WidgetTreeNode::WidgetTreeNode(TreeRepositoryWeakPtr repo, QString type, QString name, QIcon icon,
							   std::function<std::shared_ptr<QWidget>()> getWidget) :
	TreeNodeImpl(repo),
	mType(type),
	mName(name),
	mIcon(icon),
	mGetWidget(getWidget)
{
}

QString WidgetTreeNode::getUid() const
{
	return QString("widget_%1").arg(mType);
}

QString WidgetTreeNode::getName() const
{
	return mName;
}

QString WidgetTreeNode::getType() const
{
	return mType;
}

TreeNodePtr WidgetTreeNode::getParent() const
{
	return this->repo()->getTopNode();
}

QIcon WidgetTreeNode::getIcon() const
{
	return mIcon;
}

std::shared_ptr<QWidget> WidgetTreeNode::createPropertiesWidget() const
{
	return mGetWidget();
}

} // namespace cx
