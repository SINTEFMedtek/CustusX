/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "cxImportSeriesSelection.h"

#include <vtkImageData.h>
#include "cxImage.h"
#include "cxDefinitionStrings.h"

namespace cx
{

ImportSeriesInfo ImportSeriesSelection::createInfo(DataPtr data)
{
	ImportSeriesInfo retval;
	ImagePtr image = std::dynamic_pointer_cast<Image>(data);
	if (image && image->getBaseVtkImageData())
	{
		int dims[3];
		image->getBaseVtkImageData()->GetDimensions(dims);
		retval.isImage = true;
		retval.modality = enum2string(image->getModality());
		retval.frameOfReferenceUid = image->getDicomFrameOfReferenceUid();
		retval.slices = dims[2];
		retval.voxels = double(dims[0]) * double(dims[1]) * double(dims[2]);
	}
	return retval;
}

std::vector<ImportSeriesChoice> ImportSeriesSelection::recommend(const std::vector<ImportSeriesInfo>& series)
{
	std::vector<ImportSeriesChoice> retval(series.size());
	std::vector<bool> candidates;
	bool anyCandidate = false;
	for (const ImportSeriesInfo& info : series)
	{
		candidates.push_back(info.isImage && (info.slices >= mMinimumSlices));
		anyCandidate = anyCandidate || candidates.back();
	}
	if ((countImages(series) > 1) && anyCandidate)
	{
		for (unsigned i = 0; i < series.size(); ++i)
		{
			if (series[i].isImage && !candidates[i])
			{
				retval[i].selected = false;
				retval[i].reason = QString("Only %1 slices, probably an overview image").arg(series[i].slices);
			}
		}
		std::map<QString, std::vector<int> > groups = groupImages(series, candidates, true);
		for (std::map<QString, std::vector<int> >::iterator iter = groups.begin(); iter != groups.end(); ++iter)
		{
			int largest = findLargest(series, iter->second);
			for (int index : iter->second)
			{
				retval[index].selected = (index == largest);
				retval[index].reason = (index == largest)
						? QString("Largest %1 series").arg(series[index].modality)
						: QString("A larger %1 series in the same frame of reference exists").arg(series[index].modality);
			}
		}
	}
	return retval;
}

std::vector<int> ImportSeriesSelection::findParents(const std::vector<ImportSeriesInfo>& series, const std::vector<bool>& selected)
{
	std::vector<int> retval(series.size(), -1);
	std::map<QString, std::vector<int> > groups = groupImages(series, selected, false);
	for (std::map<QString, std::vector<int> >::iterator iter = groups.begin(); iter != groups.end(); ++iter)
	{
		int root = findLargest(series, iter->second);
		for (int index : iter->second)
		{
			if (index != root)
			{
				retval[index] = root;
			}
		}
	}
	return retval;
}

QString ImportSeriesSelection::resolveParent(int row, QString chosenParent, const std::vector<QString>& uids, const std::vector<int>& parents)
{
	QString retval = chosenParent;
	bool hasRow = (row >= 0) && (row < int(uids.size())) && (row < int(parents.size()));
	if (hasRow && (parents[row] >= 0))
	{
		retval = uids[parents[row]];
	}
	for (unsigned other = 0; hasRow && (other < uids.size()) && (other < parents.size()); ++other)
	{
		bool chosenIsOwnChild = (uids[other] == chosenParent) && (parents[other] == row);
		if (chosenIsOwnChild && (parents[row] < 0))
		{
			retval = "";
		}
	}
	if (hasRow && (retval == uids[row]))
	{
		retval = "";
	}
	return retval;
}

std::map<QString, std::vector<int> > ImportSeriesSelection::groupImages(const std::vector<ImportSeriesInfo>& series, const std::vector<bool>& include, bool byModality)
{
	std::map<QString, std::vector<int> > retval;
	for (unsigned i = 0; (i < series.size()) && (i < include.size()); ++i)
	{
		if (series[i].isImage && include[i])
		{
			QString frame = series[i].frameOfReferenceUid;
			if (frame.isEmpty())
			{
				frame = QString("unknown frame of reference %1").arg(i);
			}
			QString key = byModality ? (series[i].modality + "/" + frame) : frame;
			retval[key].push_back(i);
		}
	}
	return retval;
}

int ImportSeriesSelection::findLargest(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& indices)
{
	int retval = -1;
	for (int index : indices)
	{
		if ((retval < 0) || (series[index].voxels > series[retval].voxels))
		{
			retval = index;
		}
	}
	return retval;
}

int ImportSeriesSelection::countImages(const std::vector<ImportSeriesInfo>& series)
{
	int retval = 0;
	for (const ImportSeriesInfo& info : series)
	{
		if (info.isImage)
		{
			++retval;
		}
	}
	return retval;
}

} // namespace cx
