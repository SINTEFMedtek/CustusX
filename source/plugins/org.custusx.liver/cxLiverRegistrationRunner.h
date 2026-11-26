/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#ifndef CXLIVERREGISTRATIONRUNNER_H_
#define CXLIVERREGISTRATIONRUNNER_H_

#include "org_custusx_liver_Export.h"
#include <memory>
#include <vector>
#include <QObject>
#include <QStringList>
#include "cxForwardDeclarations.h"

namespace cx
{
typedef std::shared_ptr<class ElastixManager> ElastixManagerPtr;
typedef std::shared_ptr<class RegServices> RegServicesPtr;

/**
 * Registers the volumes of a liver exam to one fixed volume with Elastix, one after another.
 * Volumes with the same DICOM frame of reference as another volume are aligned with it already,
 * so only the top volume of each frame of reference is registered, and the others follow it.
 *
 * \ingroup org_custusx_liver
 */
class org_custusx_liver_EXPORT LiverRegistrationRunner : public QObject
{
	Q_OBJECT
public:
	explicit LiverRegistrationRunner(RegServicesPtr services, QObject* parent = 0);
	QString findElastix(); ///< The executable in the Elastix settings, else elastix on the PATH. Empty if not found
	static std::vector<ImagePtr> findVolumesToRegister(ImagePtr fixed, std::vector<ImagePtr> volumes); ///< The top volume of each frame of reference other than the fixed volume's
	static QStringList getParameterFiles(bool deformable); ///< Relative to the Elastix config folder. Mutual information, so they work for CT to CT, MR to CT and MR to MR

	void start(ImagePtr fixed, std::vector<ImagePtr> volumes, bool deformable);
	bool isRunning() const;

signals:
	void progress(QString text);
	void finished();

private:
	void runNext();
	void onRegistrationFinished();
	void restoreParameterFiles();
	ElastixManagerPtr getElastixManager();

	RegServicesPtr mServices;
	ElastixManagerPtr mElastixManager;
	ImagePtr mFixed;
	std::vector<ImagePtr> mQueue;
	int mTotal = 0;
	bool mDeformable = false;
	bool mRunning = false;
	QStringList mPreviousParameterFiles;
};

} /* namespace cx */

#endif /* CXLIVERREGISTRATIONRUNNER_H_ */
