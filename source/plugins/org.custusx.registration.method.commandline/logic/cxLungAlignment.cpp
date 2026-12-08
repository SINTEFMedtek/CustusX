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
int getStride(double spacing)
{
	return std::max(1, int(std::round(LungAlignment::mStep / spacing)));
}
}

LungAlignment::Profile LungAlignment::createProfile(vtkImageDataPtr data, Transform3D rMd)
{
	Profile retval;
	int* extent = data->GetExtent();
	double* spacing = data->GetSpacing();
	int strideZ = std::max(1, int(std::floor(mStep / spacing[2])));
	double huShift = (data->GetScalarTypeMin() >= 0) ? -1024 : 0;
	for (int k = extent[4]; k <= extent[5]; k += strideZ)
	{
		addSlice(data, rMd, k, getStride(spacing[0]), getStride(spacing[1]), huShift, &retval);
	}
	return retval;
}

bool LungAlignment::isAxial(Transform3D rMd)
{
	Vector3D sliceNormal_r = rMd.vector(Vector3D(0, 0, 1)).normalized();
	return std::abs(sliceNormal_r[2]) > std::cos(mMaxTilt);
}

void LungAlignment::addSlice(vtkImageDataPtr data, Transform3D rMd, int k, int strideX, int strideY, double huShift, Profile* profile)
{
	int dims[3];
	data->GetDimensions(dims);
	int* extent = data->GetExtent();
	double* spacing = data->GetSpacing();
	double* origin = data->GetOrigin();
	int nx = (dims[0] + strideX - 1) / strideX;
	int ny = (dims[1] + strideY - 1) / strideY;
	std::vector<double> values(nx * ny);
	std::vector<int> rowFirst(ny, nx), rowLast(ny, -1), columnFirst(nx, ny), columnLast(nx, -1);
	for (int y = 0; y < ny; ++y)
	{
		for (int x = 0; x < nx; ++x)
		{
			double value = data->GetScalarComponentAsDouble(extent[0] + x * strideX, extent[2] + y * strideY, k, 0) + huShift;
			values[y * nx + x] = value;
			if (value > mLungMax)
			{
				rowFirst[y] = std::min(rowFirst[y], x);
				rowLast[y] = std::max(rowLast[y], x);
				columnFirst[x] = std::min(columnFirst[x], y);
				columnLast[x] = std::max(columnLast[x], y);
			}
		}
	}
	Vector3D center_d(origin[0] + spacing[0] * (extent[0] + extent[1]) / 2, origin[1] + spacing[1] * (extent[2] + extent[3]) / 2, origin[2] + spacing[2] * k);
	Bin& bin = (*profile)[int(std::floor(rMd.coord(center_d)[2] / mStep))];
	bin.slices += (bin.lastSlice == k) ? 0 : 1;
	bin.lastSlice = k;
	for (int y = 0; y < ny; ++y)
	{
		for (int x = 0; x < nx; ++x)
		{
			double value = values[y * nx + x];
			bool inside = (x > rowFirst[y]) && (x < rowLast[y]) && (y > columnFirst[x]) && (y < columnLast[x]);
			if (inside && (value > mLungMin) && (value < mLungMax))
			{
				Vector3D position_d(origin[0] + spacing[0] * (extent[0] + x * strideX), origin[1] + spacing[1] * (extent[2] + y * strideY), origin[2] + spacing[2] * k);
				bin.lungSamples += 1;
				bin.lungSum_r += rMd.coord(position_d);
			}
		}
	}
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

int LungAlignment::findShift(const std::map<int, double>& fixed, const std::map<int, double>& moving, double* score)
{
	double fixedEnergy = 0;
	double movingEnergy = 0;
	for (std::map<int, double>::const_iterator iter = fixed.begin(); iter != fixed.end(); ++iter)
	{
		fixedEnergy += iter->second * iter->second;
	}
	for (std::map<int, double>::const_iterator iter = moving.begin(); iter != moving.end(); ++iter)
	{
		movingEnergy += iter->second * iter->second;
	}
	int retval = 0;
	*score = 0;
	double norm = std::sqrt(fixedEnergy * movingEnergy);
	int firstShift = moving.begin()->first - fixed.rbegin()->first;
	int lastShift = moving.rbegin()->first - fixed.begin()->first;
	for (int shift = firstShift; (shift <= lastShift) && (norm > 0); ++shift)
	{
		double sum = 0;
		for (std::map<int, double>::const_iterator iter = fixed.begin(); iter != fixed.end(); ++iter)
		{
			std::map<int, double>::const_iterator match = moving.find(iter->first + shift);
			sum += (match != moving.end()) ? iter->second * match->second : 0;
		}
		if (sum / norm > *score)
		{
			*score = sum / norm;
			retval = shift;
		}
	}
	return retval;
}

bool LungAlignment::findTranslation(vtkImageDataPtr fixed, Transform3D fixed_rMd, vtkImageDataPtr moving, Transform3D moving_rMd, Vector3D* moving_minus_fixed_r)
{
	Profile fixedProfile = createProfile(fixed, fixed_rMd);
	Profile movingProfile = createProfile(moving, moving_rMd);
	std::map<int, double> fixedAreas = getLungAreas(fixedProfile, fixed);
	std::map<int, double> movingAreas = getLungAreas(movingProfile, moving);
	bool retval = isAxial(fixed_rMd) && isAxial(moving_rMd) && (getVolume(fixedAreas) > mMinLungVolume) && (getVolume(movingAreas) > mMinLungVolume);
	double score = 0;
	int shift = retval ? findShift(fixedAreas, movingAreas, &score) : 0;
	retval = retval && (score > mMinScore);
	Bin fixedBase = getBaseline(fixedProfile);
	Bin movingBase = getBaseline(movingProfile);
	Bin fixedLungs;
	Bin movingLungs;
	for (std::map<int, double>::const_iterator iter = fixedAreas.begin(); retval && (iter != fixedAreas.end()); ++iter)
	{
		std::map<int, double>::const_iterator match = movingAreas.find(iter->first + shift);
		if ((iter->second > 0) && (match != movingAreas.end()) && (match->second > 0) && fixedProfile.count(iter->first) && movingProfile.count(match->first))
		{
			addLungs(fixedProfile[iter->first], fixedBase, &fixedLungs);
			addLungs(movingProfile[match->first], movingBase, &movingLungs);
		}
	}
	retval = retval && (fixedLungs.lungSamples > 0) && (movingLungs.lungSamples > 0);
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

bool LungAlignment::findTranslation(ImagePtr fixed, ImagePtr moving, Vector3D* moving_minus_fixed_r)
{
	bool valid = fixed && moving && fixed->getBaseVtkImageData() && moving->getBaseVtkImageData();
	return valid && findTranslation(fixed->getBaseVtkImageData(), fixed->get_rMd(), moving->getBaseVtkImageData(), moving->get_rMd(), moving_minus_fixed_r);
}

} // namespace cx
