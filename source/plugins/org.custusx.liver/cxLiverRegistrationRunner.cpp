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
}

LiverRegistrationRunner::LiverRegistrationRunner(RegServicesPtr services, QObject* parent) :
	QObject(parent),
	mServices(services)
{
}

QString LiverRegistrationRunner::findElastix()
{
	QString configured = mServices ? this->getElastixManager()->getParameters()->getActiveExecutable()->getEmbeddedPath().getAbsoluteFilepath() : QString();
	bool configuredOk = !configured.isEmpty() && QFileInfo(configured).isFile() && QFileInfo(configured).isExecutable();
	return configuredOk ? configured : QStandardPaths::findExecutable("elastix");
}

QStringList LiverRegistrationRunner::getParameterFiles()
{
	return QStringList() << "elastix/par/p_Liver_Rigid.txt" << "elastix/par/p_Liver_BSpline.txt";
}

std::vector<ImagePtr> LiverRegistrationRunner::findVolumesToRegister(ImagePtr fixed, std::vector<ImagePtr> volumes)
{
	std::map<QString, std::vector<ImagePtr> > ctFrames;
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
			if (!sameFrameAsFixed && !members.count(volume->getParentSpace()))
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

Transform3D LiverRegistrationRunner::registerSurfaces(MeshPtr fixedLiver, MeshPtr movingLiver, double* meanDistance)
{
	vtkPolyDataPtr fixed_r = transformPolyData(fixedLiver->getVtkPolyData(), fixedLiver->get_rMd());
	vtkPolyDataPtr moving_r = transformPolyData(movingLiver->getVtkPolyData(), movingLiver->get_rMd());
	vtkSmartPointer<vtkIterativeClosestPointTransform> icp = vtkSmartPointer<vtkIterativeClosestPointTransform>::New();
	icp->SetSource(moving_r);
	icp->SetTarget(fixed_r);
	icp->GetLandmarkTransform()->SetModeToRigidBody();
	icp->StartByMatchingCentroidsOn();
	icp->SetMaximumNumberOfIterations(200);
	icp->SetMaximumNumberOfLandmarks(5000);
	icp->CheckMeanDistanceOn();
	icp->SetMaximumMeanDistance(0.001);
	icp->Modified();
	icp->Update();
	if (meanDistance)
	{
		*meanDistance = icp->GetMeanDistance();
	}
	return Transform3D(icp->GetMatrix());
}

vtkImageDataPtr LiverRegistrationRunner::createMask(ImagePtr image, MeshPtr liver, double dilation)
{
	vtkImageDataPtr base = image->getBaseVtkImageData();
	Transform3D dMm = image->get_rMd().inv() * liver->get_rMd();
	vtkPolyDataPtr liver_d = transformPolyData(liver->getVtkPolyData(), dMm);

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
	stencil->SetOutputOrigin(base->GetOrigin());
	stencil->SetOutputSpacing(base->GetSpacing());
	stencil->SetOutputWholeExtent(base->GetExtent());

	vtkImageDataPtr ones = vtkImageDataPtr::New();
	ones->SetExtent(base->GetExtent());
	ones->SetOrigin(base->GetOrigin());
	ones->SetSpacing(base->GetSpacing());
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

bool LiverRegistrationRunner::writeMask(QString imageFile, vtkImageDataPtr mask, QString maskFile)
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
	QFile raw(QFileInfo(maskFile).absolutePath() + "/" + rawName);
	ok = ok && maskHeader.open(QIODevice::WriteOnly | QIODevice::Text) && raw.open(QIODevice::WriteOnly);
	if (ok)
	{
		QTextStream stream(&maskHeader);
		stream << lines.join("\n") << "\n";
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
	mRunning = true;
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
		bool surfacesRegistered = this->registerLiverSurfaces(moving);
		started = surfacesRegistered && mDeformable && this->startElastix(moving);
	}
	if (!started)
	{
		this->restoreElastixSettings();
		mRunning = false;
		emit finished();
	}
}

bool LiverRegistrationRunner::registerLiverSurfaces(ImagePtr moving)
{
	MeshPtr fixedLiver = findLiverMesh(mServices->patient(), mFixed);
	MeshPtr movingLiver = findLiverMesh(mServices->patient(), moving);
	bool retval = fixedLiver && movingLiver;
	if (retval)
	{
		double meanDistance = 0;
		Transform3D delta = registerSurfaces(fixedLiver, movingLiver, &meanDistance);
		mServices->registration()->setFixedData(mFixed);
		mServices->registration()->setMovingData(moving);
		mServices->registration()->addImage2ImageRegistration(delta, "Liver surfaces (ICP)");
		QString summary = QString("%1: liver surfaces registered, mean distance %2 mm").arg(moving->getName()).arg(meanDistance, 0, 'f', 1);
		report("Liver registration: " + summary);
		emit volumeRegistered(summary);
	}
	else
	{
		QString summary = QString("%1: not registered, the liver is not segmented in %2").arg(moving->getName(), fixedLiver ? moving->getName() : mFixed->getName());
		reportWarning("Liver registration: " + summary);
		emit volumeRegistered(summary);
	}
	return retval;
}

bool LiverRegistrationRunner::startElastix(ImagePtr moving)
{
	QString patientFolder = mServices->patient()->getActivePatientFolder();
	QString maskFolder = patientFolder + "/" + ElastixParameters::getConfigUid() + "/masks";
	QDir().mkpath(maskFolder);
	double dilation = 10;
	QString fixedMask = maskFolder + "/" + mFixed->getUid() + "_liver_mask.mhd";
	QString movingMask = maskFolder + "/" + moving->getUid() + "_liver_mask.mhd";
	bool ok = writeMask(patientFolder + "/" + mFixed->getFilename(), createMask(mFixed, findLiverMesh(mServices->patient(), mFixed), dilation), fixedMask)
			&& writeMask(patientFolder + "/" + moving->getFilename(), createMask(moving, findLiverMesh(mServices->patient(), moving), dilation), movingMask);
	if (ok)
	{
		this->getElastixManager()->getExecuter()->setMasks(fixedMask, movingMask);
		mServices->registration()->setFixedData(mFixed);
		mServices->registration()->setMovingData(moving);
		mElastixRunning = true;
		mElastixMoving = moving;
		emit progress(QString("Deformable registration of %1 with Elastix").arg(moving->getName()));
		mElastixManager->execute();
	}
	else
	{
		reportWarning(QString("Liver registration: could not write the liver masks for %1, so it is registered rigidly only").arg(moving->getName()));
	}
	return ok;
}

void LiverRegistrationRunner::onElastixFinished()
{
	if (mElastixRunning)
	{
		mElastixRunning = false;
		mElastixManager->getExecuter()->setMasks(QString(), QString());
		emit volumeRegistered(QString("%1: Elastix registration inside the liver finished, see the deformed copy").arg(mElastixMoving ? mElastixMoving->getName() : QString()));
		this->runNext();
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
