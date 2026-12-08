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
#include <QString>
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
 * A match is rejected when it is unclear: a weak correlation, another position that fits almost
 * as well, or too little of the lungs matched. getOverlap() checks two CTs at their current
 * positions, e.g. after a registration.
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

	struct Match
	{
		bool found = false;
		bool lungsInBoth = false; ///< Axial volumes with enough lung in both, so a missing match is an unclear one, not e.g. an MR
		Vector3D moving_minus_fixed_r = Vector3D(0, 0, 0);
		double score = 0; ///< Correlation [0-1] of the lung areas at the chosen shift
		double secondScore = 0; ///< Correlation [0-1] at the best other peak, 0 if there is none
		double matchedShare = 0; ///< Share [0-1] of the lung volume that is matched, in the CT where it is largest
		QString problem; ///< Why the lungs were not matched, empty when found
	};

	struct Overlap
	{
		bool measured = false; ///< False if a CT has too few lung samples
		double fixedInMoving = 0; ///< Share [0-1] of the fixed lungs, where the moving CT covers them, that are lungs in the moving CT
		double movingInFixed = 0; ///< Share [0-1] of the moving lungs, where the fixed CT covers them, that are lungs in the fixed CT
		double getShare() const; ///< The smaller of the two
	};

	static Match match(vtkImageDataPtr fixed, Transform3D fixed_rMd, vtkImageDataPtr moving, Transform3D moving_rMd);
	static Match match(ImagePtr fixed, ImagePtr moving);
	static bool findTranslation(vtkImageDataPtr fixed, Transform3D fixed_rMd, vtkImageDataPtr moving, Transform3D moving_rMd, Vector3D* moving_minus_fixed_r);
	static bool findTranslation(ImagePtr fixed, ImagePtr moving, Vector3D* moving_minus_fixed_r); ///< False if the lungs are not matched
	static Overlap getOverlap(vtkImageDataPtr fixed, Transform3D fixed_rMd, vtkImageDataPtr moving, Transform3D moving_rMd); ///< The lungs at the current positions, e.g. after a registration
	static Overlap getOverlap(ImagePtr fixed, ImagePtr moving);

	static Profile createProfile(vtkImageDataPtr data, Transform3D rMd); ///< Data without negative values are CT values shifted by 1024
	static bool isAxial(Transform3D rMd); ///< The slices are at most mMaxTilt from the r xy plane
	static std::map<int, double> getLungAreas(const Profile& profile, vtkImageDataPtr data); ///< Lung area in each bin (mm2), less the smallest area, which is not lung
	static std::map<int, double> getScores(const std::map<int, double>& fixed, const std::map<int, double>& moving); ///< Correlation [0-1] of the lung areas for each shift: moving bin = fixed bin + shift
	static double getSecondPeak(const std::map<int, double>& scores, int best); ///< The highest other local maximum, separated from best by a dip. 0 if none
	static double getMatchedShare(const std::map<int, double>& areas, const std::map<int, double>& other, int shift); ///< Share [0-1] of the lung volume in areas whose bin + shift has lungs in other

	static constexpr double mStep = 4; ///< mm between the samples and bins
	static constexpr double mLungMin = -950; ///< HU, below is air
	static constexpr double mLungMax = -500; ///< HU, above is tissue
	static constexpr double mMinLungVolume = 300000; ///< mm3 of lung needed in each CT
	static constexpr double mMinScore = 0.5; ///< Correlation [0-1] of the lung areas needed
	static constexpr double mMaxSecondPeak = 0.9; ///< A second peak above this share of the best makes the match ambiguous
	static constexpr double mPeakDip = 0.8; ///< Two peaks are separate when the scores between them fall below this share of the lower one
	static constexpr double mMinMatchedShare = 0.6; ///< Share [0-1] of the lung volume that must be matched, in at least one of the CTs
	static constexpr double mMinRegisteredOverlap = 0.5; ///< Suggested limit for Overlap::getShare() after a registration. To be tuned on real data
	static constexpr int mMinOverlapSamples = 100; ///< Lung samples needed in each CT to measure the overlap
	static constexpr double mMaxTilt = 0.5; ///< Radians between the slices and the r xy plane

private:
	static QString findAreaProblem(Transform3D fixed_rMd, Transform3D moving_rMd, const std::map<int, double>& fixedAreas, const std::map<int, double>& movingAreas);
	static QString findMatchProblem(const Match& match);
	static void matchAreas(const Profile& fixedProfile, const Profile& movingProfile, const std::map<int, double>& fixedAreas, const std::map<int, double>& movingAreas, Match* match);
	static int getBestShift(const std::map<int, double>& scores, double* score);
	static bool getLungDifference(const Profile& fixedProfile, const Profile& movingProfile, const std::map<int, double>& fixedAreas, const std::map<int, double>& movingAreas, int shift, Vector3D* moving_minus_fixed_r);
	static double getVolume(const std::map<int, double>& areas);
	static Bin getBaseline(const Profile& profile); ///< The lung samples and their sum in one slice of the bin with least lung, which is not lung, like the table
	static void addLungs(const Bin& bin, const Bin& baseline, Bin* lungs); ///< Adds the samples of one slice of bin, less the baseline moved to the z of the bin
};

} // namespace cx

#endif // CXLUNGALIGNMENT_H
