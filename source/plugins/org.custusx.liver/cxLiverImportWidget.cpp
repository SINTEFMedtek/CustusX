/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxLiverImportWidget.h"

#include <algorithm>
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
#include "cxSettings.h"
#include <QStandardItemModel>

namespace cx
{

namespace
{
enum RegistrationType {rtNONE, rtRIGID, rtDEFORMABLE};
}

LiverImportWidget::LiverImportWidget(VisServicesPtr services, LiverSegmentationWidget* segmentation, LiverRegistrationWidget* registration, QWidget* parent) :
	BaseWidget(parent, this->getWidgetName(), "Liver Import"),
	mServices(services),
	mSegmentation(segmentation),
	mRegistration(registration)
{
	QLabel* help = new QLabel("Read the DICOM series of a liver exam into the Import widget. The best CT and "
							  "MR of each exam are selected: original series, preferably of the abdomen and "
							  "with contrast. Check the selection there and press Import. The best CT and MR are "
							  "then segmented, and the volumes are registered to the best CT by their livers, as "
							  "chosen below.");
	help->setWordWrap(true);
	QPushButton* folderButton = new QPushButton("Import from folder...");
	folderButton->setToolTip("Select one or more DICOM folders");
	QPushButton* usbButton = new QPushButton("Import from USB");
	usbButton->setToolTip("Read all connected USB sticks");

	mRegistrationType = new QComboBox();
	mRegistrationType->addItem("None", rtNONE);
	mRegistrationType->addItem("Rigid", rtRIGID);
	mRegistrationType->addItem("Rigid + deformable", rtDEFORMABLE);
	mRegistrationType->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	mRegistrationType->setMinimumContentsLength(8);
	bool deformableAvailable = mRegistration && mRegistration->isDeformableAvailable();
	int savedType = settings()->value("Liver/importRegistrationType", rtRIGID).toInt();
	mRegistrationType->setCurrentIndex(((savedType == rtDEFORMABLE) && !deformableAvailable) ? rtRIGID : std::max(0, std::min(savedType, int(rtDEFORMABLE))));
	mRegistrationType->setEnabled(mRegistration && mRegistration->isAvailable());
	QStandardItemModel* model = qobject_cast<QStandardItemModel*>(mRegistrationType->model());
	if (model && !deformableAvailable)
	{
		model->item(rtDEFORMABLE)->setEnabled(false);
		model->item(rtDEFORMABLE)->setToolTip("Elastix was not found. Install Elastix, or set its executable in the Elastix registration widget");
	}
	mRegistrationType->setToolTip("Each MR series, and each other CT exam, is registered to the best CT: rigidly by the segmented liver "
								  "surfaces, and then optionally with Elastix inside the livers, which adds a deformed copy of each volume");
	QComboBox* ctCount = this->createSeriesCountCombo(imCT, 1);
	ctCount->setToolTip("The CT series selected in the Import widget: the best one, the best of each exam (frame of reference), "
						"the best 2 or 3, or all useful. Useful series are original series with thin slices (3 mm), fine pixels "
						"and enough coverage (12 cm), not reformats, MIPs, overview images or the CT of a PET/CT");
	QComboBox* mrCount = this->createSeriesCountCombo(imMR, 0);
	mrCount->setToolTip("The MR series selected in the Import widget: the best one, the best of each exam (frame of reference), "
						"the best 2 or 3, or all useful. Useful series are original series with slices of at most 6 mm, "
						"fine pixels and enough coverage (10 cm). Each PET is always selected, with the CT of its exam");
	mFullyAutomated = new QCheckBox("Fully automated");
	mFullyAutomated->setChecked(settings()->value("Liver/importFullyAutomated", false).toBool());
	mFullyAutomated->setToolTip("Import the selected series as soon as all are read, without waiting for Import to be pressed in the Import widget");
	mRunSegmentation = new QCheckBox("Segment after import");
	mRunSegmentation->setChecked(settings()->value("Liver/importRunSegmentation", true).toBool());
	mRunSegmentation->setToolTip("Run the checked filters of the Segmentation tab on the best CT, and the best MR if any, before the registration");
	mStatus = new QLabel();
	mStatus->setWordWrap(true);

	connect(mRegistrationType, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]()
	{
		settings()->setValue("Liver/importRegistrationType", mRegistrationType->currentData().toInt());
	});
	connect(mFullyAutomated, &QCheckBox::toggled, this, [](bool on) { settings()->setValue("Liver/importFullyAutomated", on); });
	connect(mRunSegmentation, &QCheckBox::toggled, this, [](bool on) { settings()->setValue("Liver/importRunSegmentation", on); });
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
	options->addRow("CT series", ctCount);
	options->addRow("MR series", mrCount);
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

QComboBox* LiverImportWidget::createSeriesCountCombo(IMAGE_MODALITY modality, int defaultCount)
{
	QComboBox* retval = new QComboBox();
	retval->addItem("Best", 1);
	retval->addItem("Best of each exam", 0);
	retval->addItem("Best 2", 2);
	retval->addItem("Best 3", 3);
	retval->addItem("All useful", -1);
	retval->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	retval->setMinimumContentsLength(8);
	QString key = ImportSeriesSelection::getLiverSeriesSettingKey(modality);
	retval->setCurrentIndex(std::max(0, retval->findData(settings()->value(key, defaultCount).toInt())));
	connect(retval, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [retval, key]()
	{
		settings()->setValue(key, retval->currentData().toInt());
	});
	return retval;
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
	if (fixed)
	{
		mServices->patient()->getActiveData()->setActive(fixed);
	}
	if (!fixed)
	{
		this->finish("No CT or MR was imported");
	}
	else
	{
		this->startSegmentation();
	}
}

void LiverImportWidget::startSegmentation()
{
	QList<ImagePtr> volumes;
	volumes << (mImported.ct ? mImported.ct : mImported.mr);
	if (mImported.ct && mImported.mr)
	{
		volumes << mImported.mr;
	}
	QList<LiverSegmentationWidget::FilterKind> filters = mSegmentation ? mSegmentation->getCheckedFilters() : QList<LiverSegmentationWidget::FilterKind>();
	if (mRunSegmentation->isChecked() && !filters.isEmpty())
	{
		mStage = sSEGMENTATION;
		mStatus->setText("Running the checked segmentation filters on the best CT and MR");
		mSegmentation->runFilters(volumes, filters);
	}
	else
	{
		this->startRegistration();
	}
}

void LiverImportWidget::onSegmentationFinished()
{
	if ((mStage == sSEGMENTATION) && mSegmentation->wasStopped())
	{
		this->finish("Stopped");
	}
	else if (mStage == sSEGMENTATION)
	{
		this->startRegistration();
	}
}

void LiverImportWidget::startRegistration()
{
	ImagePtr fixed = mImported.ct ? mImported.ct : mImported.mr;
	int type = mRegistrationType->currentData().toInt();
	std::vector<ImagePtr> moving = LiverRegistrationRunner::findVolumesToRegister(fixed, mImported.volumes);
	bool segmented = (mStage == sSEGMENTATION);
	if (mRegistration && mRegistrationType->isEnabled() && (type != rtNONE) && !moving.empty())
	{
		mStage = sREGISTRATION;
		mStatus->setText(QString("Registering %1 volumes to %2, see the Registration tab").arg(moving.size()).arg(fixed->getName()));
		mRegistration->registerVolumes(fixed, moving, (type == rtDEFORMABLE) ? LiverRegistrationWidget::tDEFORMABLE : LiverRegistrationWidget::tRIGID);
	}
	else
	{
		this->finish(segmented ? "Imported and segmented" : "Imported", true);
	}
}

void LiverImportWidget::onRegistrationFinished()
{
	if (mStage == sREGISTRATION)
	{
		this->finish(mRunSegmentation->isChecked() ? "Imported, segmented and registered" : "Imported and registered", true);
	}
}

void LiverImportWidget::finish(QString text, bool done)
{
	bool registered = (mStage == sREGISTRATION);
	mStage = sNONE;
	QStringList names;
	for (const ImagePtr& volume : mImported.volumes)
	{
		names << volume->getName();
	}
	mStatus->setText(names.isEmpty() ? text : QString("%1: %2").arg(text, names.join(", ")));
	ImagePtr fixed = mImported.ct ? mImported.ct : mImported.mr;
	if (done && fixed)
	{
		std::vector<ImagePtr> volumes = LiverRegistrationRunner::findVolumesToRegister(fixed, mImported.volumes);
		volumes.insert(volumes.begin(), fixed);
		for (const ImagePtr& volume : mImported.volumes)
		{
			if ((volume->getModality() == imPET) && (std::find(volumes.begin(), volumes.end(), volume) == volumes.end()))
			{
				volumes.push_back(volume);
			}
		}
		emit resultReady(volumes, registered && (mRegistrationType->currentData().toInt() == rtDEFORMABLE));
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
		if (isNew && ((image->getModality() == imCT) || (image->getModality() == imMR) || (image->getModality() == imPET)))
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
