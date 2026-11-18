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
#include "cxForwardDeclarations.h"

namespace cx
{

struct org_custusx_core_filemanager_EXPORT ImportSeriesInfo
{
	bool isImage = false;
	QString modality;
	QString frameOfReferenceUid;
	int slices = 0;
	double voxels = 0;
};

struct org_custusx_core_filemanager_EXPORT ImportSeriesChoice
{
	bool selected = true;
	QString reason;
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
	static std::vector<ImportSeriesChoice> recommend(const std::vector<ImportSeriesInfo>& series); ///< Largest series per modality and frame of reference
	static std::vector<int> findParents(const std::vector<ImportSeriesInfo>& series, const std::vector<bool>& selected); ///< Index of the parent series, or -1
	static QString resolveParent(int row, QString chosenParent, const std::vector<QString>& uids, const std::vector<int>& parents); ///< Parent uid for a row, never a cycle

private:
	static std::map<QString, std::vector<int> > groupImages(const std::vector<ImportSeriesInfo>& series, const std::vector<bool>& include, bool byModality);
	static int findLargest(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& indices);
	static int countImages(const std::vector<ImportSeriesInfo>& series);
};

} // namespace cx

#endif // CXIMPORTSERIESSELECTION_H
