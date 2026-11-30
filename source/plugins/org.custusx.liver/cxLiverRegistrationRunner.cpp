/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxLiverRegistrationRunner.h"

#include <set>
#include <cmath>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTextStream>
#include <vtkImageData.h>
#include <vtkImageStencil.h>
#include <vtkIterativeClosestPointTransform.h>
#include <vtkLandmarkTransform.h>
#include <vtkMatrix4x4.h>
#include <vtkPolyData.h>
#include <vtkPolyDataNormals.h>
#include <vtkPolyDataToImageStencil.h>
#include <vtkTransform.h>
#include <vtkTransformPolyDataFilter.h>
#include <vtkWarpVector.h>
#include <vtkDataSetAttributes.h>
#include <vtkCellLocator.h>
#include <QtConcurrent/QtConcurrentRun>
#include "cxElastixManager.h"
#include "cxElastixParameters.h"
#include "cxElastixExecuter.h"
#include "cxFilePathProperty.h"
#include "cxImage.h"
#include "cxMesh.h"
#include "cxPatientModelService.h"
#include "cxRegServices.h"
#include "cxRegistrationService.h"
#include "cxRegistrationTransform.h"
#include "cxLogger.h"
#include "cxBackgroundTasks.h"
#include "cxCustomMetaImage.h"
#include "cxLiverMeshDeformer.h"

namespace cx
{

namespace
{
vtkPolyDataPtr transformPolyData(vtkPolyDataPtr input, Transform3D M)
{
	vtkTransformPolyDataFilterPtr filter = vtkTransformPolyDataFilterPtr::New();
	filter->SetInputData(input);
	filter->SetTransform(M.getVtkTransform());
	filter->Update();
	return filter->GetOutput();
}

Vector3D getCentroid(vtkPolyDataPtr polydata)
{
	Vector3D sum(0, 0, 0);
	vtkIdType count = polydata->GetNumberOfPoints();
	for (vtkIdType i = 0; i < count; ++i)
	{
		double* point = polydata->GetPoint(i);
		sum += Vector3D(point[0], point[1], point[2]);
	}
	return (count > 0) ? Vector3D(sum / double(count)) : sum;
}
}

LiverRegistrationRunner::LiverRegistrationRunner(RegServicesPtr services, QObject* parent) :
	QObject(parent),
	mServices(services),
	mWatcher(new QFutureWatcher<Result>(this)),
	mTransformix(new QProcess(this)),
	mMeshWatcher(new QFutureWatcher<std::vector<vtkPolyDataPtr> >(this))
{
	connect(mWatcher, &QFutureWatcherBase::finished, this, &LiverRegistrationRunner::onJobFinished);
	connect(mTransformix, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, &LiverRegistrationRunner::onTransformixFinished);
	connect(mMeshWatcher, &QFutureWatcherBase::finished, this, &LiverRegistrationRunner::onMeshesDeformed);
	connect(mTransformix, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error)
	{
		if (error == QProcess::FailedToStart)
		{
			this->onTransformixFinished();
		}
	});
}

void LiverRegistrationRunner::setDeformSegmentations(bool on)
{
	mDeformSegmentations = on;
}

std::vector<MeshPtr> LiverRegistrationRunner::findSegmentations(PatientModelServicePtr patient, ImagePtr image)
{
	std::vector<MeshPtr> retval;
	std::map<QString, MeshPtr> meshes = image ? patient->getDataOfType<Mesh>() : std::map<QString, MeshPtr>();
	for (std::map<QString, MeshPtr>::iterator iter = meshes.begin(); iter != meshes.end(); ++iter)
	{
		if (iter->second->getParentSpace() == image->getUid())
		{
			retval.push_back(iter->second);
		}
	}
	return retval;
}

ImagePtr LiverRegistrationRunner::findChildPet(PatientModelServicePtr patient, ImagePtr image)
{
	ImagePtr retval;
	std::map<QString, ImagePtr> images = image ? patient->getDataOfType<Image>() : std::map<QString, ImagePtr>();
	for (std::map<QString, ImagePtr>::iterator iter = images.begin(); iter != images.end(); ++iter)
	{
		bool isPet = (iter->second->getModality() == imPET) && !iter->first.contains("_nl");
		retval = (!retval && isPet && (iter->second->getParentSpace() == image->getUid())) ? iter->second : retval;
	}
	return retval;
}

