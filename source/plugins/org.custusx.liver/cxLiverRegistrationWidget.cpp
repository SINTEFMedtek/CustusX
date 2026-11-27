/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxLiverRegistrationWidget.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QLabel>
#include <QListWidget>
#include <QProgressBar>
#include <QPushButton>
#include <QStandardItemModel>
#include <QVBoxLayout>
#include "cxImage.h"
#include "cxEnumConversion.h"
#include "cxPatientModelService.h"
#include "cxActiveData.h"
#include "cxVisServices.h"
#include "cxRegServices.h"
#include "cxDataSelectWidget.h"
#include "cxSelectDataStringProperty.h"
#include "cxLiverRegistrationRunner.h"
#include "cxLiverSegmentationWidget.h"
#include "cxSettings.h"

namespace cx
{

LiverRegistrationWidget::LiverRegistrationWidget(VisServicesPtr services, RegServicesPtr regServices, LiverSegmentationWidget* segmentation, QWidget* parent) :
	BaseWidget(parent, this->getWidgetName(), "Liver Registration"),
	mServices(services),
	mRegServices(regServices),
	mSegmentation(segmentation),
	mRunner(new LiverRegistrationRunner(regServices, this)),
	mFixedSelector(StringPropertySelectImage::New(services->patient()))
{
	QLabel* help = new QLabel("Register liver volumes to a fixed volume by their segmented livers. The liver is "
							  "segmented first where it is missing. Run a deformable registration after a rigid one "
							  "when the livers still don't match.");
	help->setWordWrap(true);
	mFixedSelector->setValueName("Fixed volume");
	mFixedSelector->setHelp("The volume the others are registered to, usually the best CT");
	connect(mFixedSelector.get(), &SelectDataStringPropertyBase::dataChanged, this, &LiverRegistrationWidget::updateVolumeList);

	mVolumes = new QListWidget();
	mVolumes->setToolTip("The volumes to register. Each is registered by itself, with the volumes below it");
	mType = new QComboBox();
	mType->addItem("Rigid", tRIGID);
	mType->addItem("Rigid + deformable", tDEFORMABLE);
	mType->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	mType->setMinimumContentsLength(8);
	mType->setCurrentIndex(settings()->value("Liver/registrationType", tRIGID).toInt() == tDEFORMABLE ? 1 : 0);
	QStandardItemModel* model = qobject_cast<QStandardItemModel*>(mType->model());
	if (model && !this->isDeformableAvailable())
	{
		model->item(tDEFORMABLE)->setEnabled(false);
		model->item(tDEFORMABLE)->setToolTip("Elastix was not found. Install Elastix, or set its executable in the Elastix registration widget");
	}
	mType->setToolTip("Rigid: the liver surfaces are registered (ICP). Deformable: then Elastix registers inside the livers, "
					  "and adds a deformed copy of each volume");
	mDeformSegmentations = new QCheckBox("Deform the segmentations too");
	mDeformSegmentations->setChecked(settings()->value("Liver/deformSegmentations", true).toBool());
	connect(mDeformSegmentations, &QCheckBox::toggled, this, [](bool on) { settings()->setValue("Liver/deformSegmentations", on); });
	mDeformSegmentations->setToolTip("Move the segmented structures of each volume with the deformable registration, "
									 "into its deformed copy. This takes a few extra seconds per volume");
	mDeformSegmentations->setEnabled(mType->currentData().toInt() == tDEFORMABLE);
	connect(mType, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]()
	{
		mDeformSegmentations->setEnabled(mType->currentData().toInt() == tDEFORMABLE);
		settings()->setValue("Liver/registrationType", mType->currentData().toInt());
	});
	mRegisterButton = new QPushButton("Register");
	mRegisterButton->setEnabled(this->isAvailable());
	mStatus = new QLabel();
	mProgress = new QProgressBar();
	mProgress->setVisible(false);
	mProgress->setFormat("%v of %m volumes");
	mStatus->setWordWrap(true);
	mResults = new QLabel();
	mResults->setWordWrap(true);
	mResults->setTextInteractionFlags(Qt::TextSelectableByMouse);

