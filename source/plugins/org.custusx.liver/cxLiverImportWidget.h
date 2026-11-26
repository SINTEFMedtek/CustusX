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
#include <functional>
#include <map>
#include <vector>
#include <QPointer>
#include "cxBaseWidget.h"
#include "cxForwardDeclarations.h"

class QCheckBox;
class QComboBox;
class QLabel;

namespace cx
{
typedef std::shared_ptr<class RegServices> RegServicesPtr;
class LiverRegistrationRunner;

/**
 * Import of the CT and MR series of a liver exam from DICOM, from folders or USB sticks.
 * The series are read into the Import widget with the series for the liver selected. When the
 * user has pressed Import there, the volumes are registered to the best CT, and segmented.
 *
 * \ingroup org_custusx_liver
 */
class org_custusx_liver_EXPORT LiverImportWidget : public BaseWidget
{
	Q_OBJECT
public:
	typedef std::function<void(ImagePtr volume1, ImagePtr volume2)> SegmentationStarter;
	LiverImportWidget(VisServicesPtr services, RegServicesPtr regServices, SegmentationStarter startSegmentation, QWidget* parent = 0);
	static QString getWidgetName();

	struct Imported
	{
		ImagePtr ct; ///< The best CT, the fixed volume for registration
		ImagePtr mr; ///< The best MR
		std::vector<ImagePtr> volumes; ///< All new CT and MR volumes
	};
	static Imported findImported(const std::map<QString, DataPtr>& before, const std::map<QString, DataPtr>& after);

private slots:
	void onImportFinished();
private:
	void import(bool fromUSB);
	void onImported(Imported imported);
	void startSegmentation();
	void raiseOwnDockWidget();
	QWidget* getImportWidget() const;

	VisServicesPtr mServices;
	RegServicesPtr mRegServices;
	SegmentationStarter mStartSegmentation;
	LiverRegistrationRunner* mRegistration;
	QComboBox* mRegistrationType;
	QCheckBox* mRunSegmentation;
	QLabel* mStatus;
	std::map<QString, DataPtr> mDataBefore;
	bool mWaitingForImport = false;
	Imported mImported;
};

} /* namespace cx */

#endif /* CXLIVERIMPORTWIDGET_H_ */