std::set<QString> LiverRegistrationRunner::findCopies(PatientModelServicePtr patient, ImagePtr image)
{
	std::set<QString> retval;
	std::map<QString, ImagePtr> images = image ? patient->getDataOfType<Image>() : std::map<QString, ImagePtr>();
	for (std::map<QString, ImagePtr>::iterator iter = images.begin(); iter != images.end(); ++iter)
	{
		if (iter->first.startsWith(image->getUid() + "_nl"))
		{
			retval.insert(iter->first);
		}
	}
	return retval;
}

ImagePtr LiverRegistrationRunner::findNewCopy(PatientModelServicePtr patient, ImagePtr image, const std::set<QString>& before)
{
	ImagePtr retval;
	std::set<QString> now = findCopies(patient, image);
	for (const QString& uid : now)
	{
		retval = before.count(uid) ? retval : patient->getData<Image>(uid);
	}
	return retval;
}

std::vector<QString> LiverRegistrationRunner::findPreviousDeformedCopies(PatientModelServicePtr patient, ImagePtr moving, ImagePtr keep)
{
	std::vector<QString> retval;
	std::map<QString, DataPtr> all = patient->getDatas();
	std::set<QString> copies;
	for (std::map<QString, DataPtr>::iterator iter = all.begin(); iter != all.end(); ++iter)
	{
		bool isCopy = std::dynamic_pointer_cast<Image>(iter->second) && iter->first.startsWith(moving->getUid() + "_nl");
		if (isCopy && !(keep && (iter->first == keep->getUid())))
		{
			copies.insert(iter->first);
			retval.push_back(iter->first);
		}
	}
	for (std::map<QString, DataPtr>::iterator iter = all.begin(); iter != all.end(); ++iter)
	{
		if (copies.count(iter->second->getParentSpace()) && !copies.count(iter->first))
		{
			retval.push_back(iter->first);
		}
	}
	return retval;
}

QString LiverRegistrationRunner::findElastix()
{
	QString configured = mServices ? this->getElastixManager()->getParameters()->getActiveExecutable()->getEmbeddedPath().getAbsoluteFilepath() : QString();
	bool configuredOk = !configured.isEmpty() && QFileInfo(configured).isFile() && QFileInfo(configured).isExecutable();
	return configuredOk ? configured : QStandardPaths::findExecutable("elastix");
}

QStringList LiverRegistrationRunner::getParameterFiles()
{
	return QStringList() << "elastix/par/p_Liver_BSpline.txt";
}

std::vector<ImagePtr> LiverRegistrationRunner::findVolumesToRegister(ImagePtr fixed, std::vector<ImagePtr> volumes)
{
	std::map<QString, std::vector<ImagePtr> > ctFrames;
	std::set<QString> others;
	std::vector<ImagePtr> retval;
	for (const ImagePtr& volume : volumes)
	{
		QString frame = volume->getDicomFrameOfReferenceUid();
		bool isFixed = fixed && (volume->getUid() == fixed->getUid());
		if (!isFixed && (volume->getModality() == imMR))
		{
			retval.push_back(volume);
		}
		else if (!isFixed)
		{
			ctFrames[frame.isEmpty() ? "uid:" + volume->getUid() : frame].push_back(volume);
			others.insert(volume->getUid());
		}
	}
	QString fixedFrame = fixed ? fixed->getDicomFrameOfReferenceUid() : QString();
	for (std::map<QString, std::vector<ImagePtr> >::iterator iter = ctFrames.begin(); iter != ctFrames.end(); ++iter)
	{
		std::set<QString> members;
		for (const ImagePtr& volume : iter->second)
		{
			members.insert(volume->getUid());
		}
		bool sameFrameAsFixed = !fixedFrame.isEmpty() && (iter->first == fixedFrame);
		for (const ImagePtr& volume : iter->second)
		{
			bool isPetCt = (volume->getImageType() == istPET_CT);
			bool followsItsCt = (volume->getModality() == imPET) && others.count(volume->getParentSpace());
			if ((!sameFrameAsFixed || isPetCt) && !members.count(volume->getParentSpace()) && !followsItsCt)
			{
				retval.push_back(volume);
			}
		}
	}
	return retval;
}

MeshPtr LiverRegistrationRunner::findLiverMesh(PatientModelServicePtr patient, ImagePtr image)
{
	MeshPtr retval;
	std::map<QString, MeshPtr> livers = image ? patient->getDataOfType<Mesh>(otLIVER) : std::map<QString, MeshPtr>();
	for (std::map<QString, MeshPtr>::iterator iter = livers.begin(); iter != livers.end(); ++iter)
	{
		retval = (iter->second && (iter->second->getParentSpace() == image->getUid())) ? iter->second : retval;
	}
	return retval;
}

