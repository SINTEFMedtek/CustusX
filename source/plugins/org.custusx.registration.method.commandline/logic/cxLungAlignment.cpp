/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "cxLungAlignment.h"
#include <cmath>
#include <vector>
#include <algorithm>
#include <vtkImageData.h>
#include "cxImage.h"

namespace cx
{

namespace
{
typedef std::map<int, double> Areas;

struct SampleGrid
{
	int strides[3] = {1, 1, 1};
	int counts[3] = {0, 0, 0};
};

struct SampledLungs
{
	vtkImageDataPtr data;
	Transform3D rMd;
	Transform3D dMr;
	SampleGrid grid;
	std::vector<bool> lungs; ///< x fastest, then y, then z
};

int getStride(double spacing)
{
	return std::max(1, int(std::round(LungAlignment::mStep / spacing)));
}

SampleGrid getSampleGrid(vtkImageDataPtr data)
{
	SampleGrid retval;
	int dims[3];
	data->GetDimensions(dims);
	double* spacing = data->GetSpacing();
	retval.strides[0] = getStride(spacing[0]);
	retval.strides[1] = getStride(spacing[1]);
	retval.strides[2] = std::max(1, int(std::floor(LungAlignment::mStep / spacing[2])));
	for (int i = 0; i < 3; ++i)
	{
		retval.counts[i] = (dims[i] + retval.strides[i] - 1) / retval.strides[i];
	}
	return retval;
}

/** The position of a sample, with the extent of the data, which may not start at 0. */
Vector3D getSamplePosition_d(vtkImageDataPtr data, const SampleGrid& grid, int x, int y, int z)
{
	double* spacing = data->GetSpacing();
	double* origin = data->GetOrigin();
	int* extent = data->GetExtent();
	return Vector3D(origin[0] + spacing[0] * (extent[0] + x * grid.strides[0]),
					origin[1] + spacing[1] * (extent[2] + y * grid.strides[1]),
					origin[2] + spacing[2] * (extent[4] + z * grid.strides[2]));
}

/** The CT values of one slice of samples. Data without negative values are CT values shifted by 1024,
 *  also when stored as signed, like the Elastix output of unsigned data, as a CT always has air below 0. */
std::vector<double> readSlice(vtkImageDataPtr data, const SampleGrid& grid, int z)
{
	int* extent = data->GetExtent();
	double huShift = (data->GetScalarRange()[0] >= 0) ? -1024 : 0;
	int nx = grid.counts[0];
	int ny = grid.counts[1];
	std::vector<double> retval(nx * ny);
	for (int y = 0; y < ny; ++y)
	{
		for (int x = 0; x < nx; ++x)
		{
			int i = extent[0] + x * grid.strides[0];
			int j = extent[2] + y * grid.strides[1];
			int k = extent[4] + z * grid.strides[2];
			retval[y * nx + x] = data->GetScalarComponentAsDouble(i, j, k, 0) + huShift;
		}
	}
	return retval;
}

/** The samples in the CT range of lungs that are inside the body: with tissue on both sides along the row and the column. */
std::vector<bool> findLungSamples(const std::vector<double>& values, int nx, int ny)
{
	std::vector<int> rowFirst(ny, nx), rowLast(ny, -1), columnFirst(nx, ny), columnLast(nx, -1);
	for (int y = 0; y < ny; ++y)
	{
		for (int x = 0; x < nx; ++x)
		{
			if (values[y * nx + x] > LungAlignment::mLungMax)
			{
				rowFirst[y] = std::min(rowFirst[y], x);
				rowLast[y] = std::max(rowLast[y], x);
				columnFirst[x] = std::min(columnFirst[x], y);
				columnLast[x] = std::max(columnLast[x], y);
			}
		}
	}
	std::vector<bool> retval(nx * ny, false);
	for (int y = 0; y < ny; ++y)
	{
		for (int x = 0; x < nx; ++x)
		{
			double value = values[y * nx + x];
			bool inside = (x > rowFirst[y]) && (x < rowLast[y]) && (y > columnFirst[x]) && (y < columnLast[x]);
			retval[y * nx + x] = inside && (value > LungAlignment::mLungMin) && (value < LungAlignment::mLungMax);
		}
	}
	return retval;
}

void addSlice(vtkImageDataPtr data, Transform3D rMd, const SampleGrid& grid, int z, LungAlignment::Profile* profile)
{
	int nx = grid.counts[0];
	int ny = grid.counts[1];
	std::vector<bool> lungs = findLungSamples(readSlice(data, grid, z), nx, ny);
	int dims[3];
	data->GetDimensions(dims);
	Vector3D center_d = getSamplePosition_d(data, grid, 0, 0, z);
	center_d[0] += data->GetSpacing()[0] * (dims[0] - 1) / 2;
	center_d[1] += data->GetSpacing()[1] * (dims[1] - 1) / 2;
	LungAlignment::Bin& bin = (*profile)[int(std::floor(rMd.coord(center_d)[2] / LungAlignment::mStep))];
	bin.slices += (bin.lastSlice == z) ? 0 : 1;
	bin.lastSlice = z;
	for (int y = 0; y < ny; ++y)
	{
		for (int x = 0; x < nx; ++x)
		{
			if (lungs[y * nx + x])
			{
				bin.lungSamples += 1;
				bin.lungSum_r += rMd.coord(getSamplePosition_d(data, grid, x, y, z));
			}
		}
	}
}

/** Removes the lung samples found at the same place in the slice with the least of them, e.g. the air in the table, as it is in all slices. */
void removeAirInAllSlices(SampledLungs* sampled)
{
	int sliceSize = sampled->grid.counts[0] * sampled->grid.counts[1];
	int leastSlice = 0;
	long least = -1;
	for (int z = 0; z < sampled->grid.counts[2]; ++z)
	{
		std::vector<bool>::const_iterator first = sampled->lungs.begin() + z * sliceSize;
		long count = std::count(first, first + sliceSize, true);
		leastSlice = ((least < 0) || (count < least)) ? z : leastSlice;
		least = ((least < 0) || (count < least)) ? count : least;
	}
	if (least >= 0)
	{
		std::vector<bool> constant(sampled->lungs.begin() + leastSlice * sliceSize, sampled->lungs.begin() + (leastSlice + 1) * sliceSize);
		for (unsigned i = 0; i < sampled->lungs.size(); ++i)
		{
			sampled->lungs[i] = sampled->lungs[i] && !constant[i % sliceSize];
		}
	}
}

SampledLungs sampleLungs(vtkImageDataPtr data, Transform3D rMd)
{
	SampledLungs retval;
	retval.data = data;
	retval.rMd = rMd;
	retval.dMr = rMd.inv();
	retval.grid = getSampleGrid(data);
	for (int z = 0; z < retval.grid.counts[2]; ++z)
	{
		std::vector<bool> slice = findLungSamples(readSlice(data, retval.grid, z), retval.grid.counts[0], retval.grid.counts[1]);
		retval.lungs.insert(retval.lungs.end(), slice.begin(), slice.end());
	}
	removeAirInAllSlices(&retval);
	return retval;
}

/** 1 if the nearest sample to p_r is lung, 0 if not, and -1 if p_r is outside the sampled data. */
int getLungAt(const SampledLungs& sampled, Vector3D p_r)
{
	Vector3D p_d = sampled.dMr.coord(p_r);
	double* spacing = sampled.data->GetSpacing();
	double* origin = sampled.data->GetOrigin();
	int* extent = sampled.data->GetExtent();
	int index[3];
	bool inside = true;
	for (int i = 0; i < 3; ++i)
	{
		double voxel = (p_d[i] - origin[i]) / spacing[i] - extent[2 * i];
		index[i] = int(std::round(voxel / sampled.grid.strides[i]));
		inside = inside && (index[i] >= 0) && (index[i] < sampled.grid.counts[i]);
	}
	int retval = -1;
	if (inside)
	{
		int position = (index[2] * sampled.grid.counts[1] + index[1]) * sampled.grid.counts[0] + index[0];
		retval = sampled.lungs[position] ? 1 : 0;
	}
	return retval;
}

/** Share [0-1] of the lung samples of from that are lungs in to, of those inside the data of to. */
double getShareInOther(const SampledLungs& from, const SampledLungs& to)
{
	const int* counts = from.grid.counts;
	long covered = 0;
	long hits = 0;
	for (unsigned i = 0; i < from.lungs.size(); ++i)
	{
		if (from.lungs[i])
		{
			int x = i % counts[0];
			int y = (i / counts[0]) % counts[1];
			int z = i / (counts[0] * counts[1]);
			int value = getLungAt(to, from.rMd.coord(getSamplePosition_d(from.data, from.grid, x, y, z)));
			covered += (value >= 0) ? 1 : 0;
			hits += (value == 1) ? 1 : 0;
		}
	}
	return (covered > 0) ? double(hits) / double(covered) : 0;
}

double getEnergy(const Areas& areas)
{
	double retval = 0;
	for (Areas::const_iterator iter = areas.begin(); iter != areas.end(); ++iter)
	{
		retval += iter->second * iter->second;
	}
	return retval;
}

bool isLocalMaximum(const Areas& scores, Areas::const_iterator iter)
{
	double before = (iter == scores.begin()) ? -1 : std::prev(iter)->second;
	double after = (std::next(iter) == scores.end()) ? -1 : std::next(iter)->second;
	return (iter->second > 0) && (iter->second >= before) && (iter->second >= after);
}

/** True if the scores between the two shifts fall below mPeakDip of the score at peak. */
bool isSeparated(const Areas& scores, int peak, int best)
{
	Areas::const_iterator first = scores.find(std::min(peak, best));
	Areas::const_iterator last = scores.find(std::max(peak, best));
	double lowest = scores.at(peak);
	for (Areas::const_iterator iter = first; (iter != scores.end()) && (iter != std::next(last)); ++iter)
	{
		lowest = std::min(lowest, iter->second);
	}
	return lowest < LungAlignment::mPeakDip * scores.at(peak);
}
}

double LungAlignment::Overlap::getShare() const
{
	return std::min(fixedInMoving, movingInFixed);
}

LungAlignment::Profile LungAlignment::createProfile(vtkImageDataPtr data, Transform3D rMd)
{
	Profile retval;
	SampleGrid grid = getSampleGrid(data);
	for (int z = 0; z < grid.counts[2]; ++z)
	{
		addSlice(data, rMd, grid, z, &retval);
	}
	return retval;
}

bool LungAlignment::isAxial(Transform3D rMd)
{
	Vector3D sliceNormal_r = rMd.vector(Vector3D(0, 0, 1)).normalized();
	return std::abs(sliceNormal_r[2]) > std::cos(mMaxTilt);
}

std::map<int, double> LungAlignment::getLungAreas(const Profile& profile, vtkImageDataPtr data)
{
	std::map<int, double> retval;
	double* spacing = data->GetSpacing();
	double sampleArea = getStride(spacing[0]) * spacing[0] * getStride(spacing[1]) * spacing[1];
	for (Profile::const_iterator iter = profile.begin(); iter != profile.end(); ++iter)
	{
		retval[iter->first] = iter->second.lungSamples * sampleArea / std::max(iter->second.slices, 1.0);
	}
	int first = retval.empty() ? 0 : retval.begin()->first;
	int last = retval.empty() ? -1 : retval.rbegin()->first;
	for (int bin = first + 1; bin < last; ++bin)
	{
		if (!retval.count(bin))
		{
			std::map<int, double>::iterator after = retval.upper_bound(bin);
			std::map<int, double>::iterator before = std::prev(retval.lower_bound(bin));
			double weight = double(bin - before->first) / double(after->first - before->first);
			retval[bin] = (1 - weight) * before->second + weight * after->second;
		}
	}
	double smallest = retval.empty() ? 0 : retval.begin()->second;
	for (std::map<int, double>::iterator iter = retval.begin(); iter != retval.end(); ++iter)
	{
		smallest = std::min(smallest, iter->second);
	}
	for (std::map<int, double>::iterator iter = retval.begin(); iter != retval.end(); ++iter)
	{
		iter->second -= smallest;
	}
	return retval;
}

double LungAlignment::getVolume(const std::map<int, double>& areas)
{
	double retval = 0;
	for (std::map<int, double>::const_iterator iter = areas.begin(); iter != areas.end(); ++iter)
	{
		retval += iter->second * mStep;
	}
	return retval;
}

std::map<int, double> LungAlignment::getScores(const std::map<int, double>& fixed, const std::map<int, double>& moving)
{
	std::map<int, double> retval;
	double norm = std::sqrt(getEnergy(fixed) * getEnergy(moving));
	bool valid = !fixed.empty() && !moving.empty() && (norm > 0);
	int firstShift = valid ? moving.begin()->first - fixed.rbegin()->first : 0;
	int lastShift = valid ? moving.rbegin()->first - fixed.begin()->first : -1;
	for (int shift = firstShift; shift <= lastShift; ++shift)
	{
		double sum = 0;
		for (std::map<int, double>::const_iterator iter = fixed.begin(); iter != fixed.end(); ++iter)
		{
			std::map<int, double>::const_iterator other = moving.find(iter->first + shift);
			sum += (other != moving.end()) ? iter->second * other->second : 0;
		}
		retval[shift] = sum / norm;
	}
	return retval;
}

int LungAlignment::getBestShift(const std::map<int, double>& scores, double* score)
{
	int retval = 0;
	*score = 0;
	for (std::map<int, double>::const_iterator iter = scores.begin(); iter != scores.end(); ++iter)
	{
		if (iter->second > *score)
		{
			*score = iter->second;
			retval = iter->first;
		}
	}
	return retval;
}

double LungAlignment::getSecondPeak(const std::map<int, double>& scores, int best)
{
	double retval = 0;
	bool hasBest = scores.count(best) > 0;
	for (std::map<int, double>::const_iterator iter = scores.begin(); hasBest && (iter != scores.end()); ++iter)
	{
		if ((iter->first != best) && isLocalMaximum(scores, iter) && isSeparated(scores, iter->first, best))
		{
			retval = std::max(retval, iter->second);
		}
	}
	return retval;
}

double LungAlignment::getMatchedShare(const std::map<int, double>& areas, const std::map<int, double>& other, int shift)
{
	double total = 0;
	double matched = 0;
	for (std::map<int, double>::const_iterator iter = areas.begin(); iter != areas.end(); ++iter)
	{
		std::map<int, double>::const_iterator otherBin = other.find(iter->first + shift);
		bool isMatched = (otherBin != other.end()) && (otherBin->second > 0);
		total += std::max(iter->second, 0.0);
		matched += isMatched ? std::max(iter->second, 0.0) : 0;
	}
	return (total > 0) ? matched / total : 0;
}

QString LungAlignment::findAreaProblem(Transform3D fixed_rMd, Transform3D moving_rMd, const std::map<int, double>& fixedAreas, const std::map<int, double>& movingAreas)
{
	QString retval;
	if (!isAxial(fixed_rMd) || !isAxial(moving_rMd))
	{
		retval = "the slices are not axial";
	}
	else if ((getVolume(fixedAreas) <= mMinLungVolume) || (getVolume(movingAreas) <= mMinLungVolume))
	{
		retval = QString("too little lung found (%1 and %2 ml, at least %3 ml needed)")
				.arg(getVolume(fixedAreas) / 1000, 0, 'f', 0).arg(getVolume(movingAreas) / 1000, 0, 'f', 0).arg(mMinLungVolume / 1000, 0, 'f', 0);
	}
	return retval;
}

QString LungAlignment::findMatchProblem(const Match& match)
{
	QString retval;
	if (match.score <= mMinScore)
	{
		retval = QString("the lung shapes correlate too little (%1)").arg(match.score, 0, 'f', 2);
	}
	else if (match.secondScore > mMaxSecondPeak * match.score)
	{
		retval = QString("another position fits almost as well (correlation %1 and %2)").arg(match.score, 0, 'f', 2).arg(match.secondScore, 0, 'f', 2);
	}
	else if (match.matchedShare < mMinMatchedShare)
	{
		retval = QString("only %1% of the lungs are matched").arg(100 * match.matchedShare, 0, 'f', 0);
	}
	return retval;
}

void LungAlignment::matchAreas(const Profile& fixedProfile, const Profile& movingProfile, const std::map<int, double>& fixedAreas, const std::map<int, double>& movingAreas, Match* match)
{
	std::map<int, double> scores = getScores(fixedAreas, movingAreas);
	int shift = getBestShift(scores, &match->score);
	match->secondScore = getSecondPeak(scores, shift);
	match->matchedShare = std::max(getMatchedShare(fixedAreas, movingAreas, shift), getMatchedShare(movingAreas, fixedAreas, -shift));
	match->problem = findMatchProblem(*match);
	if (match->problem.isEmpty())
	{
		match->found = getLungDifference(fixedProfile, movingProfile, fixedAreas, movingAreas, shift, &match->moving_minus_fixed_r);
		match->problem = match->found ? QString() : QString("no lungs in the matched part");
	}
}

LungAlignment::Match LungAlignment::match(vtkImageDataPtr fixed, Transform3D fixed_rMd, vtkImageDataPtr moving, Transform3D moving_rMd)
{
	Profile fixedProfile = createProfile(fixed, fixed_rMd);
	Profile movingProfile = createProfile(moving, moving_rMd);
	std::map<int, double> fixedAreas = getLungAreas(fixedProfile, fixed);
	std::map<int, double> movingAreas = getLungAreas(movingProfile, moving);
	Match retval;
	retval.problem = findAreaProblem(fixed_rMd, moving_rMd, fixedAreas, movingAreas);
	retval.lungsInBoth = retval.problem.isEmpty();
	if (retval.lungsInBoth)
	{
		matchAreas(fixedProfile, movingProfile, fixedAreas, movingAreas, &retval);
	}
	return retval;
}

LungAlignment::Match LungAlignment::match(ImagePtr fixed, ImagePtr moving)
{
	Match retval;
	retval.problem = "a volume has no image data";
	bool valid = fixed && moving && fixed->getBaseVtkImageData() && moving->getBaseVtkImageData();
	if (valid)
	{
		retval = match(fixed->getBaseVtkImageData(), fixed->get_rMd(), moving->getBaseVtkImageData(), moving->get_rMd());
	}
	return retval;
}

bool LungAlignment::findTranslation(vtkImageDataPtr fixed, Transform3D fixed_rMd, vtkImageDataPtr moving, Transform3D moving_rMd, Vector3D* moving_minus_fixed_r)
{
	Match result = match(fixed, fixed_rMd, moving, moving_rMd);
	if (result.found)
	{
		*moving_minus_fixed_r = result.moving_minus_fixed_r;
	}
	return result.found;
}

bool LungAlignment::findTranslation(ImagePtr fixed, ImagePtr moving, Vector3D* moving_minus_fixed_r)
{
	Match result = match(fixed, moving);
	if (result.found)
	{
		*moving_minus_fixed_r = result.moving_minus_fixed_r;
	}
	return result.found;
}

LungAlignment::Overlap LungAlignment::getOverlap(vtkImageDataPtr fixed, Transform3D fixed_rMd, vtkImageDataPtr moving, Transform3D moving_rMd)
{
	SampledLungs fixedLungs = sampleLungs(fixed, fixed_rMd);
	SampledLungs movingLungs = sampleLungs(moving, moving_rMd);
	Overlap retval;
	retval.measured = (std::count(fixedLungs.lungs.begin(), fixedLungs.lungs.end(), true) >= mMinOverlapSamples)
			&& (std::count(movingLungs.lungs.begin(), movingLungs.lungs.end(), true) >= mMinOverlapSamples);
	retval.fixedInMoving = getShareInOther(fixedLungs, movingLungs);
	retval.movingInFixed = getShareInOther(movingLungs, fixedLungs);
	return retval;
}

LungAlignment::Overlap LungAlignment::getOverlap(ImagePtr fixed, ImagePtr moving)
{
	Overlap retval;
	bool valid = fixed && moving && fixed->getBaseVtkImageData() && moving->getBaseVtkImageData();
	if (valid)
	{
		retval = getOverlap(fixed->getBaseVtkImageData(), fixed->get_rMd(), moving->getBaseVtkImageData(), moving->get_rMd());
	}
	return retval;
}

bool LungAlignment::getLungDifference(const Profile& fixedProfile, const Profile& movingProfile, const std::map<int, double>& fixedAreas, const std::map<int, double>& movingAreas, int shift, Vector3D* moving_minus_fixed_r)
{
	Bin fixedBase = getBaseline(fixedProfile);
	Bin movingBase = getBaseline(movingProfile);
	Bin fixedLungs;
	Bin movingLungs;
	for (std::map<int, double>::const_iterator iter = fixedAreas.begin(); iter != fixedAreas.end(); ++iter)
	{
		std::map<int, double>::const_iterator other = movingAreas.find(iter->first + shift);
		if ((iter->second > 0) && (other != movingAreas.end()) && (other->second > 0) && fixedProfile.count(iter->first) && movingProfile.count(other->first))
		{
			addLungs(fixedProfile.at(iter->first), fixedBase, &fixedLungs);
			addLungs(movingProfile.at(other->first), movingBase, &movingLungs);
		}
	}
	bool retval = (fixedLungs.lungSamples > 0) && (movingLungs.lungSamples > 0);
	if (retval)
	{
		*moving_minus_fixed_r = movingLungs.lungSum_r / movingLungs.lungSamples - fixedLungs.lungSum_r / fixedLungs.lungSamples;
	}
	return retval;
}

LungAlignment::Bin LungAlignment::getBaseline(const Profile& profile)
{
	Bin retval;
	double smallest = -1;
	for (Profile::const_iterator iter = profile.begin(); iter != profile.end(); ++iter)
	{
		double slices = std::max(iter->second.slices, 1.0);
		if ((smallest < 0) || (iter->second.lungSamples / slices < smallest))
		{
			smallest = iter->second.lungSamples / slices;
			retval.lungSamples = smallest;
			retval.lungSum_r = iter->second.lungSum_r / slices;
		}
	}
	return retval;
}

void LungAlignment::addLungs(const Bin& bin, const Bin& baseline, Bin* lungs)
{
	double slices = std::max(bin.slices, 1.0);
	double samples = bin.lungSamples / slices - baseline.lungSamples;
	if (samples > 0)
	{
		Vector3D baselineSum_r = baseline.lungSum_r;
		baselineSum_r[2] = baseline.lungSamples * bin.lungSum_r[2] / bin.lungSamples;
		lungs->lungSamples += samples;
		lungs->lungSum_r += bin.lungSum_r / slices - baselineSum_r;
	}
}

} // namespace cx
