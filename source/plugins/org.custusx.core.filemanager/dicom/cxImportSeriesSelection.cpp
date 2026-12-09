/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "cxImportSeriesSelection.h"

#include <set>
#include <algorithm>
#include <cmath>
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
		retval.isPetCT = (image->getImageType() == istPET_CT);
		retval.frameOfReferenceUid = image->getDicomFrameOfReferenceUid();
		DicomImageInfo info = image->getDicomImageInfo();
		retval.isDicom = !info.isEmpty() || !retval.frameOfReferenceUid.isEmpty();
		retval.isDerived = info.isDerived();
		retval.hasContrast = info.hasContrast();
		retval.isChest = info.isChest();
		retval.isAbdomen = info.isAbdomen();
		retval.hasSharpKernel = info.hasSharpKernel();
		retval.isMRT1 = (image->getImageType() == istMRT1);
		retval.slices = dims[2];
		double spacing[3];
		image->getBaseVtkImageData()->GetSpacing(spacing);
		retval.sliceSpacing = spacing[2];
		retval.pixelSpacing = std::max(spacing[0], spacing[1]);
		retval.coverage = (dims[2] > 1) ? (dims[2] - 1) * spacing[2] : 0;
		retval.voxels = double(dims[0]) * double(dims[1]) * double(dims[2]);
	}
	return retval;
}

std::vector<ImportSeriesInfo> ImportSeriesSelection::createInfos(const std::vector<DataPtr>& datas)
{
	std::vector<ImportSeriesInfo> retval;
	for (const DataPtr& data : datas)
	{
		retval.push_back(createInfo(data));
	}
	std::vector<int> petCts = pairPetCts(retval);
	for (int ct : petCts)
	{
		if (ct >= 0)
		{
			retval[ct].isPetCT = true;
		}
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
			int largest = findLargestOriginal(series, iter->second);
			for (int index : iter->second)
			{
				bool derivedNotChosen = series[index].isDerived && !series[largest].isDerived;
				retval[index].selected = (index == largest);
				retval[index].reason = (index == largest)
						? QString("Largest %1 series").arg(series[index].modality)
						: (derivedNotChosen
						   ? QString("Derived, like a reformat or MIP. An original %1 series exists").arg(series[index].modality)
						   : QString("A larger %1 series in the same frame of reference exists").arg(series[index].modality));
			}
		}
	}
	return retval;
}

std::vector<int> ImportSeriesSelection::findParents(const std::vector<ImportSeriesInfo>& series, const std::vector<bool>& selected)
{
	std::vector<int> retval(series.size(), -1);
	std::vector<bool> selectedDicom;
	for (unsigned i = 0; i < series.size(); ++i)
	{
		selectedDicom.push_back((i < selected.size()) && selected[i] && series[i].isDicom);
	}
	std::map<QString, std::vector<int> > frames = groupImages(series, selectedDicom, false);
	std::map<QString, std::vector<int> > modalities;
	for (std::map<QString, std::vector<int> >::iterator iter = frames.begin(); iter != frames.end(); ++iter)
	{
		int root = findPreferredParent(series, iter->second);
		setParents(retval, iter->second, root);
		modalities[series[root].modality].push_back(root);
	}
	std::vector<int> roots;
	for (std::map<QString, std::vector<int> >::iterator iter = modalities.begin(); iter != modalities.end(); ++iter)
	{
		int root = findPreferredParent(series, iter->second);
		setParents(retval, iter->second, root);
		roots.push_back(root);
	}
	if (!roots.empty())
	{
		setParents(retval, roots, findPreferredParent(series, roots));
	}
	setPetParents(retval, series, selectedDicom);
	return retval;
}

