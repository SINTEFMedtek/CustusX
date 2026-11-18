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
	mRegistrationPending = false;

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
		this->setMatrixFromWidget(mMatrixWidget->getMatrix(), true);
		mRegistrationPending = true;
		mAutoSaveTimer->start();
	}
}

void ManualImageRegistrationWidget::commitPendingRegistration()
{
	mAutoSaveTimer->stop();
	if (mRegistrationPending && mConnectedMovingImage)
	{
		this->setMatrixFromWidget(mMatrixWidget->getMatrix(), false);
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
		mRegistrationPending = false;
	}
	mMatrixWidget->blockSignals(true);
	mMatrixWidget->setMatrix(M);
	mMatrixWidget->blockSignals(false);
}

} /* namespace cx */