vtkPolyDataPtr LiverRegistrationRunner::getLiverInRefSpace(MeshPtr liver)
{
	return transformPolyData(liver->getVtkPolyData(), liver->get_rMd());
}

vtkPolyDataPtr LiverRegistrationRunner::getLiverInImageSpace(ImagePtr image, MeshPtr liver)
{
	return transformPolyData(liver->getVtkPolyData(), image->get_rMd().inv() * liver->get_rMd());
}

vtkImageDataPtr LiverRegistrationRunner::copyGeometry(ImagePtr image)
{
	vtkImageDataPtr base = image->getBaseVtkImageData();
	vtkImageDataPtr retval = vtkImageDataPtr::New();
	retval->SetExtent(base->GetExtent());
	retval->SetOrigin(base->GetOrigin());
	retval->SetSpacing(base->GetSpacing());
	return retval;
}

double LiverRegistrationRunner::meanSurfaceDistance(vtkPolyDataPtr points, vtkPolyDataPtr surface)
{
	vtkSmartPointer<vtkCellLocator> locator = vtkSmartPointer<vtkCellLocator>::New();
	locator->SetDataSet(surface);
	locator->BuildLocator();
	vtkIdType count = points->GetNumberOfPoints();
	vtkIdType step = std::max<vtkIdType>(1, count / 5000);
	double sum = 0;
	int used = 0;
	for (vtkIdType i = 0; (i < count) && (surface->GetNumberOfCells() > 0); i += step)
	{
		double closest[3];
		vtkIdType cellId;
		int subId;
		double distance2 = 0;
		locator->FindClosestPoint(points->GetPoint(i), closest, cellId, subId, distance2);
		sum += std::sqrt(distance2);
		++used;
	}
	return used ? sum / used : 0;
}

Vector3D LiverRegistrationRunner::registerTranslation(vtkPolyDataPtr fixedLiver_r, vtkPolyDataPtr movingLiver_r, Vector3D start)
{
	vtkSmartPointer<vtkCellLocator> locator = vtkSmartPointer<vtkCellLocator>::New();
	locator->SetDataSet(fixedLiver_r);
	locator->BuildLocator();
	vtkIdType count = movingLiver_r->GetNumberOfPoints();
	vtkIdType step = std::max<vtkIdType>(1, count / 5000);
	Vector3D retval = start;
	bool converged = (fixedLiver_r->GetNumberOfCells() == 0) || (count == 0);
	for (int iteration = 0; (iteration < 200) && !converged; ++iteration)
	{
		Vector3D sum(0, 0, 0);
		int used = 0;
		for (vtkIdType i = 0; i < count; i += step)
		{
			double* point = movingLiver_r->GetPoint(i);
			Vector3D moved = Vector3D(point[0], point[1], point[2]) + retval;
			double closest[3];
			vtkIdType cellId;
			int subId;
			double distance2 = 0;
			locator->FindClosestPoint(moved.data(), closest, cellId, subId, distance2);
			sum += Vector3D(closest[0], closest[1], closest[2]) - moved;
			++used;
		}
		Vector3D change = sum / double(used);
		retval += change;
		converged = change.norm() < 0.01;
	}
	return retval;
}

Transform3D LiverRegistrationRunner::refineRigid(vtkPolyDataPtr fixedLiver_r, vtkPolyDataPtr movingLiver_r, Transform3D start)
{
	vtkSmartPointer<vtkIterativeClosestPointTransform> icp = vtkSmartPointer<vtkIterativeClosestPointTransform>::New();
	icp->SetSource(transformPolyData(movingLiver_r, start));
	icp->SetTarget(fixedLiver_r);
	icp->GetLandmarkTransform()->SetModeToRigidBody();
	icp->StartByMatchingCentroidsOff();
	icp->SetMaximumNumberOfIterations(200);
	icp->SetMaximumNumberOfLandmarks(5000);
	icp->CheckMeanDistanceOn();
	icp->SetMaximumMeanDistance(0.001);
	icp->Modified();
	icp->Update();
	return Transform3D(icp->GetMatrix()) * start;
}

double LiverRegistrationRunner::getRotationAngle(Transform3D transform)
{
	return Eigen::AngleAxisd(Eigen::Matrix3d(transform.linear())).angle();
}