ImportCtPetChoice ImportSeriesSelection::chooseCtAndPet(const std::vector<ImportSeriesInfo>& series)
{
	std::vector<ImportSeriesChoice> recommended = recommend(series);
	std::vector<int> cts; ///< All CTs except overview images: the PET/CT CT may have been left out of the recommendation
	std::vector<int> recommendedCts;
	std::vector<int> pets;
	for (unsigned i = 0; i < series.size(); ++i)
	{
		bool isCt = series[i].isImage && (series[i].modality == enum2string(imCT));
		if (isCt && (series[i].slices >= mMinimumSlices))
		{
			cts.push_back(i);
		}
		if (isCt && recommended[i].selected)
		{
			recommendedCts.push_back(i);
		}
		if (series[i].isImage && recommended[i].selected && (series[i].modality == enum2string(imPET)))
		{
			pets.push_back(i);
		}
	}
	ImportCtPetChoice retval;
	retval.pet = (pets.size() == 1) ? pets.front() : -1;
	retval.petCt = (retval.pet >= 0) ? findPetCt(series, cts, retval.pet) : -1;
	std::vector<int> others;
	for (int ct : recommendedCts)
	{
		if (ct != retval.petCt)
		{
			others.push_back(ct);
		}
	}
	std::vector<int> usefulCts;
	for (int ct : cts)
	{
		if ((ct != retval.petCt) && !series[ct].isPetCT && !series[ct].isDerived && isUseful(series[ct]))
		{
			usefulCts.push_back(ct);
		}
	}
	std::vector<int> candidates = usefulCts.empty() ? others : findBestPerFrame(series, usefulCts, [](const ImportSeriesInfo& info) { return info.hasSharpKernel ? 1 : 0; });
	retval.thoraxCt = findThoraxCt(series, candidates, preferUseful(series, cts));
	return retval;
}

int ImportSeriesSelection::findThoraxCt(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& candidates, const std::vector<int>& cts)
{
	std::vector<int> chest;
	for (int index : candidates)
	{
		if (series[index].isChest)
		{
			chest.push_back(index);
		}
	}
	int chosen = (candidates.size() == 1) ? candidates.front() : ((chest.size() == 1) ? chest.front() : -1);
	std::vector<int> sameFrame;
	for (int ct : cts)
	{
		bool same = (ct == chosen) || (!series[ct].frameOfReferenceUid.isEmpty() && (chosen >= 0) && (series[ct].frameOfReferenceUid == series[chosen].frameOfReferenceUid));
		if (same && !series[ct].isPetCT && !series[ct].isDerived)
		{
			sameFrame.push_back(ct);
		}
	}
	int retval = chosen;
	if (!sameFrame.empty())
	{
		retval = findBest(series, sameFrame, [](const ImportSeriesInfo& info) { return info.hasSharpKernel ? 1 : 0; });
	}
	return retval;
}

ImportSeriesRequirements ImportSeriesSelection::getRequirements(QString modality)
{
	ImportSeriesRequirements retval;
	if (modality == enum2string(imCT))
	{
		retval.maxSliceSpacing = 3;
		retval.maxPixelSpacing = 1.2;
		retval.minCoverage = 120;
	}
	else if (modality == enum2string(imMR))
	{
		retval.maxSliceSpacing = 6;
		retval.maxPixelSpacing = 2;
		retval.minCoverage = 100;
	}
	return retval;
}

bool ImportSeriesSelection::isUseful(const ImportSeriesInfo& info)
{
	ImportSeriesRequirements limits = getRequirements(info.modality);
	bool slicesOk = (limits.maxSliceSpacing <= 0) || (info.sliceSpacing <= 0) || (info.sliceSpacing <= limits.maxSliceSpacing);
	bool pixelsOk = (limits.maxPixelSpacing <= 0) || (info.pixelSpacing <= 0) || (info.pixelSpacing <= limits.maxPixelSpacing);
	bool coverageOk = (limits.minCoverage <= 0) || (info.coverage <= 0) || (info.coverage >= limits.minCoverage);
	return slicesOk && pixelsOk && coverageOk;
}

std::vector<int> ImportSeriesSelection::preferUseful(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& indices)
{
	std::vector<int> retval;
	for (int index : indices)
	{
		if (isUseful(series[index]))
		{
			retval.push_back(index);
		}
	}
	return retval.empty() ? indices : retval;
}