	connect(mRegisterButton, &QPushButton::clicked, this, &LiverRegistrationWidget::registerClicked);
	connect(mRunner, &LiverRegistrationRunner::progress, mStatus, &QLabel::setText);
	connect(mRunner, &LiverRegistrationRunner::stepChanged, this, [this](int done, int total)
	{
		mProgress->setRange(0, total);
		mProgress->setValue(done);
		mProgress->setVisible(true);
	});
	connect(mRunner, &LiverRegistrationRunner::volumeRegistered, this, [this](QString summary)
	{
		mResultLines << summary;
		mResults->setText(mResultLines.join("\n"));
	});
	connect(mRunner, &LiverRegistrationRunner::finished, this, &LiverRegistrationWidget::onRegistrationFinished);
	connect(mRunner, &LiverRegistrationRunner::started, this, &LiverRegistrationWidget::registrationStarted);
	connect(mServices->patient().get(), &PatientModelService::dataAddedOrRemoved, this, &LiverRegistrationWidget::updateVolumeList);
	if (mSegmentation)
	{
		connect(mSegmentation, &LiverSegmentationWidget::segmentationFinished, this, &LiverRegistrationWidget::onSegmentationFinished);
	}

	QGridLayout* selectorLayout = new QGridLayout();
	new DataSelectWidget(mServices->view(), mServices->patient(), this, mFixedSelector, selectorLayout, 0);
	selectorLayout->setColumnStretch(1, 1);
	QFormLayout* typeLayout = new QFormLayout();
	typeLayout->addRow("Registration", mType);
	QVBoxLayout* layout = new QVBoxLayout(this);
	layout->addWidget(help);
	layout->addLayout(selectorLayout);
	layout->addWidget(new QLabel("Volumes to register:"));
	layout->addWidget(mVolumes, 1);
	layout->addLayout(typeLayout);
	layout->addWidget(mDeformSegmentations);
	layout->addWidget(mRegisterButton);
	layout->addWidget(mStatus);
	layout->addWidget(mProgress);
	layout->addWidget(mResults);
	this->updateVolumeList();
}

QString LiverRegistrationWidget::getWidgetName()
{
	return "liver_registration_widget";
}

bool LiverRegistrationWidget::isAvailable() const
{
	return bool(mRegServices) && mSegmentation;
}

bool LiverRegistrationWidget::isDeformableAvailable() const
{
	return this->isAvailable() && !mRunner->findElastix().isEmpty();
}

bool LiverRegistrationWidget::isBusy() const
{
	return mBusy;
}

bool LiverRegistrationWidget::isRegistrationCandidate(DataPtr data)
{
	ImagePtr image = std::dynamic_pointer_cast<Image>(data);
	bool isCtOrMr = image && ((image->getModality() == imCT) || (image->getModality() == imMR));
	bool isDeformedCopy = image && image->getUid().contains("_nl");
	return isCtOrMr && !isDeformedCopy;
}

void LiverRegistrationWidget::updateVolumeList()
{
	QStringList checked;
	for (int i = 0; i < mVolumes->count(); ++i)
	{
		if (mVolumes->item(i)->checkState() == Qt::Checked)
		{
			checked << mVolumes->item(i)->data(Qt::UserRole).toString();
		}
	}
	bool firstFill = (mVolumes->count() == 0);
	mVolumes->clear();
	ImagePtr fixed = mFixedSelector->getImage();
	std::map<QString, DataPtr> datas = mServices->patient()->getDatas();
	for (std::map<QString, DataPtr>::iterator iter = datas.begin(); iter != datas.end(); ++iter)
	{
		bool isFixed = fixed && (iter->first == fixed->getUid());
		if (isRegistrationCandidate(iter->second) && !isFixed)
		{
			QListWidgetItem* item = new QListWidgetItem(QString("%1 (%2)").arg(iter->second->getName(), enum2string(std::dynamic_pointer_cast<Image>(iter->second)->getModality())));
			item->setData(Qt::UserRole, iter->first);
			item->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled);
			item->setCheckState((firstFill || checked.contains(iter->first)) ? Qt::Checked : Qt::Unchecked);
			mVolumes->addItem(item);
		}
	}
}

