/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxManualPatientRegistrationWidget.h"

#include <QLabel>
#include <QTimer>
#include <QHideEvent>
#include "cxPatientModelService.h"
#include "cxRegistrationService.h"
#include "cxTransform3DWidget.h"
#include "cxRegistrationTransform.h"
#include "cxLogger.h"

namespace cx
{

ManualPatientRegistrationWidget::ManualPatientRegistrationWidget(RegServicesPtr services, QWidget* parent, QString objectName) :
				BaseWidget(parent, objectName, "Manual Patient Registration"),
				mVerticalLayout(new QVBoxLayout(this)),
				mServices(services),
				mRegistrationPending(false)
{
	this->setToolTip("Set patient registration directly");
	mVerticalLayout->setMargin(0);
	mLabel = new QLabel("Patient Registration matrix rMpr");
	mVerticalLayout->addWidget(mLabel);
	mMatrixWidget = new Transform3DWidget(this);
	mVerticalLayout->addWidget(mMatrixWidget);
	connect(mMatrixWidget, SIGNAL(changed()), this, SLOT(matrixWidgetChanged()));
	connect(services->patient().get(), SIGNAL(rMprChanged()), this, SLOT(patientMatrixChanged()));
	mMatrixWidget->setEditable(true);

	mAutoSaveTimer = new QTimer(this);
	mAutoSaveTimer->setSingleShot(true);
	mAutoSaveTimer->setInterval(1000);
	connect(mAutoSaveTimer, &QTimer::timeout, this, &ManualPatientRegistrationWidget::autoSave);

	mVerticalLayout->addStretch();
}


ManualPatientRegistrationWidget::~ManualPatientRegistrationWidget()
{
	this->commitPendingRegistration();
}

void ManualPatientRegistrationWidget::showEvent(QShowEvent* event)
{
	this->patientMatrixChanged();
}

void ManualPatientRegistrationWidget::hideEvent(QHideEvent* event)
{
	if (!event->spontaneous())
	{
		this->commitPendingRegistration();
	}
	BaseWidget::hideEvent(event);
}

/** Called when the matrix in the widget has changed.
 *  Update the temporary registration, and save the patient after a short pause.
 */
void ManualPatientRegistrationWidget::matrixWidgetChanged()
{
	if (mRegistrationPending && mServices->registration()->getLastRegistrationTime() != mPendingTime)
	{
		this->commitPendingRegistration(); // another registration came in between: keep ours
	}
	mServices->registration()->updatePatientRegistration(mMatrixWidget->getMatrix(), "Manual Patient");
	mRegistrationPending = true;
	mPendingTime = mServices->registration()->getLastRegistrationTime();
	mAutoSaveTimer->start();
}

/** Makes this widget's temporary patient registration permanent.
 *  Nothing happens if another registration has replaced it.
 */
void ManualPatientRegistrationWidget::commitPendingRegistration()
{
	mAutoSaveTimer->stop();
	if (mRegistrationPending && mServices->patient()->get_rMpr_History()->makePermanent(mPendingTime))
	{
		mServices->patient()->autoSave();
		reportSuccess("Manual patient registration has been performed.");
	}
	mRegistrationPending = false;
}

void ManualPatientRegistrationWidget::autoSave()
{
	mServices->patient()->autoSave();
}

/** Called when the patient registration matrix in the system has changed.
 *  A pending change is dropped if something else changed it, e.g. another registration or patient.
 */
void ManualPatientRegistrationWidget::patientMatrixChanged()
{
	Transform3D rMpr = mServices->patient()->get_rMpr();
	if (!similar(rMpr, mMatrixWidget->getMatrix()))
	{
		this->commitPendingRegistration(); // something else changed rMpr
	}
	mLabel->setText(this->getDescription());
	mMatrixWidget->blockSignals(true);
	mMatrixWidget->setMatrix(rMpr);
	mMatrixWidget->blockSignals(false);
}

bool ManualPatientRegistrationWidget::isValid() const
{
	return true;
}

QString ManualPatientRegistrationWidget::getDescription()
{
	if (this->isValid())
		return QString("<b>Patient Registration matrix rMpr</b>");
	else
		return "<Invalid matrix>";
}

} //cx
