/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#ifndef CXMANUALPATIENTREGISTRATIONWIDGET_H
#define CXMANUALPATIENTREGISTRATIONWIDGET_H

#include "cxManualRegistrationWidget.h"
#include "cxPatientModelService.h"

class QTimer;

namespace cx
{

/** Direct setting of patient registration
 *
 * Manipulate the image matrix rMpr via a matrix
 * or xyz+angles. The writing of the matrix is handled
 * exactly like an image registration.
 *
 * Changes are applied as one temporary registration while the widget is in use,
 * saved after a short pause, and stored as a permanent registration when the widget is hidden.
 *
 *  \ingroup org_custusx_registration_method_manual
 *  \date Feb 16, 2012
 *  \author Christian Askeland, SINTEF
 *  \author Ole Vegard Solberg, SINTEF
 *  \author Geir Arne Tangen, SINTEF
 */
class org_custusx_registration_method_manual_EXPORT ManualPatientRegistrationWidget: public BaseWidget
{
Q_OBJECT
public:
ManualPatientRegistrationWidget(RegServicesPtr services, QWidget* parent, QString objectName);
	~ManualPatientRegistrationWidget();
protected:
	void showEvent(QShowEvent *event);
	void hideEvent(QHideEvent *event);
	RegServicesPtr mServices;

private slots:
	void matrixWidgetChanged();
	void patientMatrixChanged();
	void commitPendingRegistration();
	void autoSave();

private:
	QString getDescription();
	bool	isValid() const;

	QVBoxLayout*		mVerticalLayout;
	QLabel*				mLabel;
	Transform3DWidget*	mMatrixWidget;
	QTimer*				mAutoSaveTimer;
	bool				mRegistrationPending;
	QDateTime			mPendingTime; ///< Timestamp of the temporary registration made by this widget
};
} //cx
#endif // CXMANUALPATIENTREGISTRATIONWIDGET_H
