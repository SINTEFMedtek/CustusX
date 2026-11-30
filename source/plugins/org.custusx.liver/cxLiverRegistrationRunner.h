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
#include <set>
#include <QObject>
#include <QStringList>
#include <QFutureWatcher>
#include <QProcess>
#include "cxForwardDeclarations.h"
#include "vtkForwardDeclarations.h"
#include "cxTransform3D.h"

namespace cx
{
typedef std::shared_ptr<class ElastixManager> ElastixManagerPtr;
typedef std::shared_ptr<class RegServices> RegServicesPtr;
class BackgroundTask;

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
	static std::vector<ImagePtr> findVolumesToRegister(ImagePtr fixed, std::vector<ImagePtr> volumes); ///< Every MR series, the top CT of each other frame of reference, and each PET CT. A PET follows its CT
	static QStringList getParameterFiles(); ///< Rigid and B-spline inside liver masks, relative to the Elastix config folder
	static MeshPtr findLiverMesh(PatientModelServicePtr patient, ImagePtr image); ///< The segmented liver of the image
	static vtkPolyDataPtr getLiverInRefSpace(MeshPtr liver); ///< A copy of the liver surface in r
	static vtkPolyDataPtr getLiverInImageSpace(ImagePtr image, MeshPtr liver); ///< A copy of the liver surface in the image's d space
	static vtkImageDataPtr copyGeometry(ImagePtr image); ///< The image's voxel grid, without voxels
	static double meanSurfaceDistance(vtkPolyDataPtr points, vtkPolyDataPtr surface); ///< Mean distance (mm) from the points to the surface
	static constexpr double mMaxRotation = 0.0873; ///< rad, 5 degrees: DICOM orientations are trusted, the patient position may differ slightly
	static Transform3D registerSurfaces(vtkPolyDataPtr fixedLiver_r, vtkPolyDataPtr movingLiver_r, double* distanceBefore, double* distanceAfter); ///< Translation, then a rigid ICP if it rotates at most mMaxRotation. The delta to apply to the moving volume's rMd
	static Vector3D registerTranslation(vtkPolyDataPtr fixedLiver_r, vtkPolyDataPtr movingLiver_r, Vector3D start); ///< ICP without rotation
	static double getRotationAngle(Transform3D transform); ///< rad
	static vtkImageDataPtr createMask(vtkImageDataPtr geometry, vtkPolyDataPtr liver_d, double dilation); ///< 1 inside the liver grown by dilation (mm), in the voxel grid of geometry
	static bool writeMask(QString imageFile, vtkImageDataPtr mask, QString maskFile); ///< With the header of the image file, so the mask is in the same space
	static QString findElastixError(QString logFile); ///< The error description in an Elastix log, if any
	static bool writeMaskHeader(QString imageFile, QString maskFile); ///< The header of the image file, which holds the image's current position after each patient save

	static std::vector<MeshPtr> findSegmentations(PatientModelServicePtr patient, ImagePtr image); ///< The meshes of the image, not deformed copies
	static ImagePtr findChildPet(PatientModelServicePtr patient, ImagePtr image); ///< A PET that follows the image, deformed with it
	static ImagePtr findNewCopy(PatientModelServicePtr patient, ImagePtr image, const std::set<QString>& before); ///< A deformed copy of the image that is not in before
	static std::set<QString> findCopies(PatientModelServicePtr patient, ImagePtr image);
	static std::vector<QString> findPreviousDeformedCopies(PatientModelServicePtr patient, ImagePtr moving, ImagePtr keep); ///< Deformed copies of moving and their meshes, except keep

	void setDeformSegmentations(bool on); ///< Also deform the segmentations of each volume into the deformed copy
	void start(ImagePtr fixed, std::vector<ImagePtr> moving, bool deformable); ///< Registers each moving volume, with the volumes below it
	bool isRunning() const;

signals:
	void started();
	void progress(QString text);
	void stepChanged(int done, int total); ///< Registered volumes of total. total 0 while Elastix runs, as it gives no progress
	void volumeRegistered(QString summary); ///< A short result for each volume
	void finished();

private:
	struct MaskJob
	{
		vtkImageDataPtr geometry;
		vtkPolyDataPtr liver_d;
		QString imageFile;
		QString maskFile;
	};
	struct Job
	{
		vtkPolyDataPtr fixedLiver_r;
		vtkPolyDataPtr movingLiver_r;
		std::vector<MaskJob> masks;
	};
	struct Result
	{
		Transform3D delta = Transform3D::Identity();
		double distanceBefore = 0;
		double distanceAfter = 0;
		bool masksWritten = true;
	};
	struct MeshJob
	{
		vtkPolyDataPtr polyData;
		Transform3D field_M_mesh = Transform3D::Identity();
	};
	static Result compute(Job job);
	static Transform3D refineRigid(vtkPolyDataPtr fixedLiver_r, vtkPolyDataPtr movingLiver_r, Transform3D start); ///< Rigid ICP from start
	static std::vector<vtkPolyDataPtr> deformMeshes(QString fieldFile, std::vector<MeshJob> jobs, Transform3D output_M_field);
	bool startTransformix(ImagePtr deformed);
	void onTransformixFinished();
	void onMeshesDeformed();
	void replacePreviousCopies(ImagePtr deformed);
	void removeElastixResultImages();
	void removeMasks();
	void runNext();
	bool startJob(ImagePtr moving);
	MaskJob createMaskJob(ImagePtr image, MeshPtr liver);
	QString getMaskFile(ImagePtr image) const;
	void onJobFinished();
	void onElastixFinished();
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
	bool mFixedMaskWritten = false;
	bool mElastixRunning = false;
	ImagePtr mMoving;
	MeshPtr mMovingLiver;
	QFutureWatcher<Result>* mWatcher;
	QStringList mPreviousParameterFiles;
	std::shared_ptr<BackgroundTask> mBackgroundTask;
	bool mDeformSegmentations = false;
	Transform3D mFixedFile_ddMd = Transform3D::Identity();
	Transform3D mMovingFile_ddMd = Transform3D::Identity();
	QProcess* mTransformix;
	QFutureWatcher<std::vector<vtkPolyDataPtr> >* mMeshWatcher;
	std::vector<MeshPtr> mMeshesToDeform;
	ImagePtr mDeformedVolume;
	ImagePtr mPet;
	std::set<QString> mCopiesBefore;
	std::set<QString> mPetCopiesBefore;
	QString mFieldFolder;
};

} /* namespace cx */

#endif /* CXLIVERREGISTRATIONRUNNER_H_ */
