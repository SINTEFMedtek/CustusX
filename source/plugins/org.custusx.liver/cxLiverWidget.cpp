/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxLiverWidget.h"

#include <QTabWidget>
#include <QVBoxLayout>

#include "cxLiverSegmentationWidget.h"
#include "cxLiverVisibilityWidget.h"
#include "cxLiverImportWidget.h"
#include "cxLiverRegistrationWidget.h"

namespace cx
{

LiverWidget::LiverWidget(VisServicesPtr services, RegServicesPtr regServices, QWidget* parent) :
	BaseWidget(parent, this->getWidgetName(), "Liver")
{
	mTabWidget = new QTabWidget(this);
	LiverSegmentationWidget* segmentation = new LiverSegmentationWidget(services);
	LiverRegistrationWidget* registration = new LiverRegistrationWidget(services, regServices, segmentation);
	LiverImportWidget* import = new LiverImportWidget(services, segmentation, registration);
	connect(segmentation, &LiverSegmentationWidget::segmentationStarted, this, [this, segmentation]() { mTabWidget->setCurrentWidget(segmentation); });
	connect(registration, &LiverRegistrationWidget::registrationStarted, this, [this, registration]() { mTabWidget->setCurrentWidget(registration); });
	mTabWidget->addTab(import, "Import");
	mTabWidget->addTab(registration, "Registration");
	mTabWidget->addTab(segmentation, "Segmentation");
	LiverVisibilityWidget* visibility = new LiverVisibilityWidget(services);
	mTabWidget->addTab(visibility, "Visibility");
	std::function<void(std::vector<ImagePtr>, bool)> present = [this, visibility](std::vector<ImagePtr> volumes, bool deformed)
	{
		mTabWidget->setCurrentWidget(visibility);
		visibility->present(volumes, deformed);
	};
	connect(import, &LiverImportWidget::resultReady, this, present);
	connect(registration, &LiverRegistrationWidget::resultReady, this, present);

	QVBoxLayout* layout = new QVBoxLayout(this);
	layout->addWidget(mTabWidget);
	this->setLayout(layout);
}

LiverWidget::~LiverWidget()
{
}

QString LiverWidget::getWidgetName()
{
	return "liver_widget";
}

} /* namespace cx */
