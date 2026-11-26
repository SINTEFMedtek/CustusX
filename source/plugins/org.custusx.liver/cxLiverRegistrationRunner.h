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
#include "vtkForwardDeclarations.h"
#include "cxTransform3D.h"

namespace cx
{
typedef std::shared_ptr<class ElastixManager> ElastixManagerPtr;
typedef std::shared_ptr<class RegServices> RegServicesPtr;

/**
 * Registers the volumes of a liver exam to one fixed volume, one after another, using their
 * segmented livers: first a rigid registration of the liver surfaces (ICP), then optionally a
 * deformable Elastix registration inside liver masks.
 *
 * Each MR series is registered by itself, as liver MR series are often acquired in different
 * breath-holds. A CT exam is registered by its top volume, and its other series follow it.
 *
 * \ingroup org_custusx_liver
 */
class org_custusx_liver_EXPORT LiverRegistrationRunner : public QObject
{
	Q_OBJECT
public:
	explicit LiverRegistrationRunner(RegServicesPtr services, QObject* parent = 0);
	QString findElastix(); ///< The executable in the Elastix settings, else elastix on the PATH. Empty if not found
	static std::vector<ImagePtr> findVolumesToRegister(ImagePtr fixed, std::vector<ImagePtr> volumes); ///< Every MR series, and the top CT of each other frame of reference
	static QStringList getParameterFiles(); ///< Rigid and B-spline inside liver masks, relative to the Elastix config folder
	static MeshPtr findLiverMesh(PatientModelServicePtr patient, ImagePtr image); ///< The segmented liver of the image
	static Transform3D registerSurfaces(MeshPtr fixedLiver, MeshPtr movingLiver, double* meanDistance); ///< Rigid ICP. The delta to apply to the moving volume's rMd
	static vtkImageDataPtr createMask(ImagePtr image, MeshPtr liver, double dilation); ///< 1 inside the liver grown by dilation (mm), in the image's own voxel grid
	static bool writeMask(QString imageFile, vtkImageDataPtr mask, QString maskFile); ///< With the header of the image file, so the mask is in the same space

	void start(ImagePtr fixed, std::vector<ImagePtr> moving, bool deformable); ///< Registers each moving volume, with the volumes below it
	bool isRunning() const;

signals:
	void progress(QString text);
	void volumeRegistered(QString summary); ///< A short result for each volume
	void finished();

private:
	void runNext();
	void onElastixFinished();
	bool registerLiverSurfaces(ImagePtr moving);
	bool startElastix(ImagePtr moving);
	void restoreElastixSettings();
	ElastixManagerPtr getElastixManager();

	RegServicesPtr mServices;
	ElastixManagerPtr mElastixManager;
	ImagePtr mFixed;
	std::vector<ImagePtr> mQueue;
	int mTotal = 0;
	bool mDeformable = false;
	bool mRunning = false;
	bool mElastixRunning = false;
	ImagePtr mElastixMoving;
	QStringList mPreviousParameterFiles;
};

} /* namespace cx */

#endif /* CXLIVERREGISTRATIONRUNNER_H_ */