Transform3D LiverRegistrationRunner::registerSurfaces(vtkPolyDataPtr fixedLiver_r, vtkPolyDataPtr movingLiver_r, double* distanceBefore, double* distanceAfter)
{
	Transform3D fromPosition = createTransformTranslate(registerTranslation(fixedLiver_r, movingLiver_r, Vector3D(0, 0, 0)));
	Transform3D fromCentroids = createTransformTranslate(registerTranslation(fixedLiver_r, movingLiver_r, getCentroid(fixedLiver_r) - getCentroid(movingLiver_r)));
	double positionDistance = meanSurfaceDistance(transformPolyData(movingLiver_r, fromPosition), fixedLiver_r);
	double centroidDistance = meanSurfaceDistance(transformPolyData(movingLiver_r, fromCentroids), fixedLiver_r);
	Transform3D translation = (positionDistance <= centroidDistance) ? fromPosition : fromCentroids;
	Transform3D rigid = refineRigid(fixedLiver_r, movingLiver_r, translation);
	bool smallRotation = getRotationAngle(rigid) <= mMaxRotation;
	bool closer = meanSurfaceDistance(transformPolyData(movingLiver_r, rigid), fixedLiver_r) < std::min(positionDistance, centroidDistance);
	Transform3D retval = (smallRotation && closer) ? rigid : translation;
	if (distanceBefore)
	{
		*distanceBefore = meanSurfaceDistance(movingLiver_r, fixedLiver_r);
	}
	if (distanceAfter)
	{
		*distanceAfter = meanSurfaceDistance(transformPolyData(movingLiver_r, retval), fixedLiver_r);
	}
	return retval;
}

vtkImageDataPtr LiverRegistrationRunner::createMask(vtkImageDataPtr geometry, vtkPolyDataPtr liver_d, double dilation)
{
	vtkSmartPointer<vtkPolyDataNormals> normals = vtkSmartPointer<vtkPolyDataNormals>::New();
	normals->SetInputData(liver_d);
	normals->ComputePointNormalsOn();
	normals->AutoOrientNormalsOn();
	normals->SplittingOff();
	vtkSmartPointer<vtkWarpVector> grow = vtkSmartPointer<vtkWarpVector>::New();
	grow->SetInputConnection(normals->GetOutputPort());
	grow->SetInputArrayToProcess(0, 0, 0, vtkDataObject::FIELD_ASSOCIATION_POINTS, vtkDataSetAttributes::NORMALS);
	grow->SetScaleFactor(dilation);

	vtkSmartPointer<vtkPolyDataToImageStencil> stencil = vtkSmartPointer<vtkPolyDataToImageStencil>::New();
	stencil->SetInputConnection(grow->GetOutputPort());
	stencil->SetOutputOrigin(geometry->GetOrigin());
	stencil->SetOutputSpacing(geometry->GetSpacing());
	stencil->SetOutputWholeExtent(geometry->GetExtent());

	vtkImageDataPtr ones = vtkImageDataPtr::New();
	ones->SetExtent(geometry->GetExtent());
	ones->SetOrigin(geometry->GetOrigin());
	ones->SetSpacing(geometry->GetSpacing());
	ones->AllocateScalars(VTK_UNSIGNED_CHAR, 1);
	unsigned char* data = static_cast<unsigned char*>(ones->GetScalarPointer());
	std::fill(data, data + ones->GetNumberOfPoints(), 1);

	vtkSmartPointer<vtkImageStencil> mask = vtkSmartPointer<vtkImageStencil>::New();
	mask->SetInputData(ones);
	mask->SetStencilConnection(stencil->GetOutputPort());
	mask->ReverseStencilOff();
	mask->SetBackgroundValue(0);
	mask->Update();
	return mask->GetOutput();
}

QString LiverRegistrationRunner::findElastixError(QString logFile)
{
	QFile log(logFile);
	QStringList errors;
	bool ok = log.open(QIODevice::ReadOnly | QIODevice::Text);
	while (ok && !log.atEnd())
	{
		QString line = QString::fromUtf8(log.readLine()).trimmed();
		if (line.startsWith("Description:"))
		{
			errors << line.mid(QString("Description:").size()).trimmed();
		}
	}
	errors.removeDuplicates();
	return errors.join(" ");
}

