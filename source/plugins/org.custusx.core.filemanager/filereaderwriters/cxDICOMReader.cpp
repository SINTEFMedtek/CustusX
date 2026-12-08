/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxDICOMReader.h"
#include <memory>

#include <QCoreApplication>
#include <QDir>
#include <QUuid>
#include <QProgressDialog>
#include <vtkImageData.h>
#include <ctkDICOMDatabase.h>
#include <ctkDICOMIndexer.h>
#include "cxImage.h"
#include "cxPatientModelService.h"
#include "cxLogger.h"
#include "cxDicomConverter.h"
#include "cxDicomImageReader.h"
#include "cxReporter.h"
#include "cxProfile.h"
#include <QLockFile>

//dcmtk includes
#include "dcmtk/config/osconfig.h"
#include "dcmtk/oflog/nullap.h"

namespace cx
{
DICOMReader::DICOMReader(PatientModelServicePtr patientModelService, bool deleteLeftoverDatabases) :
	FileReaderWriterImplService("DICOMReader" ,Image::getTypeName(), "", "dcm *", patientModelService)
{
	this->stopDCMTKMessages();
	if (deleteLeftoverDatabases)
	{
		this->deleteLeftoverDatabases();
	}
}

DICOMReader::~DICOMReader()
{
	this->finishReadingSeries();
}

void DICOMReader::deleteLeftoverDatabases()
{
	QDir dir(this->getDICOMDatabaseDirectory());
	QStringList folders = dir.exists() ? dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot) : QStringList();
	for (const QString& name : folders)
	{
		QString folder = dir.absoluteFilePath(name);
		QLockFile lock(getLockFileName(folder));
		lock.setStaleLockTime(0);
		bool unused = lock.tryLock(0);
		lock.unlock();
		if (unused && !QDir(folder).removeRecursively())
		{
			CX_LOG_WARNING() << "DICOMReader: Could not delete the temporary DICOM database folder: " << folder;
		}
	}
	QStringList files = dir.exists() ? dir.entryList(QDir::Files) : QStringList();
	for (const QString& name : files)
	{
		dir.remove(name);
	}
	QDir().rmdir(dir.absolutePath());
}

QString DICOMReader::getLockFileName(QString databaseFolder)
{
	return databaseFolder + "/in_use.lock";
}

// This function is used for checking all readers if they can read a file,
// so output should only be used for debug.
bool DICOMReader::canRead(const QString &type, const QString &filename)
{
	if(QFileInfo(filename).isDir())
		return this->canReadDir(filename, true);

	return this->canReadFile(filename);
}

bool DICOMReader::canReadDir(QString dirname, bool checkSubDirs)
{
	QDir dir(dirname);
	QStringList files = dir.entryList(QDir::NoDotAndDotDot | QDir::AllEntries);
	for(int i = 0; i < files.size(); ++i)
	{
		QString fullPath = dirname+"/"+files[i];
		if(this->canReadFile(fullPath))
			return true;
		else if(checkSubDirs && QFileInfo(fullPath).isDir())
		{
			if(this->canReadDir(fullPath, checkSubDirs))
				return true;
		}
	}
	return false;
}

bool DICOMReader::canReadFile(QString filename)
{
	if(QFileInfo(filename).isDir())
	{
		return false; //Don't look into subdirs
	}
	QString ext = QFileInfo(filename).suffix();
	if(!(ext.isEmpty() || ext.contains("dcm", Qt::CaseInsensitive) || ext.contains("dicom", Qt::CaseInsensitive)))
	{
		return false; //Not a dicom file type
	}

	QFile file(filename);
	bool opened = file.open(QIODevice::ReadOnly);
	if(!opened)
		return false;

	// A DICOM file should have the characters "DICM" at position 0x80
	bool success = file.seek(0x80);
	if(!success)
	{
		//CX_LOG_WARNING() << "DICOMReader: File isn't large enough to be DICOM: " << filename;
		return false;
	}

	char buf[4];
	int numReadChar = file.peek(buf, sizeof(buf));
	if (numReadChar != sizeof(buf))
	{
		//CX_LOG_WARNING() << "DICOMReader: Cannot read from file: " << filename;
		return false;
	}
	if (buf[0] != 'D' || buf[1] != 'I' || buf[2] != 'C' || buf[3] != 'M')
	{
		//CX_LOG_WARNING() << "DICOMReader: File isn't DICOM: " << filename;
		return false;
	}
	else
		return true;
}

