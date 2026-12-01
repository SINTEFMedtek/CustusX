/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#ifndef CXLUNGALIGNMENT_H
#define CXLUNGALIGNMENT_H

#include "org_custusx_registration_method_commandline_Export.h"
#include <map>
#include "cxForwardDeclarations.h"
#include "vtkForwardDeclarations.h"
#include "cxTransform3D.h"

namespace cx
{

/**
 * Finds the translation between two chest CTs from the air in their lungs, without a segmentation.
 * The lung area along the head-feet axis is matched, so it works also when one CT covers much more
 * of the body than the other, like a whole-body PET CT and a thorax CT, and when their DICOM
 * positions differ, like scans from different sessions. The DICOM orientations are trusted.
 *
 * \ingroup org_custusx_registration_method_commandline
 */
class org_custusx_registration_method_commandline_EXPORT LungAlignment
{
public:
	struct Bin
	{
		double lungSamples = 0;
		double slices = 0;
		int lastSlice = -1;
		Vector3D lungSum_r = Vector3D(0, 0, 0);
	};
	typedef std::map<int, Bin> Profile; ///< Bins of mStep mm along the r z axis

	static Profile createProfile(vtkImageDataPtr data, Transform3D rMd); ///< Unsigned data are CT values shifted by 1024
	static bool isAxial(Transform3D rMd); ///< The slices are at most mMaxTilt from the r xy plane
	static std::map<int, double> getLungAreas(const Profile& profile, vtkImageDataPtr data); ///< Lung area in each bin (mm2), less the smallest area, which is not lung
	static bool findTranslation(vtkImageDataPtr fixed, Transform3D fixed_rMd, vtkImageDataPtr moving, Transform3D moving_rMd, Vector3D* moving_minus_fixed_r);
	static bool findTranslation(ImagePtr fixed, ImagePtr moving, Vector3D* moving_minus_fixed_r); ///< False if the lungs are not found in both

	static constexpr double mStep = 4; ///< mm between the samples and bins
	static constexpr double mLungMin = -950; ///< HU, below is air
	static constexpr double mLungMax = -500; ///< HU, above is tissue
	static constexpr double mMinLungVolume = 300000; ///< mm3 of lung needed in each CT
	static constexpr double mMinScore = 0.5; ///< Correlation [0-1] of the lung areas needed
	static constexpr double mMaxTilt = 0.5; ///< Radians between the slices and the r xy plane

private:
	static int findShift(const std::map<int, double>& fixed, const std::map<int, double>& moving, double* score); ///< Moving bin = fixed bin + shift
	static double getVolume(const std::map<int, double>& areas);
	static Bin getBaseline(const Profile& profile); ///< The lung samples and their sum in one slice of the bin with least lung, which is not lung, like the table
	static void addLungs(const Bin& bin, const Bin& baseline, Bin* lungs); ///< Adds the samples of one slice of bin, less the baseline moved to the z of the bin
	static void addSlice(vtkImageDataPtr data, Transform3D rMd, int k, int strideX, int strideY, double huShift, Profile* profile);
};

} // namespace cx

#endif // CXLUNGALIGNMENT_H