bool LiverRegistrationRunner::writeMaskHeader(QString imageFile, QString maskFile)
{
	QFile header(imageFile);
	bool ok = header.open(QIODevice::ReadOnly | QIODevice::Text);
	QStringList lines;
	QString rawName = QFileInfo(maskFile).completeBaseName() + ".raw";
	while (ok && !header.atEnd())
	{
		QString line = QString::fromUtf8(header.readLine()).trimmed();
		QString key = line.section('=', 0, 0).trimmed();
		if (key == "ElementType")
		{
			line = "ElementType = MET_UCHAR";
		}
		else if (key == "ElementNumberOfChannels")
		{
			line = "ElementNumberOfChannels = 1";
		}
		else if (key == "CompressedData")
		{
			line = "CompressedData = False";
		}
		else if (key == "ElementDataFile")
		{
			line = "ElementDataFile = " + rawName;
		}
		if (key != "CompressedDataSize")
		{
			lines << line;
		}
	}
	QFile maskHeader(maskFile);
	ok = ok && maskHeader.open(QIODevice::WriteOnly | QIODevice::Text);
	if (ok)
	{
		QTextStream stream(&maskHeader);
		stream << lines.join("\n") << "\n";
	}
	return ok;
}

bool LiverRegistrationRunner::writeMask(QString imageFile, vtkImageDataPtr mask, QString maskFile)
{
	QFile raw(QFileInfo(maskFile).absolutePath() + "/" + QFileInfo(maskFile).completeBaseName() + ".raw");
	bool ok = writeMaskHeader(imageFile, maskFile) && raw.open(QIODevice::WriteOnly);
	if (ok)
	{
		qint64 size = mask->GetNumberOfPoints();
		ok = raw.write(static_cast<const char*>(mask->GetScalarPointer()), size) == size;
	}
	return ok;
}

void LiverRegistrationRunner::start(ImagePtr fixed, std::vector<ImagePtr> moving, bool deformable)
{
	mFixed = fixed;
	mQueue.clear();
	for (const ImagePtr& volume : moving)
	{
		if (volume && fixed && (volume->getUid() != fixed->getUid()))
		{
			mQueue.push_back(volume);
		}
	}
	mTotal = int(mQueue.size());
	mDeformable = deformable;
	mFixedMaskWritten = false;
	mRunning = true;
	mDeformedVolume.reset();
	mBackgroundTask.reset(new BackgroundTask("Liver registration"));
	emit started();
	for (const ImagePtr& moving : mQueue)
	{
		moving->get_rMd_History()->setParentSpace(mFixed->getUid());
	}
	if (mDeformable)
	{
		ElastixParametersPtr parameters = this->getElastixManager()->getParameters();
		mPreviousParameterFiles = QStringList() << parameters->getActiveParameterFile0()->getValue()
												<< parameters->getActiveParameterFile1()->getValue()
												<< parameters->getActiveParameterFile2()->getValue();
		QString elastix = this->findElastix();
		if (elastix != parameters->getActiveExecutable()->getEmbeddedPath().getAbsoluteFilepath())
		{
			parameters->getActiveExecutable()->setValue(elastix);
		}
		QStringList files = getParameterFiles();
		parameters->getActiveParameterFile0()->setValue(files.value(0));
		parameters->getActiveParameterFile1()->setValue(files.value(1));
		parameters->getActiveParameterFile2()->setValue(QString());
	}
	this->runNext();
}

bool LiverRegistrationRunner::isRunning() const
{
	return mRunning;
}

ElastixManagerPtr LiverRegistrationRunner::getElastixManager()
{
	if (!mElastixManager)
	{
		mElastixManager.reset(new ElastixManager(mServices));
		mElastixManager->getExecuter()->setStartFromCenters(false);
		connect(mElastixManager->getExecuter().get(), &TimedBaseAlgorithm::finished, this, &LiverRegistrationRunner::onElastixFinished);
	}
	return mElastixManager;
}

void LiverRegistrationRunner::runNext()
{
	bool started = false;
	while (!started && !mQueue.empty() && mFixed)
	{
		ImagePtr moving = mQueue.front();
		mQueue.erase(mQueue.begin());
		int number = mTotal - int(mQueue.size());
		emit progress(QString("Registering %1 to %2 (%3 of %4)").arg(moving->getName(), mFixed->getName()).arg(number).arg(mTotal));
		emit stepChanged(number - 1, mTotal);
		started = this->startJob(moving);
	}
	if (!started)
	{
		this->restoreElastixSettings();
		this->removeMasks();
		mRunning = false;
		mBackgroundTask.reset();
		emit finished();
	}
}

QString LiverRegistrationRunner::getMaskFile(ImagePtr image) const
{
	QString maskFolder = mServices->patient()->getActivePatientFolder() + "/" + ElastixParameters::getConfigUid() + "/masks";
	return maskFolder + "/" + image->getUid() + "_liver_mask.mhd";
}