QString ImportSeriesSelection::getLiverSeriesSettingKey(IMAGE_MODALITY modality)
{
	return QString("Import/liver%1Series").arg(enum2string(modality));
}

std::vector<int> ImportSeriesSelection::rankLiverSeries(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& indices,
														std::function<int(const ImportSeriesInfo&)> score, int perModality)
{
	std::function<bool(int, int)> better = [&series, score](int a, int b)
	{
		return (score(series[a]) != score(series[b])) ? (score(series[a]) > score(series[b])) : (series[a].voxels > series[b].voxels);
	};
	std::vector<int> retval = findBestPerFrame(series, indices, score);
	std::stable_sort(retval.begin(), retval.end(), better);
	std::vector<int> others;
	for (int index : indices)
	{
		if (std::find(retval.begin(), retval.end(), index) == retval.end())
		{
			others.push_back(index);
		}
	}
	std::stable_sort(others.begin(), others.end(), better);
	if (perModality != 0)
	{
		retval.insert(retval.end(), others.begin(), others.end());
	}
	if ((perModality > 0) && (int(retval.size()) > perModality))
	{
		retval.resize(perModality);
	}
	return retval;
}

ImportLiverChoice ImportSeriesSelection::chooseLiverSeries(const std::vector<ImportSeriesInfo>& series, int ctCount, int mrCount)
{
	std::vector<int> cts;
	std::vector<int> mrs;
	std::vector<int> pets;
	std::vector<int> petCts = pairPetCts(series);
	for (unsigned i = 0; i < series.size(); ++i)
	{
		bool candidate = series[i].isImage && (series[i].slices >= mMinimumSlices) && !series[i].isDerived;
		bool isPetCt = series[i].isPetCT || (std::find(petCts.begin(), petCts.end(), int(i)) != petCts.end());
		if (candidate && (series[i].modality == enum2string(imCT)) && !isPetCt)
		{
			cts.push_back(i);
		}
		if (candidate && (series[i].modality == enum2string(imMR)))
		{
			mrs.push_back(i);
		}
		if (candidate && (series[i].modality == enum2string(imPET)))
		{
			pets.push_back(i);
		}
	}
	std::function<int(const ImportSeriesInfo&)> ctScore = [](const ImportSeriesInfo& info)
	{
		return (info.isAbdomen ? 4 : 0) + (info.hasContrast ? 2 : 0) + (info.hasSharpKernel ? 0 : 1);
	};
	std::function<int(const ImportSeriesInfo&)> mrScore = [](const ImportSeriesInfo& info)
	{
		return (info.hasContrast ? 4 : 0) + (info.isMRT1 ? 2 : 0) + (info.isAbdomen ? 1 : 0);
	};
	cts = preferUseful(series, cts);
	mrs = preferUseful(series, mrs);
	ImportLiverChoice retval;
	retval.ct = findBest(series, cts, ctScore);
	retval.mr = findBest(series, mrs, mrScore);
	retval.all = rankLiverSeries(series, cts, ctScore, ctCount);
	std::vector<int> bestMrs = rankLiverSeries(series, mrs, mrScore, mrCount);
	retval.all.insert(retval.all.end(), bestMrs.begin(), bestMrs.end());
	retval.pets = findBestPerFrame(series, pets, [](const ImportSeriesInfo&) { return 0; });
	for (int pet : retval.pets)
	{
		int petCt = petCts[pet];
		retval.petCts.push_back(petCt);
		retval.all.push_back(pet);
		if ((petCt >= 0) && (std::find(retval.all.begin(), retval.all.end(), petCt) == retval.all.end()))
		{
			retval.all.push_back(petCt);
		}
	}
	return retval;
}

