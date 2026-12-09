/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#ifndef CXDICOMCONVERTER_H_
#define CXDICOMCONVERTER_H_

#include "cxImage.h"
#include <memory>
#include <map>
#include <functional>
#include <QStringList>
#include "org_custusx_core_filemanager_Export.h"
class ctkDICOMDatabase;

namespace cx
{
typedef std::shared_ptr<class DicomImageReader> DicomImageReaderPtr;

/**
 * Import dicom series into cx Image.
 *
 * \ingroup org_custusx_dicom
 *
 * \date 2014-04-04
 * \author Christian Askeland
 */
class org_custusx_core_filemanager_EXPORT DicomConverter
{
public:
	static IMAGE_SUBTYPE getImageSubtype(IMAGE_MODALITY modality, DicomImageInfo info); ///< PET, or MR T1/T2/FLAIR from the timing. The CT types are set at import
	DicomConverter();
	virtual ~DicomConverter();

	enum SummaryLevel
	{
		slNONE, ///< Imported without problems: nothing is logged
		slSKIPPED, ///< A series without images, like a report: counted, not logged
		slWARNING
	};

	void setDicomDatabase(ctkDICOMDatabase* database);
	void setFileCallback(std::function<void()> callback); ///< Called after each file, for example to keep the GUI responsive
	ImagePtr convertToImage(QString seriesUid); ///< Logs a warning for a series with problems
	int getSkippedSeriesCount() const;

	static SummaryLevel getSummaryLevel(bool imported, QString failureReason, bool hasWarnings);

	static QString formatSeriesSummary(QString label, bool imported, QString failureReason, int localizerCount,
									   std::map<QString, int> warningCounts, std::map<QString, int> noteCounts);

private:
	QString generateUid(DicomImageReaderPtr reader);
	QString generateName(DicomImageReaderPtr reader);
	QString getSeriesNumber(DicomImageReaderPtr reader);
	std::map<double, ImagePtr> sortImagesAlongDirection(std::vector<ImagePtr> images, Vector3D  e_sort);
	ImagePtr mergeSlices(std::map<double, ImagePtr> sorted) const;
	double getMeanSliceDistance(std::map<double, ImagePtr> sorted) const;
	bool slicesFormRegularGrid(std::map<double, ImagePtr> sorted, Vector3D e_sort);
	// ignoreLocalizerImages is a tag to ignore special images. For now only localizer images are ignored
	ImagePtr createCxImageFromDicomFile(QString filename, bool ignoreLocalizerImages);
	std::vector<ImagePtr> createImages(QStringList files);
	QString convertToValidName(QString text) const;

	void countIssue(std::map<QString, int>& counts, QString issue);
	void countIssues(std::map<QString, int>& counts, QStringList issues);
	static QString formatIssues(const std::map<QString, int>& counts);
	void reportSeriesSummary(bool imported);
	void resetSeriesSummary();

	ctkDICOMDatabase* mDatabase;
	std::function<void()> mFileCallback;
	int mSkippedSeriesCount;
	QString mSeriesLabel;
	QString mFailureReason;
	int mLocalizerCount;
	std::map<QString, int> mWarningCounts;
	std::map<QString, int> mNoteCounts;
};

} /* namespace cx */
#endif /* CXDICOMCONVERTER_H_ */