LiverRegistrationRunner::MaskJob LiverRegistrationRunner::createMaskJob(ImagePtr image, MeshPtr liver)
{
	MaskJob retval;
	retval.geometry = copyGeometry(image);
	retval.liver_d = getLiverInImageSpace(image, liver);
	retval.imageFile = mServices->patient()->getActivePatientFolder() + "/" + image->getFilename();
	retval.maskFile = this->getMaskFile(image);
	return retval;
}

bool LiverRegistrationRunner::startJob(ImagePtr moving)
{
	MeshPtr fixedLiver = findLiverMesh(mServices->patient(), mFixed);
	MeshPtr movingLiver = findLiverMesh(mServices->patient(), moving);
	bool retval = fixedLiver && movingLiver;
	if (retval)
	{
		Job job;
		job.fixedLiver_r = getLiverInRefSpace(fixedLiver);
		job.movingLiver_r = getLiverInRefSpace(movingLiver);
		if (mDeformable && !mFixedMaskWritten)
		{
			job.masks.push_back(this->createMaskJob(mFixed, fixedLiver));
		}
		if (mDeformable)
		{
			job.masks.push_back(this->createMaskJob(moving, movingLiver));
			QDir().mkpath(QFileInfo(this->getMaskFile(moving)).absolutePath());
		}
		mMoving = moving;
		mMovingLiver = movingLiver;
		mWatcher->setFuture(QtConcurrent::run([job]() { return LiverRegistrationRunner::compute(job); }));
	}
	else
	{
		QString summary = QString("%1: not registered, the liver is not segmented in %2").arg(moving->getName(), fixedLiver ? moving->getName() : mFixed->getName());
		reportWarning("Liver registration: " + summary);
		emit volumeRegistered(summary);
	}
	return retval;
}

LiverRegistrationRunner::Result LiverRegistrationRunner::compute(Job job)
{
	Result retval;
	retval.delta = registerSurfaces(job.fixedLiver_r, job.movingLiver_r, &retval.distanceBefore, &retval.distanceAfter);
	double dilation = 10;
	for (const MaskJob& mask : job.masks)
	{
		retval.masksWritten = retval.masksWritten && writeMask(mask.imageFile, createMask(mask.geometry, mask.liver_d, dilation), mask.maskFile);
	}
	return retval;
}

void LiverRegistrationRunner::onJobFinished()
{
	Result result = mWatcher->result();
	mServices->registration()->setFixedData(mFixed);
	mServices->registration()->setMovingData(mMoving);
	mServices->registration()->addImage2ImageRegistration(result.delta, "Liver surfaces (ICP)");
	QString summary = QString("%1: liver surfaces registered, mean distance %2 mm (was %3 mm)")
			.arg(mMoving->getName()).arg(result.distanceAfter, 0, 'f', 1).arg(result.distanceBefore, 0, 'f', 1);
	report("Liver registration: " + summary);
	emit volumeRegistered(summary);
	mFixedMaskWritten = mFixedMaskWritten || (mDeformable && result.masksWritten);
	bool elastixStarted = false;
	if (mDeformable && !result.masksWritten)
	{
		reportWarning(QString("Liver registration: could not write the liver masks for %1, so it is registered rigidly only").arg(mMoving->getName()));
	}
	else if (mDeformable)
	{
		elastixStarted = this->startElastix(mMoving);
	}
	if (!elastixStarted)
	{
		this->runNext();
	}
}

bool LiverRegistrationRunner::startElastix(ImagePtr moving)
{
	QString patientFolder = mServices->patient()->getActivePatientFolder();
	bool retval = writeMaskHeader(patientFolder + "/" + mFixed->getFilename(), this->getMaskFile(mFixed))
			&& writeMaskHeader(patientFolder + "/" + moving->getFilename(), this->getMaskFile(moving));
	if (retval)
	{
		mFixedFile_ddMd = CustomMetaImage::create(patientFolder + "/" + mFixed->getFilename())->readTransform();
		mMovingFile_ddMd = CustomMetaImage::create(patientFolder + "/" + moving->getFilename())->readTransform();
		this->getElastixManager()->getExecuter()->setMasks(this->getMaskFile(mFixed), this->getMaskFile(moving));
		mPet = findChildPet(mServices->patient(), moving);
		mCopiesBefore = findCopies(mServices->patient(), moving);
		mPetCopiesBefore = findCopies(mServices->patient(), mPet);
		mElastixManager->getParameters()->setDeformImage(mPet ? mPet->getUid() : QString());
		mServices->registration()->setFixedData(mFixed);
		mServices->registration()->setMovingData(moving);
		mElastixRunning = true;
		emit progress(QString("Deformable registration of %1 with Elastix (%2 of %3)").arg(moving->getName()).arg(mTotal - int(mQueue.size())).arg(mTotal));
		emit stepChanged(0, 0);
		mElastixManager->execute();
	}
	else
	{
		reportWarning(QString("Liver registration: could not write the liver masks for %1, so it is registered rigidly only").arg(moving->getName()));
	}
	return retval;
}

