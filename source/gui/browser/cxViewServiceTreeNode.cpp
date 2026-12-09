/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "cxViewServiceTreeNode.h"

#include "cxTreeRepository.h"
#include "cxLogger.h"
#include "cxTrackingService.h"
#include "cxVisServices.h"
#include <QIcon>
#include <QFont>
#include <QLabel>
#include "cxToolPropertiesWidget.h"
#include "cxStringPropertySelectTool.h"
#include "cxNavigationWidget.h"
#include <QVBoxLayout>

namespace cx
{


ViewServiceTreeNode::ViewServiceTreeNode(TreeRepositoryWeakPtr repo) :
	GroupTreeNode(repo, "view")
{

}


QString ViewServiceTreeNode::getType() const
{
	return "view";
}

std::shared_ptr<QWidget> ViewServiceTreeNode::createPropertiesWidget() const
{
	QWidget* widget = new QWidget();
	QVBoxLayout* layout = new QVBoxLayout(widget);
	layout->setMargin(0);
	QLabel* description = new QLabel("<b>View groups</b><p>The view groups in the layout. Select a view group to set "
									 "its camera and tool properties. The camera controls below work on the active view group.</p>");
	description->setWordWrap(true);
	layout->addWidget(description);
	layout->addWidget(new NavigationWidget(this->getServices()->view(), this->getServices()->tracking(), widget));
	layout->addStretch();
	return std::shared_ptr<QWidget>(widget);
}

} // namespace cx
