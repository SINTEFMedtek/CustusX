/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#ifndef CXAIRWAYWALLDETAIL_H_
#define CXAIRWAYWALLDETAIL_H_

#include "org_custusx_filter_airwaysfromcenterline_Export.h"
#include <vector>
#include <functional>
#include <QColor>
#include "cxForwardDeclarations.h"
#include "cxTransform3D.h"
#include "cxVector3D.h"

namespace cx
{
typedef std::shared_ptr<class BranchList> BranchListPtr;

enum AIRWAY_WALL_DEBUG_COLORING
{
	awdcNONE,
	awdcTHETA,
	awdcS,
	awdcGENERATION
};

/**
 * Parameters for the generic airway wall detail: cartilage rings and the posterior membranous wall.
 * Distances in mm, angles in radians.
 */
struct org_custusx_filter_airwaysfromcenterline_EXPORT AirwayWallDetailParameters
{
	double ringPitch = 5.5;
	double ringPitchVariation = 0.15; ///< [0-1] relative random variation of the pitch
	double ringWidth = 4.5; ///< full width of the raised-cosine ring profile; half-height width is half of this
	double ringWidthVariation = 0.2; ///< [0-1]
	double ringAmplitude = 0.2; ///< inward displacement of the ring ridges. Larger gives dark edges at grazing view
	double ringTilt = 0.5; ///< max shift of a ring along the branch, varying around the circumference
	double ringBreakProbability = 0.1; ///< [0-1] for trachea and main bronchi
	double ringBreakProbabilityLobar = 0.5; ///< [0-1] for lobar bronchi and beyond, giving irregular plates
	double membranousAngle = 2.0*M_PI/3.0; ///< posterior sector without cartilage, centered on theta = 0
	double membranousEdge = M_PI/9.0; ///< width of the soft edge between rings and membranous wall
	double foldAmplitude = 0.08;
	double foldSpacing = 2.0; ///< distance between longitudinal folds on the membranous wall
	double surfaceSmoothing = 1.0; ///< [0-1] smooth away the corrugations of the segmented airway wall, in all branches
	double radiusFilterDistance = 2.0; ///< pits and flaps are found relative to the median radius within this distance along the branch
	double radiusFilterAngle = M_PI/12.0; ///< and within this angle around it
	double radiusFilterTolerance = 0.3; ///< deviations from the median radius larger than this, or the relative tolerance, are limited
	double radiusFilterRelativeTolerance = 0.05; ///< [0-1] of the median radius
	double shrinkageCompensationDistance = 1.0; ///< smoothing shrinks thin airways, and the shrinkage is undone: the median per mm along the airway, Gaussian averaged with this sigma. Short, as it changes along the airway
	double carinaSharpening = 0.5; ///< [0-1) the wall between two child airways is compressed towards its middle by this fraction at the carina tip. CT blurs the thin carina into a broad hump
	double carinaExtension = 0.3; ///< the carina tip is extended proximally by up to this times the child airway radius
	double carinaSharpeningDistance = 3.0; ///< the carina sharpening fades out within this distance distally from the tip, in units of child airway radius
	// The carina ridge is paler in bronchoscopy: the mucosa is stretched over it and shows fewer vessels. Marked by the carinaHighlight array.
	double carinaHighlightWidth = 0.5; ///< the highlight falls off gradually across the ridge, to zero at this distance from its middle, in units of child airway radius
	double carinaHighlightLength = 1.5; ///< and distally from the tip within this distance, in units of child airway radius
	double carinaHighlightRidgeLength = 1.0; ///< along the ridge it reaches this far from the middle on each side, in units of child airway radius
	double carinaHighlightMinimumWidth = 0.4; ///< mm, so that the highlight covers some vertices on the carinas of small airways
	double bifurcationDistance = 1.5; ///< detail fades in over this distance from a bifurcation, in units of airway radius
	double maxDistanceFactor = 2.5; ///< the detail fades out on vertices further from the centerline than this times the airway radius, gone at 1.6 times that
	// Colors sampled from bronchoscopy video of 24 patients (chroma at equal brightness). Ring brightness carries
	// about half of the measured ring/inter-ring contrast of 1.4, as the relief shading adds the rest.
	QColor mucosaColor = QColor(220, 112, 84); ///< between the rings, and beyond the trachea and main bronchi
	QColor ringColor = QColor(222, 132, 105);
	QColor membranousColor = QColor(233, 126, 98);
	double colorStrength = 1.0; ///< [0-1]
	double colorVariation = 0.12; ///< [0-1] relative low-frequency brightness variation
	double colorHueVariation = 0.08; ///< [0-1] relative low-frequency variation between redder and more yellow
	double colorVariationScale = 25.0; ///< wavelength of the color variation
	unsigned int seed = 54;
	AIRWAY_WALL_DEBUG_COLORING debugColoring = awdcNONE;
};

/** One cartilage ring along a branch. Positions are arc length s along the branch. */
struct org_custusx_filter_airwaysfromcenterline_EXPORT AirwayRing
{
	double center = 0;
	double width = 0;
	double tilt = 0;
	double tiltPhase = 0;
	bool hasBreak = false;
	double breakTheta = 0;
	double breakHalfWidth = 0;
};

/**
 * Generic, realistic detail on the airway wall mesh for the virtual bronchoscopy:
 * cartilage rings and the posterior membranous wall, as geometry and per-vertex color.
 *
 * Each vertex is parametrized from the closest centerline point. The arrays are kept on the mesh for later use:
 * branchId, generation (1 = trachea), s (arc length from the start of the airway, which continues through joints
 * that are not divisions), theta (angle around the branch, 0 = posterior, positive towards the patient's left in the trachea),
 * rLocal (distance to the centerline) and bifurcationWeight ([0-1], 0 at bifurcations).
 * carinaHighlight ([0-1], 1 on the carina ridges, falling off fast) is computed on the final, sharpened wall.
 * The arrays describe the wall before smoothing and carina sharpening moved the points, which the rings and colors are also
 * computed from. Near the reshaped carinas rLocal no longer matches the final geometry exactly, and the rings shift slightly there.
 */
class org_custusx_filter_airwaysfromcenterline_EXPORT AirwayWallDetail
{
public:
	/// Returns an empty mesh if isCancelled, checked between the steps, returns true
	static vtkPolyDataPtr createDetailedMesh(vtkPolyDataPtr airwayWalls_d, Transform3D rMd, BranchListPtr branches_r, const AirwayWallDetailParameters& parameters = AirwayWallDetailParameters(),
											 std::function<bool()> isCancelled = std::function<bool()>());
	static void sharpenCarinas(vtkPolyDataPtr airwayWalls_d, Transform3D rMd, BranchListPtr branches_r, const AirwayWallDetailParameters& parameters = AirwayWallDetailParameters());
	static void addCarinaHighlight(vtkPolyDataPtr airwayWalls_d, Transform3D rMd, BranchListPtr branches_r, const AirwayWallDetailParameters& parameters = AirwayWallDetailParameters());
	static void addParametrization(vtkPolyDataPtr airwayWalls_d, Transform3D rMd, BranchListPtr branches_r, const AirwayWallDetailParameters& parameters = AirwayWallDetailParameters());

	static double generationWeight(int generation);
	static bool hasMembranousWall(int generation);
	static double cartilageMask(double theta, const AirwayWallDetailParameters& parameters);
	static double bifurcationWeight(double s, double branchLength, double radius, bool hasParent, bool hasChildren, const AirwayWallDetailParameters& parameters);
	static std::vector<AirwayRing> createRings(double branchLength, int generation, unsigned int seed, const AirwayWallDetailParameters& parameters);
	static double ringProfile(double s, double theta, const std::vector<AirwayRing>& rings);
	static double membranousFolds(double theta, double rLocal, const AirwayWallDetailParameters& parameters);
	static double wrapAngle(double angle);

	static int currentVersion();
	static int getVersion(vtkPolyDataPtr detailedMesh);

	static const char* branchIdArrayName();
	static const char* generationArrayName();
	static const char* sArrayName();
	static const char* thetaArrayName();
	static const char* rLocalArrayName();
	static const char* bifurcationWeightArrayName();
	static const char* carinaHighlightArrayName();
	static const char* colorArrayName();
	static const char* versionArrayName();
};

} // namespace cx

#endif // CXAIRWAYWALLDETAIL_H_
