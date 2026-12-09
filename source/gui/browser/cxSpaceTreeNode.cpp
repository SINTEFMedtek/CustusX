/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "cxSpaceTreeNode.h"
#include <QRegularExpression>
#include "cxLogger.h"
#include "cxTreeRepository.h"
#include <QIcon>
#include "cxVisServices.h"
#include "cxPatientModelService.h"
#include "cxTrackingService.h"
#include "cxData.h"

namespace cx
{


SpaceTreeNode::SpaceTreeNode(TreeRepositoryWeakPtr repo, CoordinateSystem space) :
	TreeNodeImpl(repo),
	mSpace(space)
{

}

QString SpaceTreeNode::getUid() const
{
	return mSpace.toString();
}

QString SpaceTreeNode::getName() const
{
	QString retval = this->isRegistrationFrame() ? QString("Registered together (%1)").arg(mSpace.mRefObject) : QString("Missing parent: %1").arg(mSpace.mRefObject);
	if (mSpace.mId == csREF)
	{
		retval = "Reference space";
	}
	else if (mSpace.mId == csPATIENTREF)
	{
		retval = "Patient reference";
	}
	return retval;
}

QString SpaceTreeNode::getType() const
{
	return "space";
}

bool SpaceTreeNode::isVisibleNode() const
{
	bool retval = !this->repo()->getConfig().dataOnly;
	if (retval && (mSpace.mId == csPATIENTREF))
	{
		retval = this->repo()->getVisibleNodeTypes().contains("tool");
	}
	return retval;
}

TreeNodePtr SpaceTreeNode::getParent() const
{
	if (mSpace.mId == csREF)
	{
		return this->repo()->getTopNode();
	}
	if (mSpace.mId == csPATIENTREF)
	{
		return this->repo()->getNode(CoordinateSystem(csREF).toString());
	}
	else if (mSpace.mId == csDATA)
	{
		return this->repo()->getNode(CoordinateSystem(csREF).toString());
	}
	else
	{
		CX_LOG_CHANNEL_DEBUG("CA") << "TBD: Not implemented";
		return TreeNodePtr();
	}
}

QIcon SpaceTreeNode::getIcon() const
{
	if (mSpace.mId == csREF)
	{
		return QIcon(":/icons/space_reference.png");
	}
	if (mSpace.mId == csPATIENTREF)
	{
		return QIcon(":/icons/space_patient_reference.png");
	}
	else
	{
		return QIcon(":/icons/space_generic.png");
	}
}



std::shared_ptr<QWidget> SpaceTreeNode::createPropertiesWidget() const
{
	return this->createInfoLabel(this->getDescription() + this->getDataInSpace());
}

bool SpaceTreeNode::isRegistrationFrame() const
{
	static const QRegularExpression frame("^frame_\\d+$");
	return (mSpace.mId == csDATA) && frame.match(mSpace.mRefObject).hasMatch();
}

QString SpaceTreeNode::getDescription() const
{
	QString retval;
	if (mSpace.mId == csREF)
	{
		retval = "<b>Reference space</b><p>The common space that data and tools are placed in. "
				 "Data without a parent frame belong here.</p>";
	}
	else if (mSpace.mId == csPATIENTREF)
	{
		ToolPtr reference = this->getServices()->tracking()->getReferenceTool();
		QString toolName = reference ? reference->getName() : QString("none");
		retval = QString("<b>Patient reference</b><p>Follows the reference tool, so tools are tracked "
						 "relative to the patient. Reference tool: %1.</p>").arg(toolName.toHtmlEscaped());
	}
	else if (this->isRegistrationFrame())
	{
		retval = QString("<b>Registered together</b><p>A registration placed these data in a common frame, <i>%1</i>, "
						 "so they move together in later registrations.</p>").arg(mSpace.mRefObject.toHtmlEscaped());
	}
	else
	{
		retval = QString("<b>Missing parent frame</b><p>Some data have <i>%1</i> as parent frame, but there is no "
						 "data with this uid in the patient. It may have been deleted. Use <i>Set parent</i> in the "
						 "right-click menu to choose another parent.</p>").arg(mSpace.mRefObject.toHtmlEscaped());
	}
	return retval;
}

QString SpaceTreeNode::getDataInSpace() const
{
	QString parentUid = (mSpace.mId == csDATA) ? mSpace.mRefObject : QString();
	QStringList names;
	std::map<QString, DataPtr> datas = this->getServices()->patient()->getDatas();
	for (std::map<QString, DataPtr>::iterator iter = datas.begin(); iter != datas.end(); ++iter)
	{
		if ((mSpace.mId != csPATIENTREF) && (iter->second->getParentSpace() == parentUid))
		{
			names << iter->second->getName().toHtmlEscaped();
		}
	}
	QString retval;
	if (!names.empty())
	{
		retval = QString("<p>Data directly in this space:<br>%1</p>").arg(names.join("<br>"));
	}
	return retval;
}

} // namespace cx