QString DICOMReader::canReadDataType() const
{
	return Image::getTypeName();
}

bool DICOMReader::readInto(DataPtr data, QString filename)
{
	return this->readInto(std::dynamic_pointer_cast<Image>(data), filename);
}

bool DICOMReader::readInto(ImagePtr image, QString filename)
{
	if (!image)
		return false;
	vtkImageDataPtr raw = this->loadVtkImageData(filename);
	if(!raw)
		return false;
	image->setVtkImageData(raw);
	return true;
}

DataPtr DICOMReader::read(const QString& uid, const QString& filename)
{
	ImagePtr image(new Image(uid, vtkImageDataPtr()));
	this->readInto(image, filename);

	DataPtr retval = image;
	return retval;
}

std::vector<DataPtr> DICOMReader::read(const QString &filename)
{
	std::vector<DataPtr> retval;
	std::vector<ImagePtr> images = importSeries(filename, false);

	for(int i = 0; i < images.size(); ++i)
		retval.push_back(images[i]);

//	CX_LOG_DEBUG() << "Found " << retval.size() << " DICOM series";
	return retval;
}

vtkImageDataPtr DICOMReader::loadVtkImageData(QString filename)
{
	bool readBestSeries = true;
	std::vector<ImagePtr> images = importSeries(filename, readBestSeries);
	return images[0]->getBaseVtkImageData();
}

QString DICOMReader::canWriteDataType() const
{
	return "";
}

bool DICOMReader::canWrite(const QString &type, const QString &filename) const
{
	return false;
}

QString DICOMReader::getDICOMDatabaseDirectory()
{
	QString databaseDirectory = profile()->getSettingsPath() + "/DICOMDatabase";
	return databaseDirectory;
}

void DICOMReader::setupDatabaseDirectory()
{
	QString databaseDirectory = this->getDICOMDatabaseDirectory();

	QDir qdir(databaseDirectory);
	if ( !qdir.exists(databaseDirectory) )
	{
		if ( !qdir.mkpath(databaseDirectory) )
		{
			CX_LOG_CHANNEL_ERROR("dicom") << "Could not create database directory \"" << databaseDirectory;
		}
	}
//	CX_LOG_CHANNEL_INFO("dicom") << "DatabaseDirectory set to: " << databaseDirectory;
}

QString DICOMReader::setupDatabaseFiles()
{
	this->setupDatabaseDirectory();
	QString folder = this->getDICOMDatabaseDirectory() + "/" + QUuid::createUuid().toString(QUuid::WithoutBraces);
	QDir().mkpath(folder);
	std::shared_ptr<QLockFile> lock(new QLockFile(getLockFileName(folder)));
	lock->setStaleLockTime(0);
	lock->tryLock(0);
	mDatabaseLocks.push_back(lock);
	mDatabaseFolders << folder;
	QString databaseFileName = folder + QString("/ctkDICOM.sql");
	return databaseFileName;
}

bool DICOMReader::deleteDatabase(ctkDICOMDatabasePtr database)
{
	if (database->isOpen())
	{
		this->stopQtMessages(true); // The database logs the DICOM uids it removes
		QStringList patients = database->patients();
		for (const QString& patient : patients)
		{
			database->removePatient(patient);
		}
		database->closeDatabase();
		this->stopQtMessages(false);
	}

	bool retval = true;
	for (const std::shared_ptr<QLockFile>& lock : mDatabaseLocks)
	{
		lock->unlock();
	}
	mDatabaseLocks.clear();
	for (const QString& folder : mDatabaseFolders)
	{
		if(!QDir(folder).removeRecursively())
		{
			CX_LOG_WARNING() << "DICOMReader::deleteDatabase: Couldn't delete DICOM database folder: " << folder;
			retval = false;
		}
	}
	mDatabaseFolders.clear();
	QDir().rmdir(this->getDICOMDatabaseDirectory()); // Only if no other reading uses it
	return retval;
}

