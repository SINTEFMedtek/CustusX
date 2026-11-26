/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxLiverImportWidget.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include "cxApplication.h"
#include "cxImage.h"
#include "cxPatientModelService.h"
#include "cxActiveData.h"
#include "cxVisServices.h"
#include "cxRegServices.h"
#include "cxImportSeriesSelection.h"
#include "cxLiverRegistrationRunner.h"

namespace cx
{

namespace
{
enum RegistrationType {rtNONE, rtRIGID, rtDEFORMABLE};
}

LiverImportWidget::LiverImportWidget(VisServicesPtr services, RegServicesPtr regServices, SegmentationStarter startSegmentation, QWidget* parent) :
	BaseWidget(parent, this->getWidgetName(), "Liver Import"),
	mServices(services),
	mRegServices(regServices),
	mStartSegmentation(startSegmentation),
	mRegistration(new LiverRegistrationRunner(regServices, this))
{
	QLabel* help = new QLabel("Read the DICOM series of a liver exam into the Import widget. The best CT and "
							  "MR of each exam are selected: original series, preferably of the abdomen and "
							  "with contrast. Check the selection there and press Import. The volumes are then "
							  "registered and segmented, as chosen below.");
	help->setWordWrap(true);
	QPushButton* folderButton = new QPushButton("Import from folder...");
	folderButton->setToolTip("Select one or more DICOM folders");
	QPushButton* usbButton = new QPushButton("Import from USB");
	usbButton->setToolTip("Read all connected USB sticks");

	mRegistrationType = new QComboBox();
	mRegistrationType->addItem("No registration", rtNONE);
	mRegistrationType->addItem("Rigid", rtRIGID);
	mRegistrationType->addItem("Rigid and deformable", rtDEFORMABLE);
	mRegistrationType->setCurrentIndex(rtRIGID);
	bool hasElastix = mRegServices && !mRegistration->findElastix().isEmpty();
	mRegistrationType->setEnabled(hasElastix);
	mRegistrationType->setToolTip(hasElastix
								  ? "Register each imported exam (frame of reference) to the best CT with Elastix. The deformable registration adds a deformed copy of each registered volume"
								  : "Elastix was not found. Install Elastix, or set its executable in the Elastix registration widget");
	mRunSegmentation = new QCheckBox("Run segmentation after import");
	mRunSegmentation->setChecked(true);
	mRunSegmentation->setToolTip("Start the liver segmentation of the best CT, and the best MR if any, on the Segmentation tab");
	mStatus = new QLabel();
	mStatus->setWordWrap(true);

	connect(folderButton, &QPushButton::clicked, this, [this]() { this->import(false); });
	connect(usbButton, &QPushButton::clicked, this, [this]() { this->import(true); });
	connect(mRegistration, &LiverRegistrationRunner::progress, mStatus, &QLabel::setText);
	connect(mRegistration, &LiverRegistrationRunner::finished, this, &LiverImportWidget::startSegmentation);

	QFormLayout* options = new QFormLayout();
	options->addRow("Registration", mRegistrationType);
	QVBoxLayout* layout = new QVBoxLayout(this);
	layout->addWidget(help);
	layout->addWidget(folderButton);
	layout->addWidget(usbButton);
	layout->addLayout(options);
	layout->addWidget(mRunSegmentation);
	layout->addWidget(mStatus);
	layout->addStretch();
}

QString LiverImportWidget::getWidgetName()
{
	return "liver_import_widget";
}

QWidget* LiverImportWidget::getImportWidget() const
{
	return findMainWindowChildWithObjectName<QWidget*>("import_widget");
}

void LiverImportWidget::import(bool fromUSB)
{
	QWidget* importWidget = this->getImportWidget();
	if (importWidget && !mRegistration->isRunning())
	{
		mDataBefore = mServices->patient()->getDatas();
		mWaitingForImport = true;
		connect(importWidget, SIGNAL(finishedImporting()), this, SLOT(onImportFinished()), Qt::UniqueConnection);
		mStatus->setText("Check the selected series in the Import widget, and press Import there");
		triggerMainWindowActionWithObjectName(fromUSB ? "LiverImportFromUSB" : "LiverImportFromFolder");
	}
	else
	{
		mStatus->setText(importWidget ? "Wait until the registration is finished" : "The Import widget was not found");
	}
}

void LiverImportWidget::onImportFinished()
{
	if (mWaitingForImport)
	{
		mWaitingForImport = false;
		this->raiseOwnDockWidget();
		this->onImported(LiverImportWidget::findImported(mDataBefore, mServices->patient()->getDatas()));
	}
}

void LiverImportWidget::onImported(Imported imported)
{
	mImported = imported;
	ImagePtr fixed = imported.ct ? imported.ct : imported.mr;
	int type = mRegistrationType->currentData().toInt();
	if (!fixed)
	{
		mStatus->setText("No CT or MR was imported");
	}
	else if (mRegistrationType->isEnabled() && (type != rtNONE) && (imported.volumes.size() > 1))
	{
		mServices->patient()->getActiveData()->setActive(fixed);
		mRegistration->start(fixed, imported.volumes, type == rtDEFORMABLE);
	}
	else
	{
		mServices->patient()->getActiveData()->setActive(fixed);
		this->startSegmentation();
	}
}

void LiverImportWidget::startSegmentation()
{
	ImagePtr volume1 = mImported.ct ? mImported.ct : mImported.mr;
	ImagePtr volume2 = (mImported.ct && mImported.mr) ? mImported.mr : ImagePtr();
	QStringList names;
	for (const ImagePtr& volume : mImported.volumes)
	{
		names << volume->getName();
	}
	mStatus->setText(QString("Imported %1").arg(names.join(", ")));
	if (volume1 && mRunSegmentation->isChecked() && mStartSegmentation)
	{
		mStartSegmentation(volume1, volume2);
	}
}

LiverImportWidget::Imported LiverImportWidget::findImported(const std::map<QString, DataPtr>& before, const std::map<QString, DataPtr>& after)
{
	Imported retval;
	std::vector<DataPtr> newData;
	for (std::map<QString, DataPtr>::const_iterator iter = after.begin(); iter != after.end(); ++iter)
	{
		ImagePtr image = std::dynamic_pointer_cast<Image>(iter->second);
		bool isNew = image && !before.count(iter->first);
		if (isNew && ((image->getModality() == imCT) || (image->getModality() == imMR)))
		{
			retval.volumes.push_back(image);
			newData.push_back(image);
		}
	}
	ImportLiverChoice choice = ImportSeriesSelection::chooseLiverSeries(ImportSeriesSelection::createInfos(newData));
	retval.ct = (choice.ct >= 0) ? retval.volumes[choice.ct] : ImagePtr();
	retval.mr = (choice.mr >= 0) ? retval.volumes[choice.mr] : ImagePtr();
	return retval;
}

void LiverImportWidget::raiseOwnDockWidget()
{
	QWidget* widget = this->parentWidget();
	QDockWidget* dock = NULL;
	while (widget && !dock)
	{
		dock = dynamic_cast<QDockWidget*>(widget);
		widget = widget->parentWidget();
	}
	if (dock)
	{
		dock->show();
		dock->raise();
	}
}

} /* namespace cx */