std::vector<ImportSeriesChoice> ImportSeriesSelection::recommendForLiver(const std::vector<ImportSeriesInfo>& series, int ctCount, int mrCount)
{
	ImportLiverChoice choice = chooseLiverSeries(series, ctCount, mrCount);
	std::vector<ImportSeriesChoice> general = recommend(series);
	std::vector<ImportSeriesChoice> retval(series.size());
	for (unsigned i = 0; i < series.size(); ++i)
	{
		bool chosen = std::find(choice.all.begin(), choice.all.end(), int(i)) != choice.all.end();
		bool isPet = std::find(choice.pets.begin(), choice.pets.end(), int(i)) != choice.pets.end();
		bool isPetCt = std::find(choice.petCts.begin(), choice.petCts.end(), int(i)) != choice.petCts.end();
		bool isUsed = (series[i].modality == enum2string(imCT)) || (series[i].modality == enum2string(imMR)) || (series[i].modality == enum2string(imPET));
		retval[i].selected = chosen;
		if (chosen && isPet)
		{
			retval[i].reason = "The PET of its exam, registered with its CT or MR";
		}
		else if (chosen && isPetCt)
		{
			retval[i].reason = "The CT of a PET exam, used to register the PET";
		}
		else if (chosen)
		{
			retval[i].reason = (int(i) == choice.ct) || (int(i) == choice.mr)
					? QString("The best %1 for the liver").arg(series[i].modality)
					: QString("One of the best %1 series for the liver").arg(series[i].modality);
		}
		else
		{
			retval[i].reason = !isUsed ? QString("Only CT, MR and PET are used for the liver")
									   : (general[i].selected ? QString("A better %1 for the liver exists").arg(series[i].modality) : general[i].reason);
		}
	}
	return retval;
}

std::vector<int> ImportSeriesSelection::findBestPerFrame(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& indices, std::function<int(const ImportSeriesInfo&)> score)
{
	std::vector<bool> include(series.size(), false);
	for (int index : indices)
	{
		include[index] = true;
	}
	std::vector<int> retval;
	std::map<QString, std::vector<int> > frames = groupImages(series, include, false);
	for (std::map<QString, std::vector<int> >::iterator iter = frames.begin(); iter != frames.end(); ++iter)
	{
		retval.push_back(findBest(series, iter->second, score));
	}
	return retval;
}

int ImportSeriesSelection::findBest(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& indices, std::function<int(const ImportSeriesInfo&)> score)
{
	int retval = -1;
	for (int index : indices)
	{
		bool better = (retval < 0) || (score(series[index]) > score(series[retval]))
				|| ((score(series[index]) == score(series[retval])) && (series[index].voxels > series[retval].voxels));
		retval = better ? index : retval;
	}
	return retval;
}

int ImportSeriesSelection::findLargestOriginal(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& indices)
{
	return findBest(series, indices, [](const ImportSeriesInfo& info) { return info.isDerived ? 0 : 1; });
}

int ImportSeriesSelection::findPetCt(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& cts, int pet)
{
	std::vector<int> sameFrame;
	for (int ct : cts)
	{
		if (!series[pet].frameOfReferenceUid.isEmpty() && (series[ct].frameOfReferenceUid == series[pet].frameOfReferenceUid))
		{
			sameFrame.push_back(ct);
		}
	}
	std::vector<int> candidates = sameFrame.empty() ? cts : sameFrame;
	std::vector<int> sameSlices;
	for (int ct : candidates)
	{
		if (series[ct].slices == series[pet].slices)
		{
			sameSlices.push_back(ct);
		}
	}
	int retval = -1;
	if (candidates.size() == 1)
	{
		retval = candidates.front();
	}
	else if (sameSlices.size() == 1)
	{
		retval = sameSlices.front();
	}
	return retval;
}

std::vector<int> ImportSeriesSelection::pairPetCts(const std::vector<ImportSeriesInfo>& series)
{
	std::vector<int> cts;
	for (unsigned i = 0; i < series.size(); ++i)
	{
		if (series[i].isImage && series[i].isDicom && (series[i].modality == enum2string(imCT)) && (series[i].slices >= mMinimumSlices))
		{
			cts.push_back(i);
		}
	}
	std::vector<int> retval(series.size(), -1);
	for (unsigned i = 0; i < series.size(); ++i)
	{
		if (series[i].isImage && series[i].isDicom && (series[i].modality == enum2string(imPET)))
		{
			retval[i] = matchPetCt(series, cts, i);
		}
	}
	return retval;
}

