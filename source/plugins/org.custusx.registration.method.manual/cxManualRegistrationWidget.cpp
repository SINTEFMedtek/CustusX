/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxManualRegistrationWidget.h"
#include <boost/bind/bind.hpp>
#include <ctkPluginContext.h>
#include <QTimer>
#include <QHideEvent>
#include "cxLabeledComboBoxWidget.h"

#include "cxRegistrationService.h"
#include "cxData.h"
#include "cxPatientModelService.h"
#include "cxTransform3DWidget.h"
#include "cxRegistrationTransform.h"
#include "cxLogger.h"

namespace cx
{

ManualImageRegistrationWidget::ManualImageRegistrationWidget(RegServicesPtr services, QWidget* parent, QString objectName, QString windowTitle) :
	BaseWidget(parent, objectName, windowTitle),
	mVerticalLayout(new QVBoxLayout(this)),
	mServices(services),
	mRegistrationPending(false)
{
	this->setToolTip("Set image position directly");
	mVerticalLayout->setMargin(0);
	mLabel = new QLabel("Data matrix rMd");
	mVerticalLayout->addWidget(mLabel);
	mMatrixWidget = new Transform3DWidget(this);
	mVerticalLayout->addWidget(mMatrixWidget);
	connect(mMatrixWidget, SIGNAL(changed()), this, SLOT(matrixWidgetChanged()));
	mMatrixWidget->setEditable(true);

	mAutoSaveTimer = new QTimer(this);
	mAutoSaveTimer->setSingleShot(true);
	mAutoSaveTimer->setInterval(1000);
	connect(mAutoSaveTimer, &QTimer::timeout, this, &ManualImageRegistrationWidget::autoSave);

	mVerticalLayout->addStretch();

	connect(mServices->registration().get(), SIGNAL(movingDataChanged(QString)), this, SLOT(movingDataChanged()));
	connect(mServices->registration().get(), SIGNAL(fixedDataChanged(QString)), this, SLOT(commitPendingRegistration()));
}

ManualImageRegistrationWidget::~ManualImageRegistrationWidget()
{
	this->commitPendingRegistration();
}

void ManualImageRegistrationWidget::showEvent(QShowEvent* event)
{
	this->imageMatrixChanged();
	this->movingDataChanged();
}

void ManualImageRegistrationWidget::hideEvent(QHideEvent* event)
{
	if (!event->spontaneous())
	{
		this->commitPendingRegistration();
	}
	BaseWidget::hideEvent(event);
}

/** Called when the moving data in the RegistrationManager has changed.
 *  Update connections.
 */
void ManualImageRegistrationWidget::movingDataChanged()
{
	this->commitPendingRegistration();

	if (mConnectedMovingImage)
		disconnect(mConnectedMovingImage.get(), SIGNAL(transformChanged()), this, SLOT(imageMatrixChanged()));

	mConnectedMovingImage = mServices->registration()->getMovingData();

	if (mConnectedMovingImage)
		connect(mConnectedMovingImage.get(), SIGNAL(transformChanged()), this, SLOT(imageMatrixChanged()));

	mLabel->setText(this->getDescription());

	mMatrixWidget->setEnabled(mConnectedMovingImage!=0);
	this->imageMatrixChanged();
}

/** Called when the matrix in the widget has changed.
 *  Update the temporary registration, and save the patient after a short pause.
 */
void ManualImageRegistrationWidget::matrixWidgetChanged()
{
	if (mConnectedMovingImage)
	{
		if (mRegistrationPending && mServices->registration()->getLastRegistrationTime() != mPendingTime)
		{
			this->commitPendingRegistration(); // another registration came in between: keep ours
		}
		QDateTime previousTime = mServices->registration()->getLastRegistrationTime();
		this->setMatrixFromWidget(mMatrixWidget->getMatrix(), true);
		if (mServices->registration()->getLastRegistrationTime() != previousTime)
		{
			mRegistrationPending = true;
			mPendingTime = mServices->registration()->getLastRegistrationTime();
			mPendingDataUid = mConnectedMovingImage->getUid();
			mAutoSaveTimer->start();
		}
	}
}

/** Makes this widget's temporary registration permanent, in all data it moved.
 *  Nothing happens if another registration has replaced it.
 */
void ManualImageRegistrationWidget::commitPendingRegistration()
{
	mAutoSaveTimer->stop();
	bool committed = false;
	if (mRegistrationPending)
	{
		std::map<QString, DataPtr> datas = mServices->patient()->getDatas();
		for (std::map<QString, DataPtr>::iterator iter = datas.begin(); iter != datas.end(); ++iter)
		{
			committed = iter->second->get_rMd_History()->makePermanent(mPendingTime) || committed;
		}
	}
	if (committed)
	{
		mServices->patient()->autoSave();
		reportSuccess(QString("Manual image registration has been performed on %1").arg(mPendingDataUid));
	}
	mRegistrationPending = false;
}

void ManualImageRegistrationWidget::autoSave()
{
	mServices->patient()->autoSave();
}

/** Called when moving image has changed.
 *  Updates the displayed matrix. A pending change is dropped if something else moved the image.
 */
void ManualImageRegistrationWidget::imageMatrixChanged()
{
	Transform3D M = mConnectedMovingImage ? this->getMatrixFromBackend() : Transform3D::Identity();
	if (!similar(M, mMatrixWidget->getMatrix()))
	{
		this->commitPendingRegistration(); // something else moved the image
	}
	mMatrixWidget->blockSignals(true);
	mMatrixWidget->setMatrix(M);
	mMatrixWidget->blockSignals(false);
}

} /* namespace cx */
