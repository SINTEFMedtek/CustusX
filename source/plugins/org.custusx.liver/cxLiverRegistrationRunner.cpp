/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxLiverRegistrationRunner.h"

#include <set>
#include <QFileInfo>
#include <QStandardPaths>
#include "cxElastixManager.h"
#include "cxElastixParameters.h"
#include "cxElastixExecuter.h"
#include "cxFilePathProperty.h"
#include "cxImage.h"
#include "cxRegServices.h"
#include "cxRegistrationService.h"
#include "cxRegistrationTransform.h"
#include "cxLogger.h"

namespace cx
{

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

QStringList LiverRegistrationRunner::getParameterFiles(bool deformable)
{
	QStringList retval;
	retval << "elastix/par/p_Rigid.txt";
	if (deformable)
	{
		retval << "elastix/par/p_BSpline.txt";
	}
	return retval;
}

std::vector<ImagePtr> LiverRegistrationRunner::findVolumesToRegister(ImagePtr fixed, std::vector<ImagePtr> volumes)
{
	std::map<QString, std::vector<ImagePtr> > frames;
	for (const ImagePtr& volume : volumes)
	{
		QString frame = volume->getDicomFrameOfReferenceUid();
		frames[frame.isEmpty() ? "uid:" + volume->getUid() : frame].push_back(volume);
	}
	QString fixedFrame = fixed ? fixed->getDicomFrameOfReferenceUid() : QString();
	std::vector<ImagePtr> retval;
	for (std::map<QString, std::vector<ImagePtr> >::iterator iter = frames.begin(); iter != frames.end(); ++iter)
	{
		std::set<QString> members;
		for (const ImagePtr& volume : iter->second)
		{
			members.insert(volume->getUid());
		}
		bool fixedFrameGroup = fixed && (members.count(fixed->getUid()) || (!fixedFrame.isEmpty() && (iter->first == fixedFrame)));
		for (const ImagePtr& volume : iter->second)
		{
			bool isTop = !members.count(volume->getParentSpace());
			if (!fixedFrameGroup && isTop)
			{
				retval.push_back(volume);
			}
		}
	}
	return retval;
}

void LiverRegistrationRunner::start(ImagePtr fixed, std::vector<ImagePtr> volumes, bool deformable)
{
	mFixed = fixed;
	mQueue = findVolumesToRegister(fixed, volumes);
	mTotal = int(mQueue.size());
	mDeformable = deformable;
	mRunning = true;
	ElastixParametersPtr parameters = this->getElastixManager()->getParameters();
	mPreviousParameterFiles = QStringList() << parameters->getActiveParameterFile0()->getValue()
											<< parameters->getActiveParameterFile1()->getValue()
											<< parameters->getActiveParameterFile2()->getValue();
	QString elastix = this->findElastix();
	if (elastix != parameters->getActiveExecutable()->getEmbeddedPath().getAbsoluteFilepath())
	{
		parameters->getActiveExecutable()->setValue(elastix);
	}
	QStringList files = getParameterFiles(deformable);
	parameters->getActiveParameterFile0()->setValue(files.value(0));
	parameters->getActiveParameterFile1()->setValue(files.value(1));
	parameters->getActiveParameterFile2()->setValue(files.value(2));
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
		connect(mElastixManager->getExecuter().get(), &TimedBaseAlgorithm::finished, this, &LiverRegistrationRunner::onRegistrationFinished);
	}
	return mElastixManager;
}

void LiverRegistrationRunner::runNext()
{
	if (mQueue.empty() || !mFixed)
	{
		this->restoreParameterFiles();
		mRunning = false;
		emit finished();
	}
	else
	{
		ImagePtr moving = mQueue.front();
		mQueue.erase(mQueue.begin());
		int number = mTotal - int(mQueue.size());
		emit progress(QString("Registering %1 to %2 (%3 of %4)").arg(moving->getName(), mFixed->getName()).arg(number).arg(mTotal));
		moving->get_rMd_History()->setParentSpace(mFixed->getUid());
		mServices->registration()->setFixedData(mFixed);
		mServices->registration()->setMovingData(moving);
		mElastixManager->execute();
	}
}

void LiverRegistrationRunner::onRegistrationFinished()
{
	if (mRunning)
	{
		this->runNext();
	}
}

void LiverRegistrationRunner::restoreParameterFiles()
{
	if (mElastixManager && (mPreviousParameterFiles.size() == 3))
	{
		ElastixParametersPtr parameters = mElastixManager->getParameters();
		parameters->getActiveParameterFile0()->setValue(mPreviousParameterFiles[0]);
		parameters->getActiveParameterFile1()->setValue(mPreviousParameterFiles[1]);
		parameters->getActiveParameterFile2()->setValue(mPreviousParameterFiles[2]);
	}
}

} /* namespace cx */