int ImportSeriesSelection::matchPetCt(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& cts, int pet)
{
	const ImportSeriesInfo& info = series[pet];
	std::vector<int> sameFrame;
	std::vector<int> sameExtent;
	for (int ct : cts)
	{
		bool knownCoverage = (info.coverage > 0) && (series[ct].coverage > 0);
		bool sameCoverage = !knownCoverage || (std::abs(series[ct].coverage - info.coverage) <= mPetCtCoverageTolerance);
		if (!info.frameOfReferenceUid.isEmpty() && (series[ct].frameOfReferenceUid == info.frameOfReferenceUid))
		{
			sameFrame.push_back(ct);
		}
		if ((series[ct].slices == info.slices) && sameCoverage)
		{
			sameExtent.push_back(ct);
		}
	}
	std::function<double(int)> mismatch = [&series, &info](int ct)
	{
		return (series[ct].isPetCT ? 0 : 1e9) + ((series[ct].slices == info.slices) ? 0 : 1e6) + std::abs(series[ct].coverage - info.coverage);
	};
	int retval = -1;
	for (int ct : sameFrame)
	{
		bool better = (retval < 0) || (mismatch(ct) < mismatch(retval)) || ((mismatch(ct) == mismatch(retval)) && (series[ct].voxels < series[retval].voxels));
		retval = better ? ct : retval;
	}
	if (sameFrame.empty() && (sameExtent.size() == 1))
	{
		retval = sameExtent.front();
	}
	return retval;
}

void ImportSeriesSelection::setPetParents(std::vector<int>& parents, const std::vector<ImportSeriesInfo>& series, const std::vector<bool>& selected)
{
	std::vector<int> petCts = pairPetCts(series);
	for (unsigned i = 0; i < series.size(); ++i)
	{
		int ct = petCts[i];
		if (selected[i] && (ct >= 0) && selected[ct])
		{
			parents[i] = ct;
		}
	}
}

void ImportSeriesSelection::setParents(std::vector<int>& parents, const std::vector<int>& indices, int root)
{
	for (int index : indices)
	{
		parents[index] = (index == root) ? -1 : root;
	}
}

int ImportSeriesSelection::findPreferredParent(const std::vector<ImportSeriesInfo>& series, const std::vector<int>& indices)
{
	std::vector<int> ct;
	std::vector<int> ctWithoutPet;
	for (int index : indices)
	{
		if (series[index].modality == enum2string(imCT))
		{
			ct.push_back(index);
			if (!series[index].isPetCT)
			{
				ctWithoutPet.push_back(index);
			}
		}
	}
	int retval = findLargest(series, indices);
	if (!ctWithoutPet.empty())
	{
		retval = findLargest(series, ctWithoutPet);
	}
	else if (!ct.empty())
	{
		retval = findLargest(series, ct);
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

ImportProfile::ImportProfile(std::vector<ImportRole> roles) :
	mRoles(roles)
{
}

ImportProfile ImportProfile::ctPet()
{
	std::vector<ImportRole> roles;
	roles.push_back({"CT", imCT, istTHORAX_CT});
	roles.push_back({"PET", imPET, istPET});
	roles.push_back({"PET CT", imCT, istPET_CT});
	return ImportProfile(roles);
}

std::vector<ImportRole> ImportProfile::getRoles() const
{
	return mRoles;
}

QStringList ImportProfile::getRoleNames() const
{
	QStringList retval;
	for (const ImportRole& role : mRoles)
	{
		retval << role.name;
	}
	return retval;
}

std::vector<int> ImportProfile::choose(const std::vector<ImportSeriesInfo>& series) const
{
	ImportCtPetChoice choice = ImportSeriesSelection::chooseCtAndPet(series);
	return {choice.thoraxCt, choice.pet, choice.petCt};
}

} // namespace cx
