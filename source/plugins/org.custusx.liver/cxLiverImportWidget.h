/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#ifndef CXLIVERIMPORTWIDGET_H_
#define CXLIVERIMPORTWIDGET_H_

#include "org_custusx_liver_Export.h"
#include <map>
#include <vector>
#include <QPointer>
#include "cxBaseWidget.h"
#include "cxForwardDeclarations.h"
#include "cxDefinitions.h"

class QCheckBox;
class QComboBox;
class QLabel;

namespace cx
{
class LiverRegistrationWidget;
class LiverSegmentationWidget;

/**
 * Import of the CT and MR series of a liver exam from DICOM, from folders or USB sticks.
 * The series are read into the Import widget with the series for the liver selected. When the
 * user has pressed Import there, the liver is segmented in all volumes, the volumes are registered
 * to the best CT by their livers, and the checked filters are run on the best CT and MR.
 *
 * \ingroup org_custusx_liver
 */
class org_custusx_liver_EXPORT LiverImportWidget : public BaseWidget
{
	Q_OBJECT
public:
	LiverImportWidget(VisServicesPtr services, LiverSegmentationWidget* segmentation, LiverRegistrationWidget* registration, QWidget* parent = 0);
	static QString getWidgetName();

	struct Imported
	{
		ImagePtr ct; ///< The best CT, the fixed volume for registration
		ImagePtr mr; ///< The best MR
		std::vector<ImagePtr> volumes; ///< All new CT, MR and PET volumes
	};
	static Imported findImported(const std::map<QString, DataPtr>& before, const std::map<QString, DataPtr>& after);

signals:
	void resultReady(std::vector<ImagePtr> volumes, bool deformed); ///< The fixed and registered volumes, when the import processing is done

private slots:
	void onImportFinished();
	void onSegmentationFinished();
	void onRegistrationFinished();
private:
	enum Stage {sNONE, sREGISTRATION, sSEGMENTATION};
	void import(bool fromUSB);
	void onImported(Imported imported);
	void startSegmentation();
	void startRegistration();
	void finish(QString text, bool done = false);
	QComboBox* createSeriesCountCombo(IMAGE_MODALITY modality, int defaultCount);
	bool isBusy() const;
	void raiseOwnDockWidget();
	QWidget* getImportWidget() const;

	VisServicesPtr mServices;
	LiverSegmentationWidget* mSegmentation;
	Stage mStage = sNONE;
	LiverRegistrationWidget* mRegistration;
	QComboBox* mRegistrationType;
	QCheckBox* mFullyAutomated;
	QCheckBox* mRunSegmentation;
	QLabel* mStatus;
	std::map<QString, DataPtr> mDataBefore;
	bool mWaitingForImport = false;
	Imported mImported;
};

} /* namespace cx */

#endif /* CXLIVERIMPORTWIDGET_H_ */
