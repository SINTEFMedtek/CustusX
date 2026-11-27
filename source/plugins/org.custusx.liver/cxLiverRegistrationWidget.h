/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#ifndef CXLIVERREGISTRATIONWIDGET_H_
#define CXLIVERREGISTRATIONWIDGET_H_

#include "org_custusx_liver_Export.h"
#include <vector>
#include "cxBaseWidget.h"
#include "cxForwardDeclarations.h"

class QComboBox;
class QLabel;
class QCheckBox;
class QProgressBar;
class QListWidget;
class QPushButton;

namespace cx
{
typedef std::shared_ptr<class RegServices> RegServicesPtr;
typedef std::shared_ptr<class StringPropertySelectImage> StringPropertySelectImagePtr;
class LiverRegistrationRunner;
class LiverSegmentationWidget;

/**
 * Registration of liver volumes to a fixed volume by their segmented livers, rigidly by the liver
 * surfaces, and optionally deformably with Elastix inside the livers. The livers are segmented
 * first where they are missing. Used after the import, and on its own, for instance to run a
 * deformable registration after a rigid one.
 *
 * \ingroup org_custusx_liver
 */
class org_custusx_liver_EXPORT LiverRegistrationWidget : public BaseWidget
{
	Q_OBJECT
public:
	enum Type {tRIGID, tDEFORMABLE};
	LiverRegistrationWidget(VisServicesPtr services, RegServicesPtr regServices, LiverSegmentationWidget* segmentation, QWidget* parent = 0);
	static QString getWidgetName();

	void registerVolumes(ImagePtr fixed, std::vector<ImagePtr> moving, Type type); ///< finished() is emitted when done
	bool isBusy() const;
	bool isAvailable() const; ///< Registration services exist
	bool isDeformableAvailable() const; ///< Elastix is found
	static bool isRegistrationCandidate(DataPtr data); ///< An original CT or MR volume, not a deformed copy

signals:
	void registrationStarted();
	void finished();
	void resultReady(std::vector<ImagePtr> volumes, bool deformed); ///< The fixed and registered volumes, after a registration started here

private slots:
	void registerClicked();
	void updateVolumeList();
	void onSegmentationFinished();
	void onRegistrationFinished();
private:
	std::vector<ImagePtr> getCheckedVolumes() const;
	void setBusy(bool busy, QString status);

	VisServicesPtr mServices;
	RegServicesPtr mRegServices;
	LiverSegmentationWidget* mSegmentation;
	LiverRegistrationRunner* mRunner;
	StringPropertySelectImagePtr mFixedSelector;
	QListWidget* mVolumes;
	QComboBox* mType;
	QPushButton* mRegisterButton;
	QLabel* mStatus;
	QCheckBox* mDeformSegmentations;
	QProgressBar* mProgress;
	QLabel* mResults;
	QStringList mResultLines;
	ImagePtr mFixed;
	std::vector<ImagePtr> mMoving;
	bool mDeformable = false;
	bool mStartedHere = false;
	bool mSegmentingLivers = false;
	bool mBusy = false;
};

} /* namespace cx */

#endif /* CXLIVERREGISTRATIONWIDGET_H_ */