void DICOMReader::stopQtMessages(bool stopMessages)
{
	if(stopMessages)
	{
//		CX_LOG_INFO() << "StopQtMessages while reading DICOM files";
		reporter()->stopQtMessages();
	}
	else
	{
		reporter()->startQtMessages();
//		CX_LOG_INFO() << "StartQtMessages - Finished reading DICOM files";
	}
}

//Copied from DicomWidget::importSeries
//Also copied DicomConverter and DicomImageReader files from the dicom plugin
std::vector<ImagePtr> DICOMReader::importSeries(QString fileName, bool readBestSeries)
{
	QStringList seriesUids = this->startReadingSeries(fileName);
	std::vector<ImagePtr> retval;
	if (this->wasReadingCancelled())
	{
		report("The DICOM import was cancelled");
	}
	else if(readBestSeries)
	{
		retval = importBestSeries(mSeriesDatabase);
	}
	else
	{
		retval = importAllSeries(seriesUids);
	}
	this->finishReadingSeries();
	return retval;
}

bool DICOMReader::wasReadingCancelled() const
{
	return mReadingCancelled;
}

QStringList DICOMReader::startReadingSeries(QString fileName, ProgressCallback progress)
{
	std::shared_ptr<QProgressDialog> dialog;
	if (!progress)
	{
		dialog.reset(new QProgressDialog("Reading DICOM series...", "Cancel", 0, 0));
		dialog->setWindowModality(Qt::WindowModal);
		dialog->setMinimumDuration(0);
		progress = [dialog](QString text, int value, int maximum)
		{
			dialog->setLabelText(text);
			dialog->setMaximum(maximum);
			dialog->setValue(value);
			return !dialog->wasCanceled();
		};
	}
	mReadingCancelled = false;
	ProgressCallback callerProgress = progress;
	progress = [this, callerProgress](QString text, int value, int maximum)
	{
		bool proceed = callerProgress(text, value, maximum);
		mReadingCancelled = mReadingCancelled || !proceed;
		return proceed;
	};

	this->finishReadingSeries();
	this->stopQtMessages(true);
	mSeriesDatabase = ctkDICOMDatabasePtr(new ctkDICOMDatabase);
	//It looks like keeping the database only in memory no longer works.
	//ctkDICOMIndexerPrivateWorker::start() uses the database file directly, not the database object.
	mSeriesDatabase->openDatabase(this->setupDatabaseFiles());
	mConverter.reset(new DicomConverter);
	mConverter->setDicomDatabase(mSeriesDatabase.data());

	QFileInfo dir = QFileInfo(fileName);
	QString folder = dir.isDir() ? fileName : dir.absolutePath();

	QStringList dicomFolders = this->findAllSubfoldersWithDicomFiles(folder, progress);
	bool proceed = true;
	for(int i = 0; (i < dicomFolders.size()) && proceed; ++i)
	{
		proceed = progress("Finding DICOM series...", i, dicomFolders.size());
		if (proceed)
		{
			addFolderToDicomDatabase(mSeriesDatabase, dicomFolders[i], progress, i, dicomFolders.size());
		}
	}

	QStringList retval = this->getAllDICOMSeries(mSeriesDatabase);
	progress(QString("Found %1 DICOM series").arg(retval.size()), dicomFolders.size(), std::max(1, int(dicomFolders.size())));
	mSeriesCount = retval.size();
	mReadSeriesCount = 0;
	this->stopQtMessages(false);
	return retval;
}

ImagePtr DICOMReader::readSeries(QString seriesUid, std::function<void()> fileCallback)
{
	ImagePtr retval;
	if (mConverter)
	{
		this->stopQtMessages(true);
		mConverter->setFileCallback(fileCallback);
		retval = mConverter->convertToImage(seriesUid);
		this->stopQtMessages(false);
	}
	if (retval)
	{
		++mReadSeriesCount;
	}
	return retval;
}