void LiverRegistrationRunner::onElastixFinished()
{
	if (mElastixRunning && !mElastixManager->getExecuter()->isRunning())
	{
		mElastixRunning = false;
		mElastixManager->getExecuter()->setMasks(QString(), QString());
		ImagePtr deformed = findNewCopy(mServices->patient(), mMoving, mCopiesBefore);
		bool newCopy = bool(deformed);
		ImagePtr deformedPet = findNewCopy(mServices->patient(), mPet, mPetCopiesBefore);
		if (deformedPet)
		{
			deformedPet->get_rMd_History()->setParentSpace(deformed ? deformed->getUid() : mFixed->getUid());
			std::vector<QString> previous = findPreviousDeformedCopies(mServices->patient(), mPet, deformedPet);
			for (const QString& uid : previous)
			{
				mServices->patient()->removeData(uid);
			}
		}
		QString error = findElastixError(mElastixManager->getExecuter()->getLastOutdir() + "/elastix.log");
		QString petText = deformedPet ? QString(", and its PET in %1").arg(deformedPet->getName()) : QString();
		QString summary = newCopy ? QString("%1: Elastix deformed it inside the liver, in the copy %2%3").arg(mMoving->getName(), deformed->getName(), petText)
								  : QString("%1: Elastix failed%2").arg(mMoving->getName(), error.isEmpty() ? QString() : ": " + error);
		if (newCopy)
		{
			report("Liver registration: " + summary);
		}
		else
		{
			reportWarning("Liver registration: " + summary);
		}
		emit volumeRegistered(summary);
		if (newCopy)
		{
			this->replacePreviousCopies(deformed);
		}
		bool deforming = newCopy && mDeformSegmentations && this->startTransformix(deformed);
		if (!deforming)
		{
			this->removeElastixResultImages();
			this->runNext();
		}
	}
}

void LiverRegistrationRunner::replacePreviousCopies(ImagePtr deformed)
{
	deformed->get_rMd_History()->setParentSpace(mFixed->getUid());
	std::vector<QString> previous = findPreviousDeformedCopies(mServices->patient(), mMoving, deformed);
	for (const QString& uid : previous)
	{
		mServices->patient()->removeData(uid);
	}
}

bool LiverRegistrationRunner::startTransformix(ImagePtr deformed)
{
	mMeshesToDeform = findSegmentations(mServices->patient(), mMoving);
	QString outdir = mElastixManager->getExecuter()->getLastOutdir();
	QString transformParameters;
	for (int i = 0; QFileInfo::exists(QString("%1/TransformParameters.%2.txt").arg(outdir).arg(i)); ++i)
	{
		transformParameters = QString("%1/TransformParameters.%2.txt").arg(outdir).arg(i);
	}
	mFieldFolder = outdir + "/field";
	QDir().mkpath(mFieldFolder);
	QString fieldParameters = mFieldFolder + "/field_parameters.txt";
	double fieldSpacing = 3;
	bool retval = !mMeshesToDeform.empty() && LiverMeshDeformer::writeFieldParameters(transformParameters, fieldParameters, fieldSpacing);
	if (retval)
	{
		mDeformedVolume = deformed;
		mElastixManager->getExecuter()->setProcessEnvironment(mTransformix);
		emit progress(QString("Deforming the segmentations of %1").arg(mMoving->getName()));
		emit stepChanged(0, 0);
		mTransformix->start(mElastixManager->getExecuter()->getTransformixApplication(),
							QStringList() << "-def" << "all" << "-out" << mFieldFolder << "-tp" << fieldParameters);
	}
	return retval;
}