std::vector<ImagePtr> LiverRegistrationWidget::getCheckedVolumes() const
{
	std::vector<ImagePtr> retval;
	for (int i = 0; i < mVolumes->count(); ++i)
	{
		ImagePtr image = mServices->patient()->getData<Image>(mVolumes->item(i)->data(Qt::UserRole).toString());
		if (image && (mVolumes->item(i)->checkState() == Qt::Checked))
		{
			retval.push_back(image);
		}
	}
	return retval;
}

void LiverRegistrationWidget::registerClicked()
{
	ImagePtr fixed = mFixedSelector->getImage();
	std::vector<ImagePtr> moving = this->getCheckedVolumes();
	if (fixed && !moving.empty() && !mBusy)
	{
		this->registerVolumes(fixed, moving, Type(mType->currentData().toInt()));
		mStartedHere = true;
	}
	else
	{
		mStatus->setText(mBusy ? "A registration is running" : "Select a fixed volume and check the volumes to register");
	}
}

void LiverRegistrationWidget::registerVolumes(ImagePtr fixed, std::vector<ImagePtr> moving, Type type)
{
	mStartedHere = false;
	mFixed = fixed;
	mMoving = moving;
	mDeformable = (type == tDEFORMABLE) && this->isDeformableAvailable();
	mResultLines.clear();
	mResults->clear();
	mFixedSelector->setValue(fixed->getUid());
	mType->setCurrentIndex(mDeformable ? tDEFORMABLE : tRIGID);
	QList<ImagePtr> missingLivers;
	std::vector<ImagePtr> all = moving;
	all.insert(all.begin(), fixed);
	for (const ImagePtr& volume : all)
	{
		if (!LiverRegistrationRunner::findLiverMesh(mServices->patient(), volume))
		{
			missingLivers << volume;
		}
	}
	if (!this->isAvailable() || mSegmentation->isRunning())
	{
		mStatus->setText(this->isAvailable() ? "Wait until the segmentation is finished" : "Registration is not available");
		emit finished();
	}
	else if (!missingLivers.isEmpty())
	{
		mSegmentingLivers = true;
		this->setBusy(true, QString("Segmenting the liver in %1 volumes, see the Segmentation tab").arg(missingLivers.size()));
		mSegmentation->runFilters(missingLivers, QList<LiverSegmentationWidget::FilterKind>() << LiverSegmentationWidget::fkLiverPancreas);
	}
	else
	{
		this->setBusy(true, "Registering");
		mRunner->setDeformSegmentations(mDeformSegmentations->isChecked());
		mRunner->start(mFixed, mMoving, mDeformable);
	}
}

void LiverRegistrationWidget::onSegmentationFinished()
{
	if (mSegmentingLivers)
	{
		mSegmentingLivers = false;
		if (mSegmentation->wasStopped())
		{
			this->setBusy(false, "Stopped");
			emit finished();
		}
		else
		{
			this->setBusy(true, "Registering");
			mRunner->setDeformSegmentations(mDeformSegmentations->isChecked());
			mRunner->start(mFixed, mMoving, mDeformable);
		}
	}
}

void LiverRegistrationWidget::onRegistrationFinished()
{
	this->setBusy(false, QString("Registered %1 volumes to %2").arg(mMoving.size()).arg(mFixed ? mFixed->getName() : QString()));
	emit finished();
	if (mStartedHere && mFixed)
	{
		std::vector<ImagePtr> volumes = mMoving;
		volumes.insert(volumes.begin(), mFixed);
		emit resultReady(volumes, mDeformable);
	}
	mStartedHere = false;
}

void LiverRegistrationWidget::setBusy(bool busy, QString status)
{
	mBusy = busy;
	mProgress->setVisible(busy && mRunner->isRunning());
	mRegisterButton->setEnabled(!busy && this->isAvailable());
	mStatus->setText(status);
}

} /* namespace cx */
