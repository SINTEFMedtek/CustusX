/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "cxGroupTreeNode.h"

#include "cxLogger.h"
#include "cxTreeRepository.h"
#include <QIcon>

namespace cx
{


GroupTreeNode::GroupTreeNode(TreeRepositoryWeakPtr repo, QString typeName) :
	TreeNodeImpl(repo),
	mTypeName(typeName)
{

}

QString GroupTreeNode::getUid() const
{
	return QString("group_%1").arg(mTypeName);
}

QString GroupTreeNode::getName() const
{
	QString retval = QString("%1 group").arg(mTypeName);
	if (mTypeName == "tool")
	{
		retval = "Tools";
	}
	else if (mTypeName == "data")
	{
		retval = "Data";
	}
	else if (mTypeName == "space")
	{
		retval = "Coordinate spaces";
	}
	else if (mTypeName == "view")
	{
		retval = "View groups";
	}
	return retval;
}

QString GroupTreeNode::getType() const
{
	return "group";
}

bool GroupTreeNode::isVisibleNode() const
{
	if (this->repo()->getMode()!="flat")
		return false;
	return TreeNodeImpl::isVisibleNode();
}

TreeNodePtr GroupTreeNode::getParent() const
{
	if (this->repo()->getMode()!="flat")
		return TreeNodePtr();
	return this->repo()->getTopNode();
}

QIcon GroupTreeNode::getIcon() const
{
	return QIcon(":icons/open_icon_library/document-open-7.png");
}



std::shared_ptr<QWidget> GroupTreeNode::createPropertiesWidget() const
{
	QString count = QString("<p>Items: %1</p>").arg(this->getVisibleChildren().size());
	return this->createInfoLabel(QString("<b>%1</b>").arg(this->getName()) + this->getDescription() + count);
}

QString GroupTreeNode::getDescription() const
{
	QString retval;
	if (mTypeName == "tool")
	{
		retval = "<p>The tracked tools. Select a tool to see its properties. The active tool is shown in bold.</p>";
	}
	else if (mTypeName == "data")
	{
		retval = "<p>Images, streams, meshes and metrics in the patient. Double-click a data item, or press space, "
				 "to show or hide it in the active view group. Press a number key to show or hide the selected "
				 "items in that view group.</p>";
	}
	else if (mTypeName == "space")
	{
		retval = "<p>The coordinate spaces. Data are connected to a parent frame, so they move together in "
				 "registrations. Group the items <i>By coordinate space</i> in the right-click menu to see how "
				 "they are connected.</p>";
	}
	else if (mTypeName == "view")
	{
		retval = "<p>The view groups in the layout. Select a view group to set its camera and tool properties.</p>";
	}
	return retval;
}

} // namespace cx

