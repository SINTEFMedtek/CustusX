/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#ifndef CXDICOMREADER_H
#define CXDICOMREADER_H

#include "cxFileReaderWriterService.h"
#include "org_custusx_core_filemanager_Export.h"
class QProgressDialog;
class QLockFile;
#include <functional>
#include <memory>
#include <vector>

typedef QSharedPointer<class ctkDICOMDatabase> ctkDICOMDatabasePtr;

namespace cx {

class DicomConverter;

class org_custusx_core_filemanager_EXPORT DICOMReader : public FileReaderWriterImplService
{
public:
	Q_INTERFACES(cx::FileReaderWriterService)
	DICOMReader(PatientModelServicePtr patientModelService, bool deleteLeftoverDatabases = true); ///< false for a reader created while another may be reading
	virtual ~DICOMReader();

	bool isNull(){return false;}

	/**
	 * @brief Simple check if file is a DICOM file.
	 * DICOM files can have several different endings (. .dcm .dicom .ima),
	 * so we instead look at the characters at position 0x80.
	 * These characters should spell DICM, as specified by DICOM standard PS3.10
	 * "Media Storage and File Format for Media Interchange"
	 * @param type
	 * @param filename
	 * @return
	 */
	virtual bool canRead(const QString& type, const QString& filename);
	virtual bool readInto(DataPtr data, QString path);
	bool readInto(ImagePtr image, QString filename);
	virtual QString canReadDataType() const;
	virtual DataPtr read(const QString& uid, const QString& filename);
	std::vector<DataPtr> read(const QString &filename);

	void write(DataPtr data, const QString &filename) {}
	QString canWriteDataType() const;
	bool canWrite(const QString &type, const QString &filename) const;

	virtual vtkImageDataPtr loadVtkImageData(QString filename);

	typedef std::function<bool(QString text, int value, int maximum)> ProgressCallback; ///< Returns false to cancel
	QStringList startReadingSeries(QString fileName, ProgressCallback progress = ProgressCallback()); ///< Finds the DICOM files and returns the uids of their series. Shows a progress dialog without a callback
	bool wasReadingCancelled() const; ///< The last startReadingSeries() was cancelled
	ImagePtr readSeries(QString seriesUid, std::function<void()> fileCallback = std::function<void()>());
	void finishReadingSeries(); ///< Logs a summary and deletes the temporary DICOM database

protected:
	std::vector<ImagePtr> importSeries(QString fileName, bool readBestSeries);
	QString getBestDICOMSeries(ctkDICOMDatabasePtr database);
	QStringList getAllDICOMSeries(ctkDICOMDatabasePtr database);
	std::vector<ImagePtr> importBestSeries(ctkDICOMDatabasePtr database);
	std::vector<ImagePtr> importAllSeries(QStringList seriesUids);
	void stopDCMTKMessages();
	bool canReadDir(QString dirname, bool checkSubDirs);
	bool canReadFile(QString filename);
	void addFolderToDicomDatabase(ctkDICOMDatabasePtr database, QString folder, ProgressCallback progress, int value, int maximum);
	QStringList findAllSubfoldersWithDicomFiles(QString folder, ProgressCallback progress);
	QStringList findAllSubDirs(QString folder);
	void indexingCompleteSlot(int patientsAdded, int studiesAdded, int seriesAdded, int imagesAdded);
	QString getDICOMDatabaseDirectory();
	void setupDatabaseDirectory();
	bool deleteDatabase(ctkDICOMDatabasePtr database);
	QString setupDatabaseFiles();
	void stopQtMessages(bool stopMessages);
	void deleteLeftoverDatabases(); ///< Databases left behind by a crash, not those another program is reading with
	static QString getLockFileName(QString databaseFolder); ///< Held while the database is in use

	ctkDICOMDatabasePtr mSeriesDatabase;
	std::shared_ptr<DicomConverter> mConverter;
	QStringList mDatabaseFolders; ///< One folder for each reading, so readers don't delete each other's database
	std::vector<std::shared_ptr<QLockFile> > mDatabaseLocks;
	int mSeriesCount = 0;
	int mReadSeriesCount = 0;
	bool mReadingCancelled = false;
};

} //cx
#endif // CXDICOMREADER_H
