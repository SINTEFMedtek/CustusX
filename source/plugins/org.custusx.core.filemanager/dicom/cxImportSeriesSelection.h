/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#ifndef CXIMPORTSERIESSELECTION_H
#define CXIMPORTSERIESSELECTION_H

#include "org_custusx_core_filemanager_Export.h"
#include <vector>
#include <map>
#include <QString>
#include <QStringList>
#include "cxDefinitions.h"
#include <functional>
#include "cxForwardDeclarations.h"

namespace cx
{

struct org_custusx_core_filemanager_EXPORT ImportSeriesInfo
{
	bool isImage = false;
	bool isDicom = false; ///< Read from DICOM: only DICOM series get parents from findParents()
	QString modality;
	bool isPetCT = false; ///< The CT of a PET/CT exam: its type, or the CT paired with a PET by pairPetCts()
	QString frameOfReferenceUid;
	int slices = 0;
	double voxels = 0;
	bool isDerived = false; ///< Like a reformat or MIP
	bool hasContrast = false;
	bool isChest = false;
	bool isAbdomen = false;
	bool hasSharpKernel = false;
	bool isMRT1 = false;
	double sliceSpacing = 0; ///< mm, 0 if unknown
	double pixelSpacing = 0; ///< The largest in-plane spacing, mm, 0 if unknown
	double coverage = 0; ///< Extent across the slices, mm, 0 if unknown
};

/**
 * Limits for a series to be useful for automatic selection: thin enough slices,
 * fine enough pixels and enough coverage. Zero means no limit.
 */
struct org_custusx_core_filemanager_EXPORT ImportSeriesRequirements
{
	double maxSliceSpacing = 0;
	double maxPixelSpacing = 0;
	double minCoverage = 0;
};

struct org_custusx_core_filemanager_EXPORT ImportSeriesChoice
{
	bool selected = true;
	QString reason;
};

struct org_custusx_core_filemanager_EXPORT ImportCtPetChoice
{
	int thoraxCt = -1;
	int petCt = -1;
	int pet = -1;
};

struct org_custusx_core_filemanager_EXPORT ImportLiverChoice
{
	int ct = -1; ///< The best CT, the fixed volume for registration and the first for segmentation
	int mr = -1; ///< The best MR
	std::vector<int> pets; ///< The best PET of each frame of reference
	std::vector<int> petCts; ///< The CT in the frame of reference of each PET, or -1
	std::vector<int> all; ///< The chosen CT and MR series, the PETs and their CTs
};

struct org_custusx_core_filemanager_EXPORT ImportRole
{
	QString name;
	IMAGE_MODALITY modality = imUNKNOWN;
	IMAGE_SUBTYPE subtype = istUNKNOWN; ///< istUNKNOWN: keep the type from DICOM
};

/**
 * The series to mark in the import dialog of a workflow, like the thorax CT, PET and PET CT
 * of Fraxinus.
 *
 * \ingroup org_custusx_core_filemanager
 */
class org_custusx_core_filemanager_EXPORT ImportProfile
{
public:
	static ImportProfile ctPet(); ///< Thorax CT, PET and PET CT, for Fraxinus
	std::vector<ImportRole> getRoles() const;
	QStringList getRoleNames() const;
	std::vector<int> choose(const std::vector<ImportSeriesInfo>& series) const; ///< Series index for each role, or -1
private:
	ImportProfile(std::vector<ImportRole> roles);
	std::vector<ImportRole> mRoles;
};

/**
 * Rules for which of several imported series to select, and how to connect them.
 *
 * \ingroup org_custusx_core_filemanager
 */
class org_custusx_core_filemanager_EXPORT ImportSeriesSelection
{
public:
	static const int mMinimumSlices = 10;
	static constexpr double mPetCtCoverageTolerance = 10; ///< mm

	static ImportSeriesInfo createInfo(DataPtr data);
	static std::vector<ImportSeriesInfo> createInfos(const std::vector<DataPtr>& datas);
	static std::vector<ImportSeriesChoice> recommend(const std::vector<ImportSeriesInfo>& series); ///< Largest series per modality and frame of reference
	static std::vector<int> findParents(const std::vector<ImportSeriesInfo>& series, const std::vector<bool>& selected); ///< Index of the parent series, or -1. See the user manual.
	static ImportCtPetChoice chooseCtAndPet(const std::vector<ImportSeriesInfo>& series); ///< Among the recommended series. Indices are -1 if not found
	static std::vector<ImportSeriesChoice> recommendForLiver(const std::vector<ImportSeriesInfo>& series, int ctCount = 0, int mrCount = 0); ///< The series of chooseLiverSeries().all
	static ImportLiverChoice chooseLiverSeries(const std::vector<ImportSeriesInfo>& series, int ctCount = 0, int mrCount = 0); ///< The best original CT and MR for the liver, and each PET with its CT. Indices are -1 if not found. Counts: 0 the best of each exam, N the N best, -1 all useful
	static ImportSeriesRequirements getRequirements(QString modality); ///< CT: 3 mm slices, 1.2 mm pixels, 120 mm coverage. MR: 6 mm, 2 mm, 100 mm
	static bool isUseful(const ImportSeriesInfo& info); ///< Meets the requirements of its modality. Unknown values pass
	static std::vector<int> preferUseful(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& indices); ///< The useful series, or all if none are
	static QString getLiverSeriesSettingKey(IMAGE_MODALITY modality); ///< The number of liver CT or MR series to select, as ctCount and mrCount
	static std::vector<int> pairPetCts(const std::vector<ImportSeriesInfo>& series); ///< For each PET the CT of its exam, else -1. See the user manual
	static QString resolveParent(int row, QString chosenParent, const std::vector<QString>& uids, const std::vector<int>& parents); ///< Parent uid for a row, never a cycle

private:
	static std::map<QString, std::vector<int> > groupImages(const std::vector<ImportSeriesInfo>& series, const std::vector<bool>& include, bool byModality);
	static int findLargest(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& indices);
	static int findLargestOriginal(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& indices); ///< Derived series only if there is no original
	static int findThoraxCt(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& candidates, const std::vector<int>& cts); ///< A chest series, then the sharpest kernel in its frame of reference
	static std::vector<int> findBestPerFrame(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& indices, std::function<int(const ImportSeriesInfo&)> score);
	static std::vector<int> rankLiverSeries(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& indices, std::function<int(const ImportSeriesInfo&)> score, int perModality); ///< The best of each exam first, then the others
	static int findBest(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& indices, std::function<int(const ImportSeriesInfo&)> score); ///< Highest score, then most voxels
	static int findPreferredParent(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& indices); ///< Largest CT that is not a PET CT, else largest CT, else largest
	static int findPetCt(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& cts, int pet);
	static void setParents(std::vector<int>& parents, const std::vector<int>& indices, int root);
	static int matchPetCt(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& cts, int pet); ///< In the frame of the PET the best match, else the only CT with its slices and coverage
	static void setPetParents(std::vector<int>& parents, const std::vector<ImportSeriesInfo>& series, const std::vector<bool>& selected); ///< Each PET under its CT
	static int countImages(const std::vector<ImportSeriesInfo>& series);
};

} // namespace cx

#endif // CXIMPORTSERIESSELECTION_H