void DICOMReader::finishReadingSeries()
{
	if (mSeriesDatabase)
	{
		int skipped = mConverter ? mConverter->getSkippedSeriesCount() : 0;
		QString summary = QString("Read %1 of %2 DICOM series").arg(mReadSeriesCount).arg(mSeriesCount);
		if (skipped > 0)
		{
			summary += QString(", %1 series without volume images (like reports or localizers) were skipped").arg(skipped);
		}
		//Delete database files as the CTK functionality with having the database only in memory no longer works
		if (this->deleteDatabase(mSeriesDatabase))
		{
			summary += ". The temporary DICOM database was deleted";
		}
		report(summary);
		mSeriesDatabase.clear();
		mConverter.reset();
	}
}

QStringList DICOMReader::findAllSubfoldersWithDicomFiles(QString folder, ProgressCallback progress)
{
	QStringList subDirs = findAllSubDirs(folder);
	QStringList retval;
	bool proceed = true;
	for(int i = 0; (i < subDirs.size()) && proceed; ++i)
	{
		proceed = progress("Searching the folders for DICOM files...", i, subDirs.size());
		if(proceed && this->canReadDir(subDirs[i], false))
		{
			retval << subDirs[i];
		}
	}
	return retval;
}

QStringList DICOMReader::findAllSubDirs(QString folder)
{
	if(!QFileInfo(folder).isDir())
		return QStringList();

	QStringList allSubDirs;

	QDir dir(folder);
	QStringList files = dir.entryList(QDir::NoDotAndDotDot | QDir::Dirs);
	for(int i = 0; i < files.size(); ++i)
	{
		QString fullPath = folder+"/"+files[i];
		QStringList subDirs = findAllSubDirs(fullPath);
		allSubDirs << subDirs;
	}
	allSubDirs << folder;

	return allSubDirs;
}

void DICOMReader::addFolderToDicomDatabase(ctkDICOMDatabasePtr database, QString folder, ProgressCallback progress, int value, int maximum)
{
	QSharedPointer<ctkDICOMIndexer> DICOMIndexer = QSharedPointer<ctkDICOMIndexer> (new ctkDICOMIndexer); //TODO: Reuse instead on creating new one?
//	std::cout.setstate(std::ios_base::failbit);//Hack to silence std::cout. Probably not longer needed with latest CTK

	//For debugging
//	connect(DICOMIndexer.get(), &ctkDICOMIndexer::indexingComplete, this, &DICOMReader::indexingCompleteSlot);

	// addDirectory() below runs synchronously on this (the GUI) thread and can
	// take tens of seconds for a folder with many files, with nothing yielding
	// back to the Qt event loop in the meantime -- the OS reports the app as
	// "not responding" for the whole duration. ctkDICOMIndexer emits progress()
	// synchronously as it works (same thread), so use it as a trigger to pump
	// the event loop, same idea as the progress.setValue() calls in the
	// per-folder loop above. Also wire the dialog's existing Cancel button
	// through to the indexer, which previously had no effect mid-folder.
	// Capture a raw pointer, not the QSharedPointer itself: capturing
	// DICOMIndexer by value here would store a copy of it inside the
	// connection this lambda is registered on -- a self-referencing cycle
	// (DICOMIndexer's own connection list holding a strong reference back to
	// itself) that keeps it alive forever after this function returns, since
	// nothing ever disconnects it. The raw pointer stays valid for as long as
	// it can possibly be dereferenced: only synchronously, while addDirectory()
	// below is running and the local DICOMIndexer is still on the stack.
	connect(DICOMIndexer.data(), &ctkDICOMIndexer::progress, [progress, value, maximum, indexer = DICOMIndexer.data()](int){
		if (!progress("Finding DICOM series...", value, maximum))
		{
			indexer->cancel();
		}
		qApp->processEvents();
	});

	DICOMIndexer->setDatabase(database.data());
	DICOMIndexer->addDirectory(folder);
//	DICOMIndexer->addDicomdir(folder);
//	CX_LOG_DEBUG() << "DICOMIndexer->addDirectory finished. isImporting:" << DICOMIndexer->isImporting();

//	std::cout.clear();//Turn on std::cout again
}

//Debug function
void DICOMReader::indexingCompleteSlot(int patientsAdded, int studiesAdded, int seriesAdded, int imagesAdded)
{
	CX_LOG_DEBUG() << "indexingComplete. patientsAdded: " << patientsAdded << " studiesAdded: " << studiesAdded << " seriesAdded: " << seriesAdded << " imagesAdded: " << imagesAdded;
}

