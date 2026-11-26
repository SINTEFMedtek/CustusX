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
#include "cxLiverSegmentationWidget.h"
#include "cxLiverRegistrationWidget.h"
#include <QStandardItemModel>

namespace cx
{

namespace
{
enum RegistrationType {rtNONE, rtRIGID, rtDEFORMABLE};
}

LiverImportWidget::LiverImportWidget(VisServicesPtr services, LiverSegmentationWidget* segmentation, LiverRegistrationWidget* registration, std::function<void()> showSegmentation, QWidget* parent) :
	BaseWidget(parent, this->getWidgetName(), "Liver Import"),
	mServices(services),
	mSegmentation(segmentation),
	mRegistration(registration),
	mShowSegmentation(showSegmentation)
{
	QLabel* help = new QLabel("Read the DICOM series of a liver exam into the Import widget. The best CT and "
							  "MR of each exam are selected: original series, preferably of the abdomen and "
							  "with contrast. Check the selection there and press Import. The liver is then "
							  "segmented in all volumes, and the volumes are registered to the best CT by their "
							  "livers, as chosen below.");
	help->setWordWrap(true);
	QPushButton* folderButton = new QPushButton("Import from folder...");
	folderButton->setToolTip("Select one or more DICOM folders");
	QPushButton* usbButton = new QPushButton("Import from USB");
	usbButton->setToolTip("Read all connected USB sticks");

	mRegistrationType = new QComboBox();
	mRegistrationType->addItem("No registration", rtNONE);
	mRegistrationType->addItem("Rigid, by the liver surfaces", rtRIGID);
	mRegistrationType->addItem("Rigid and deformable, inside the liver", rtDEFORMABLE);
	mRegistrationType->setCurrentIndex(rtRIGID);
	mRegistrationType->setEnabled(mRegistration && mRegistration->isAvailable());
	QStandardItemModel* model = qobject_cast<QStandardItemModel*>(mRegistrationType->model());
	if (model && !(mRegistration && mRegistration->isDeformableAvailable()))
	{
		model->item(rtDEFORMABLE)->setEnabled(false);
		model->item(rtDEFORMABLE)->setToolTip("Elastix was not found. Install Elastix, or set its executable in the Elastix registration widget");
	}
	mRegistrationType->setToolTip("Each MR series, and each other CT exam, is registered to the best CT: rigidly by the segmented liver "
								  "surfaces, and then optionally with Elastix inside the livers, which adds a deformed copy of each volume");
	mFullyAutomated = new QCheckBox("Fully automated");
	mFullyAutomated->setToolTip("Import the selected series as soon as all are read, without waiting for Import to be pressed in the Import widget");
	mRunSegmentation = new QCheckBox("Run segmentation after import");
	mRunSegmentation->setChecked(true);
	mRunSegmentation->setToolTip("Start the liver segmentation of the best CT, and the best MR if any, on the Segmentation tab");
	mStatus = new QLabel();
	mStatus->setWordWrap(true);

	connect(folderButton, &QPushButton::clicked, this, [this]() { this->import(false); });
	connect(usbButton, &QPushButton::clicked, this, [this]() { this->import(true); });
	if (mRegistration)
	{
		connect(mRegistration, &LiverRegistrationWidget::finished, this, &LiverImportWidget::onRegistrationFinished);
	}
	if (mSegmentation)
	{
		connect(mSegmentation, &LiverSegmentationWidget::segmentationFinished, this, &LiverImportWidget::onSegmentationFinished);
	}

	QFormLayout* options = new QFormLayout();
	options->addRow("Registration", mRegistrationType);
	QVBoxLayout* layout = new QVBoxLayout(this);
	layout->addWidget(help);
	layout->addWidget(folderButton);
	layout->addWidget(usbButton);
	layout->addLayout(options);
	layout->addWidget(mFullyAutomated);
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
	if (importWidget && !this->isBusy())
	{
		mDataBefore = mServices->patient()->getDatas();
		mWaitingForImport = true;
		connect(importWidget, SIGNAL(finishedImporting()), this, SLOT(onImportFinished()), Qt::UniqueConnection);
		bool automated = mFullyAutomated->isChecked();
		mStatus->setText(automated ? "Reading the series. The selected series are imported when all are read"
								   : "Check the selected series in the Import widget, and press Import there");
		QString action = automated ? (fromUSB ? "LiverAutoImportFromUSB" : "LiverAutoImportFromFolder")
								   : (fromUSB ? "LiverImportFromUSB" : "LiverImportFromFolder");
		triggerMainWindowActionWithObjectName(action);
	}
	else
	{
		mStatus->setText(importWidget ? "Wait until the segmentation and registration are finished" : "The Import widget was not found");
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

bool LiverImportWidget::isBusy() const
{
	return (mStage != sNONE) || (mRegistration && mRegistration->isBusy()) || (mSegmentation && mSegmentation->isRunning());
}

void LiverImportWidget::onImported(Imported imported)
{
	mImported = imported;
	ImagePtr fixed = imported.ct ? imported.ct : imported.mr;
	int type = mRegistrationType->currentData().toInt();
	std::vector<ImagePtr> moving = LiverRegistrationRunner::findVolumesToRegister(fixed, imported.volumes);
	if (fixed)
	{
		mServices->patient()->getActiveData()->setActive(fixed);
	}
	if (!fixed)
	{
		this->finish("No CT or MR was imported");
	}
	else if (mRegistration && mRegistrationType->isEnabled() && (type != rtNONE) && !moving.empty())
	{
		mStage = sREGISTRATION;
		mStatus->setText(QString("Registering %1 volumes to %2, see the Registration tab").arg(moving.size()).arg(fixed->getName()));
		mRegistration->registerVolumes(fixed, moving, (type == rtDEFORMABLE) ? LiverRegistrationWidget::tDEFORMABLE : LiverRegistrationWidget::tRIGID);
	}
	else
	{
		this->startFinalSegmentation();
	}
}

void LiverImportWidget::onSegmentationFinished()
{
	bool stopped = mSegmentation->wasStopped();
	if ((mStage == sSEGMENTATION) && stopped)
	{
		this->finish("Stopped");
	}
	else if (mStage == sSEGMENTATION)
	{
		this->finish("Imported, registered and segmented");
	}
}

void LiverImportWidget::onRegistrationFinished()
{
	if (mStage == sREGISTRATION)
	{
		this->startFinalSegmentation();
	}
}

void LiverImportWidget::startFinalSegmentation()
{
	ImagePtr volume1 = mImported.ct ? mImported.ct : mImported.mr;
	ImagePtr volume2 = (mImported.ct && mImported.mr) ? mImported.mr : ImagePtr();
	QList<LiverSegmentationWidget::FilterKind> filters = mSegmentation ? mSegmentation->getCheckedFilters() : QList<LiverSegmentationWidget::FilterKind>();
	QList<ImagePtr> volumes;
	volumes << volume1;
	if (volume2)
	{
		volumes << volume2;
	}
	bool liversSegmented = true;
	for (const ImagePtr& volume : volumes)
	{
		liversSegmented = liversSegmented && LiverRegistrationRunner::findLiverMesh(mServices->patient(), volume);
	}
	if (liversSegmented)
	{
		filters.removeAll(LiverSegmentationWidget::fkLiverPancreas);
	}
	if (mRunSegmentation->isChecked() && !filters.isEmpty())
	{
		mStage = sSEGMENTATION;
		mStatus->setText("Running the checked segmentation filters on the best CT and MR");
		if (mShowSegmentation)
		{
			mShowSegmentation();
		}
		mSegmentation->runFilters(volumes, filters);
	}
	else
	{
		this->finish(mStage == sREGISTRATION ? "Imported and registered" : "Imported");
	}
}

void LiverImportWidget::finish(QString text)
{
	mStage = sNONE;
	QStringList names;
	for (const ImagePtr& volume : mImported.volumes)
	{
		names << volume->getName();
	}
	mStatus->setText(names.isEmpty() ? text : QString("%1: %2").arg(text, names.join(", ")));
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