void LiverRegistrationRunner::onTransformixFinished()
{
	std::vector<MeshJob> jobs;
	for (const MeshPtr& mesh : mMeshesToDeform)
	{
		MeshJob job;
		job.polyData = vtkPolyDataPtr::New();
		job.polyData->DeepCopy(mesh->getVtkPolyData());
		job.field_M_mesh = mMovingFile_ddMd * mMoving->get_rMd().inv() * mesh->get_rMd();
		jobs.push_back(job);
	}
	QString fieldFile = mFieldFolder + "/deformationField.mhd";
	Transform3D output_M_field = mFixedFile_ddMd.inv();
	mMeshWatcher->setFuture(QtConcurrent::run([fieldFile, jobs, output_M_field]() { return LiverRegistrationRunner::deformMeshes(fieldFile, jobs, output_M_field); }));
}

std::vector<vtkPolyDataPtr> LiverRegistrationRunner::deformMeshes(QString fieldFile, std::vector<MeshJob> jobs, Transform3D output_M_field)
{
	std::vector<vtkPolyDataPtr> retval;
	LiverMeshDeformer::Field field = LiverMeshDeformer::readField(fieldFile);
	for (const MeshJob& job : jobs)
	{
		if (field.displacement)
		{
			retval.push_back(LiverMeshDeformer::deform(field, job.polyData, job.field_M_mesh, output_M_field));
		}
	}
	return retval;
}

void LiverRegistrationRunner::onMeshesDeformed()
{
	std::vector<vtkPolyDataPtr> deformed = mMeshWatcher->result();
	bool ok = mDeformedVolume && (deformed.size() == mMeshesToDeform.size());
	for (unsigned i = 0; ok && (i < deformed.size()); ++i)
	{
		MeshPtr original = mMeshesToDeform[i];
		MeshPtr mesh = mServices->patient()->createSpecificData<Mesh>(original->getUid() + "_nl%1", original->getName() + " nl%1");
		mesh->setVtkPolyData(deformed[i]);
		mesh->setColor(original->getColor());
		mesh->setOrganType(original->getOrganType());
		mesh->get_rMd_History()->setRegistration(mFixed->get_rMd());
		mesh->get_rMd_History()->setParentSpace(mDeformedVolume->getUid());
		mServices->patient()->insertData(mesh);
	}
	MeshPtr fixedLiver = findLiverMesh(mServices->patient(), mFixed);
	double liverDistance = -1;
	for (unsigned i = 0; ok && fixedLiver && (i < deformed.size()); ++i)
	{
		if (mMeshesToDeform[i]->getOrganType() == otLIVER)
		{
			liverDistance = meanSurfaceDistance(transformPolyData(deformed[i], mFixed->get_rMd()), getLiverInRefSpace(fixedLiver));
		}
	}
	QString distance = (liverDistance >= 0) ? QString(", mean liver surface distance %1 mm").arg(liverDistance, 0, 'f', 1) : QString();
	QString summary = ok ? QString("%1: deformed %2 segmentations into %3%4").arg(mMoving->getName()).arg(deformed.size()).arg(mDeformedVolume->getName(), distance)
						 : QString("%1: the segmentations could not be deformed").arg(mMoving->getName());
	if (ok)
	{
		report("Liver registration: " + summary);
	}
	else
	{
		reportWarning("Liver registration: " + summary);
	}
	emit volumeRegistered(summary);
	QDir(mFieldFolder).removeRecursively();
	this->removeElastixResultImages();
	this->runNext();
}

void LiverRegistrationRunner::removeElastixResultImages()
{
	QDir outdir(mElastixManager ? mElastixManager->getExecuter()->getLastOutdir() : QString());
	QStringList results = outdir.path().isEmpty() ? QStringList() : outdir.entryList(QStringList() << "result.*", QDir::Files);
	for (const QString& file : results)
	{
		outdir.remove(file);
	}
}

void LiverRegistrationRunner::removeMasks()
{
	QString patientFolder = mServices ? mServices->patient()->getActivePatientFolder() : QString();
	if (!patientFolder.isEmpty() && mFixed)
	{
		QDir(QFileInfo(this->getMaskFile(mFixed)).absolutePath()).removeRecursively();
	}
}

void LiverRegistrationRunner::restoreElastixSettings()
{
	if (mElastixManager && (mPreviousParameterFiles.size() == 3))
	{
		ElastixParametersPtr parameters = mElastixManager->getParameters();
		parameters->getActiveParameterFile0()->setValue(mPreviousParameterFiles[0]);
		parameters->getActiveParameterFile1()->setValue(mPreviousParameterFiles[1]);
		parameters->getActiveParameterFile2()->setValue(mPreviousParameterFiles[2]);
		mPreviousParameterFiles.clear();
	}
}

} /* namespace cx */