void DICOMReader::stopDCMTKMessages()
{
	//DCMTK sometimes prints a lot of warnings about zeroes in the data:
	//W: DcmItem: Element (0000,0000) found twice in one dataset/item, ignoring second entry
	//This can delay the application several minutes

	//Still this soution is also a bit slow. Removing the warning print line in DCMTK is faster:
	//in DcmItem::readSubElement() - line 1104 and 1105:
	//DCMDATA_WARN("DcmItem: Element " << newTag << " found twice in one dataset/item, ignoring second entry");

	//Example from: https://support.dcmtk.org/redmine/projects/dcmtk/wiki/howto_logprogram
	dcmtk::log4cplus::SharedAppenderPtr nullapp(new dcmtk::log4cplus::NullAppender());
	/* make sure that only the null logger is used */
	dcmtk::log4cplus::Logger log = dcmtk::log4cplus::Logger::getRoot();
	log.removeAllAppenders();
	log.addAppender(nullapp);
}

std::vector<ImagePtr> DICOMReader::importBestSeries(ctkDICOMDatabasePtr database)
{
	std::vector<ImagePtr> retval;
	QString seriesUid = this->getBestDICOMSeries(database);

	cx::ImagePtr convertedImage = this->readSeries(seriesUid);

	if (convertedImage)
		retval.push_back(convertedImage);
	return retval;
}

std::vector<ImagePtr> DICOMReader::importAllSeries(QStringList seriesUids)
{
	QProgressDialog progress("Converting DICOM series...", "Cancel", 0, seriesUids.size());
	progress.setWindowModality(Qt::WindowModal);
	progress.setMinimumDuration(0);

	std::vector<ImagePtr> retval;
	for(int i = 0; (i < seriesUids.size()) && !progress.wasCanceled(); ++i)
	{
		progress.setLabelText(QString("Converting DICOM series %1 of %2...").arg(i + 1).arg(seriesUids.size()));
		progress.setValue(i);
		ImagePtr convertedImage = this->readSeries(seriesUids[i], []() { qApp->processEvents(); });
		if (convertedImage)
		{
			retval.push_back(convertedImage);
		}
	}
	return retval;
}

QStringList DICOMReader::getAllDICOMSeries(ctkDICOMDatabasePtr database)
{
	QStringList series;
	QStringList patients = database.data()->patients();
//	CX_LOG_DEBUG() << "DICOMReader::getAllDICOMSeries patients: " << patients.join(", ");
//	CX_LOG_DEBUG() << "DICOMReader::getAllDICOMSeries studiesCount: " << database.data()->studiesCount();
//	CX_LOG_DEBUG() << "DICOMReader::getAllDICOMSeries imagesCount: " << database.data()->imagesCount();
//	CX_LOG_DEBUG() << "DICOMReader::getAllDICOMSeries patientsCount: " << database.data()->patientsCount();
	for(int pNr = 0; pNr < patients.size(); ++pNr)
	{
		QString patient = patients[pNr];
		QStringList studies = database->studiesForPatient(patient);
//		CX_LOG_DEBUG() << "Got " << patients.size() << " DICOM patients.";
//		CX_LOG_DEBUG() << "Got " << studies.size() << " DICOM studies for patient " << patient;
		for(int sNr = 0; sNr < studies.size(); ++sNr)
		{
			QString study = studies[sNr];
			series << database->seriesForStudy(study);
		}
	}
	return series;
}

//Choose the series with the most files for now
QString DICOMReader::getBestDICOMSeries(ctkDICOMDatabasePtr database)
{
	QStringList series = getAllDICOMSeries(database);
	QString retval;
	int numFiles = 0;

	for(int seriesNr = 0; seriesNr < series.size(); ++seriesNr)
	{
		QString serie = series[seriesNr];
		QStringList files = database->filesForSeries(serie);
//		CX_LOG_DEBUG() << "Got " << files.size() << " DICOM files for series " << serie;
		if(numFiles < files.size())
		{
			numFiles = files.size();
			retval = serie;
		}
	}
	return retval;
}

}//cx
