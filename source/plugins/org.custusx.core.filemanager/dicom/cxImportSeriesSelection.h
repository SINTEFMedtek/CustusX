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
#include <functional>
#include "cxForwardDeclarations.h"

namespace cx
{

struct org_custusx_core_filemanager_EXPORT ImportSeriesInfo
{
	bool isImage = false;
	QString modality;
	bool isPetCT = false; ///< The CT of a PET/CT exam: its type, or a CT with the frame of reference of a PET
	QString frameOfReferenceUid;
	int slices = 0;
	double voxels = 0;
	bool isDerived = false; ///< Like a reformat or MIP
	bool hasContrast = false;
	bool isChest = false;
	bool isAbdomen = false;
	bool hasSharpKernel = false;
	bool isMRT1 = false;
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
	int ct = -1;
	int mr = -1;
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

	static ImportSeriesInfo createInfo(DataPtr data);
	static std::vector<ImportSeriesInfo> createInfos(const std::vector<DataPtr>& datas);
	static std::vector<ImportSeriesChoice> recommend(const std::vector<ImportSeriesInfo>& series); ///< Largest series per modality and frame of reference
	static std::vector<int> findParents(const std::vector<ImportSeriesInfo>& series, const std::vector<bool>& selected); ///< Index of the parent series, or -1. See the user manual.
	static ImportCtPetChoice chooseCtAndPet(const std::vector<ImportSeriesInfo>& series); ///< Among the recommended series. Indices are -1 if not found
	static ImportLiverChoice chooseLiverSeries(const std::vector<ImportSeriesInfo>& series); ///< The best original CT and MR for the liver. Indices are -1 if not found
	static QString resolveParent(int row, QString chosenParent, const std::vector<QString>& uids, const std::vector<int>& parents); ///< Parent uid for a row, never a cycle

private:
	static std::map<QString, std::vector<int> > groupImages(const std::vector<ImportSeriesInfo>& series, const std::vector<bool>& include, bool byModality);
	static int findLargest(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& indices);
	static int findLargestOriginal(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& indices); ///< Derived series only if there is no original
	static int findThoraxCt(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& candidates, const std::vector<int>& cts); ///< A chest series, then the sharpest kernel in its frame of reference
	static int findBest(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& indices, std::function<int(const ImportSeriesInfo&)> score); ///< Highest score, then most voxels
	static int findPreferredParent(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& indices); ///< Largest CT that is not a PET CT, else largest CT, else largest
	static int findPetCt(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& cts, int pet);
	static void setParents(std::vector<int>& parents, const std::vector<int>& indices, int root);
	static int countImages(const std::vector<ImportSeriesInfo>& series);
};

} // namespace cx

#endif // CXIMPORTSERIESSELECTION_H
