/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxAirwayWallDetail.h"
#include <cmath>
#include <random>
#include <algorithm>
#include <map>
#include <set>
#include <tuple>
#include <vtkPolyData.h>
#include <vtkPointData.h>
#include <vtkCellData.h>
#include <vtkFieldData.h>
#include <vtkPoints.h>
#include <vtkIntArray.h>
#include <vtkDoubleArray.h>
#include <vtkFloatArray.h>
#include <vtkUnsignedCharArray.h>
#include <vtkStaticPointLocator.h>
#include <vtkPolyDataNormals.h>
#include <vtkWindowedSincPolyDataFilter.h>
#include <vtkCleanPolyData.h>
#include <vtkTriangleFilter.h>
#include <vtkCellArray.h>
#include <vtkIdList.h>
#include "vtkForwardDeclarations.h"
#include "cxBranchList.h"
#include "cxBranch.h"

namespace cx
{

namespace
{
struct CenterlineSample
{
	int branchId = -1;
	int segmentId = -1; ///< the first branch of the airway segment, which continues through joints that are not divisions
	int generation = 0;
	double s = 0;
	double branchLength = 0;
	bool hasParent = false;
	bool hasChildren = false;
	double radius = 0;
	double branchRadius = 0; ///< median of the radius along the branch, less noisy
	Vector3D position = Vector3D::Zero();
	Vector3D tangent = Vector3D::UnitZ();
	Vector3D posteriorAxis = Vector3D::UnitY();
};

struct VertexParameters
{
	int branchId = -1;
	int segmentId = -1;
	int generation = 0;
	double s = 0;
	double theta = 0;
	double rLocal = 0;
	double airwayRadius = 0; ///< smooth radius from the centerline, rLocal if unknown
	double bifurcationWeight = 0; ///< junctionWeight*distanceWeight
	double junctionWeight = 0; ///< fades out smoothly along the airway at bifurcations
	double distanceWeight = 0; ///< fades out smoothly where the wall is far from the centerline
	Vector3D inward = Vector3D::Zero();
	Vector3D tangent = Vector3D::UnitZ(); ///< of the centerline
};

double smoothstep(double edge0, double edge1, double x)
{
	double t = (edge1 > edge0) ? std::min(1.0, std::max(0.0, (x - edge0)/(edge1 - edge0))) : double(x >= edge1);
	return t*t*(3.0 - 2.0*t);
}

/** Uniform random number in [0,1), from the standardized mt19937 output so it is the same on all platforms */
double uniform(std::mt19937& rng)
{
	return double(rng())/4294967296.0;
}

Vector3D projectPerpendicular(Vector3D v, Vector3D tangent)
{
	return v - dot(v, tangent)*tangent;
}

/** The carried frame direction, or a fallback perpendicular to the tangent where it is undefined */
Vector3D carriedOrFallback(Vector3D carried, Vector3D projected, double posteriorWeight, Vector3D left, Vector3D tangent)
{
	Vector3D retval = carried;
	if(retval.length() < 1e-6)
	{
		retval = (posteriorWeight > 0) ? projected : projectPerpendicular(left, tangent);
	}
	if(retval.length() < 1e-6)
	{
		retval = projectPerpendicular(Vector3D::UnitX(), tangent).length() > 1e-6 ? projectPerpendicular(Vector3D::UnitX(), tangent) : projectPerpendicular(Vector3D::UnitY(), tangent);
	}
	return retval;
}

/** Direction perpendicular to the branch that points posterior (theta = 0), for each sample along a branch.
 *  A parallel-transported frame turned towards posterior, only partly where posterior is poorly defined, so theta changes smoothly. */
class PosteriorAxis
{
public:
	PosteriorAxis(Vector3D posterior, Vector3D left) : mPosterior(posterior), mLeft(left) {}
	Vector3D next(Vector3D tangent)
	{
		Vector3D projected = projectPerpendicular(mPosterior, tangent);
		double posteriorWeight = smoothstep(0.2, 0.5, projected.length());
		Vector3D carried = mStarted ? projectPerpendicular(mCarried, tangent) : Vector3D(Vector3D::Zero());
		mCarried = carriedOrFallback(carried, projected, posteriorWeight, mLeft, tangent).normal();
		Vector3D carriedNormal = cross(tangent, mCarried);
		if(projected.length() > 1e-6)
		{
			double angle = std::atan2(dot(projected, carriedNormal), dot(projected, mCarried));
			// The same turn as for the previous sample, not the other way round
			angle += 2.0*M_PI*std::round((mAngle - angle)/(2.0*M_PI));
			mAngle = mStarted ? angle : std::remainder(angle, 2.0*M_PI);
		}
		mStarted = true;
		double turn = posteriorWeight*mAngle;
		return (std::cos(turn)*mCarried + std::sin(turn)*carriedNormal).normal();
	}
private:
	Vector3D mPosterior;
	Vector3D mLeft;
	bool mStarted = false;
	Vector3D mCarried = Vector3D::Zero();
	double mAngle = 0;
};

double branchLength(BranchPtr branch)
{
	Eigen::MatrixXd positions = branch->getPositions();
	double retval = 0;
	for(int j = 1; j < positions.cols(); ++j)
	{
		retval += (positions.col(j) - positions.col(j-1)).norm();
	}
	return retval;
}

/** Distance from the end of the parent to the start of the child, which may start one sample further on */
double jointGap(BranchPtr parent, BranchPtr child)
{
	Eigen::MatrixXd parentPositions = parent->getPositions();
	Eigen::MatrixXd childPositions = child->getPositions();
	double retval = 0.0;
	if(parentPositions.cols() != 0 && childPositions.cols() != 0)
	{
		retval = (childPositions.col(0) - parentPositions.col(parentPositions.cols() - 1)).norm();
	}
	return retval;
}

/** The airway between two real divisions: an only child continues its parent, without bifurcation fade, and with the same rings */
struct AirwaySegment
{
	int firstBranchId = -1; ///< its rings are used for the whole segment
	double sOffset = 0; ///< arc length from the start of the segment to the start of the branch
	double length = 0;
	bool hasParent = false; ///< starts at a division
	bool hasChildren = false; ///< ends at a division
};

/** The first branch of the segment of branch, and the arc length from its start to the start of branch */
BranchPtr segmentStart(BranchPtr branch, int maxSteps, double& sOffset)
{
	BranchPtr retval = branch;
	int steps = 0;
	while(retval->getParentBranch() && retval->getParentBranch()->getChildBranches().size() == 1 && steps++ < maxSteps)
	{
		BranchPtr parent = retval->getParentBranch();
		sOffset += branchLength(parent) + jointGap(parent, retval);
		retval = parent;
	}
	return retval;
}

/** The last branch of the segment of branch, adding the lengths of the branches after it to length */
BranchPtr segmentEnd(BranchPtr branch, int maxSteps, double& length)
{
	BranchPtr retval = branch;
	int steps = 0;
	while(retval->getChildBranches().size() == 1 && steps++ < maxSteps)
	{
		BranchPtr child = retval->getChildBranches()[0];
		length += jointGap(retval, child) + branchLength(child);
		retval = child;
	}
	return retval;
}

std::vector<AirwaySegment> findAirwaySegments(const std::vector<BranchPtr>& branches)
{
	std::vector<AirwaySegment> retval(branches.size());
	std::function<int(BranchPtr)> idOf = [&](BranchPtr branch) { return int(std::find(branches.begin(), branches.end(), branch) - branches.begin()); };
	for(size_t i = 0; i < branches.size(); ++i)
	{
		double sOffset = 0;
		BranchPtr first = segmentStart(branches[i], int(branches.size()), sOffset);
		double length = sOffset + branchLength(branches[i]);
		BranchPtr last = segmentEnd(branches[i], int(branches.size()), length);
		retval[i].firstBranchId = idOf(first);
		retval[i].sOffset = sOffset;
		retval[i].length = length;
		retval[i].hasParent = bool(first->getParentBranch());
		retval[i].hasChildren = last->getChildBranches().size() > 1;
	}
	return retval;
}

/** Median of the positive radii along the branch, 0 if none */
double medianRadius(BranchPtr branch)
{
	Eigen::VectorXd radius = branch->getRadius();
	std::vector<double> radii;
	for(int j = 0; j < radius.size(); ++j)
	{
		if(radius(j) > 0)
		{
			radii.push_back(radius(j));
		}
	}
	double retval = 0;
	if(!radii.empty())
	{
		std::nth_element(radii.begin(), radii.begin() + radii.size()/2, radii.end());
		retval = radii[radii.size()/2];
	}
	return retval;
}

void addBranchSamples(BranchPtr branch, int branchId, const AirwaySegment& segment, Transform3D dMr, PosteriorAxis& posteriorAxis, std::vector<CenterlineSample>& samples)
{
	Eigen::MatrixXd positions = branch->getPositions();
	Eigen::MatrixXd orientations = branch->getOrientations();
	Eigen::VectorXd radius = branch->getRadius();
	double branchRadius = medianRadius(branch);
	double s = 0;
	for(int j = 0; j < positions.cols(); ++j)
	{
		CenterlineSample sample;
		sample.branchId = branchId;
		sample.segmentId = segment.firstBranchId;
		sample.generation = branch->findGenerationNumber();
		sample.position = dMr.coord(Vector3D(positions.col(j)));
		s += (j > 0) ? (sample.position - samples.back().position).length() : 0.0;
		sample.s = segment.sOffset + s;
		Vector3D tangent = (j < orientations.cols()) ? dMr.vector(Vector3D(orientations.col(j))) : Vector3D::Zero();
		sample.tangent = (tangent.length() > 1e-10) ? tangent.normal() : Vector3D::UnitZ();
		sample.posteriorAxis = posteriorAxis.next(sample.tangent);
		sample.radius = (radius.size() == positions.cols()) ? radius(j) : 0.0;
		sample.branchRadius = branchRadius;
		sample.hasParent = segment.hasParent;
		sample.hasChildren = segment.hasChildren;
		sample.branchLength = segment.length;
		samples.push_back(sample);
	}
}

/** The samples of the airway segment that starts with the branch firstId. The posterior axis is carried on from a branch to its only
 *  child, as s and the rings are, so that theta doesn't jump at the joint. */
void addSegmentSamples(const std::vector<BranchPtr>& branches, int firstId, const std::vector<AirwaySegment>& segments, Transform3D dMr,
					   std::vector<std::vector<CenterlineSample> >& branchSamples)
{
	PosteriorAxis posteriorAxis(dMr.vector(Vector3D(0, 1, 0)).normal(), dMr.vector(Vector3D(1, 0, 0)).normal()); // reference space is LPS
	int id = firstId;
	for(size_t steps = 0; id >= 0 && steps < branches.size(); ++steps)
	{
		addBranchSamples(branches[id], id, segments[id], dMr, posteriorAxis, branchSamples[id]);
		branchVector children = branches[id]->getChildBranches();
		std::vector<BranchPtr>::const_iterator child = (children.size() == 1) ? std::find(branches.begin(), branches.end(), children[0]) : branches.end();
		id = (child != branches.end()) ? int(child - branches.begin()) : -1;
	}
}

std::vector<CenterlineSample> createCenterlineSamples(BranchListPtr branches_r, Transform3D dMr)
{
	std::vector<BranchPtr> branches = branches_r ? branches_r->getBranches() : std::vector<BranchPtr>();
	std::vector<AirwaySegment> segments = findAirwaySegments(branches);
	std::vector<std::vector<CenterlineSample> > branchSamples(branches.size());
	for(int i = 0; i < int(branches.size()); ++i)
	{
		if(segments[i].firstBranchId == i)
		{
			addSegmentSamples(branches, i, segments, dMr, branchSamples);
		}
	}
	std::vector<CenterlineSample> retval;
	for(size_t i = 0; i < branchSamples.size(); ++i)
	{
		retval.insert(retval.end(), branchSamples[i].begin(), branchSamples[i].end());
	}
	return retval;
}

vtkSmartPointer<vtkStaticPointLocator> createLocator(const std::vector<CenterlineSample>& samples)
{
	vtkPointsPtr points = vtkPointsPtr::New();
	for(size_t i = 0; i < samples.size(); ++i)
	{
		points->InsertNextPoint(samples[i].position.data());
	}
	vtkPolyDataPtr polyData = vtkPolyDataPtr::New();
	polyData->SetPoints(points);
	vtkSmartPointer<vtkStaticPointLocator> retval = vtkSmartPointer<vtkStaticPointLocator>::New();
	retval->SetDataSet(polyData);
	retval->BuildLocator();
	return retval;
}

VertexParameters parametrizeVertex(Vector3D position, const CenterlineSample& sample, const AirwayWallDetailParameters& parameters)
{
	VertexParameters retval;
	Vector3D v = position - sample.position;
	double along = dot(v, sample.tangent);
	Vector3D perpendicular = v - along*sample.tangent;
	Vector3D e1 = cross(sample.tangent, sample.posteriorAxis);
	retval.branchId = sample.branchId;
	retval.segmentId = sample.segmentId;
	retval.generation = sample.generation;
	retval.s = sample.s + along;
	retval.rLocal = perpendicular.length();
	retval.theta = std::atan2(dot(perpendicular, e1), dot(perpendicular, sample.posteriorAxis));
	retval.inward = (retval.rLocal > 1e-10) ? Vector3D(-perpendicular/retval.rLocal) : Vector3D(Vector3D::Zero());
	retval.tangent = sample.tangent;
	retval.airwayRadius = (sample.radius > 0) ? sample.radius : retval.rLocal;
	retval.junctionWeight = AirwayWallDetail::bifurcationWeight(retval.s, sample.branchLength, retval.airwayRadius, sample.hasParent, sample.hasChildren, parameters);
	// A smooth fade, as the centerline radius is noisy and often too small in thin airways
	double radius = std::max(sample.radius, sample.branchRadius);
	retval.distanceWeight = (radius > 0) ? 1.0 - smoothstep(parameters.maxDistanceFactor*radius, 1.6*parameters.maxDistanceFactor*radius, retval.rLocal) : 1.0;
	retval.bifurcationWeight = retval.junctionWeight*retval.distanceWeight;
	return retval;
}

std::vector<VertexParameters> parametrize(vtkPolyDataPtr polyData_d, Transform3D rMd, BranchListPtr branches_r, const AirwayWallDetailParameters& parameters)
{
	std::vector<VertexParameters> retval(polyData_d->GetNumberOfPoints());
	std::vector<CenterlineSample> samples = createCenterlineSamples(branches_r, rMd.inverse());
	if(!samples.empty())
	{
		vtkSmartPointer<vtkStaticPointLocator> locator = createLocator(samples);
		for(vtkIdType i = 0; i < polyData_d->GetNumberOfPoints(); ++i)
		{
			Vector3D position(polyData_d->GetPoint(i));
			vtkIdType closest = locator->FindClosestPoint(position.data());
			if(closest >= 0 && closest < vtkIdType(samples.size())) // not found for coordinates that are not numbers
			{
				retval[i] = parametrizeVertex(position, samples[closest], parameters);
			}
		}
	}
	return retval;
}

template<class ARRAY>
vtkSmartPointer<ARRAY> createArray(const char* name, vtkIdType size)
{
	vtkSmartPointer<ARRAY> retval = vtkSmartPointer<ARRAY>::New();
	retval->SetName(name);
	retval->SetNumberOfValues(size);
	return retval;
}

void addParameterArrays(vtkPolyDataPtr polyData, const std::vector<VertexParameters>& vertices)
{
	vtkIdType size = vtkIdType(vertices.size());
	vtkSmartPointer<vtkIntArray> branchId = createArray<vtkIntArray>(AirwayWallDetail::branchIdArrayName(), size);
	vtkSmartPointer<vtkIntArray> generation = createArray<vtkIntArray>(AirwayWallDetail::generationArrayName(), size);
	vtkSmartPointer<vtkDoubleArray> s = createArray<vtkDoubleArray>(AirwayWallDetail::sArrayName(), size);
	vtkSmartPointer<vtkDoubleArray> theta = createArray<vtkDoubleArray>(AirwayWallDetail::thetaArrayName(), size);
	vtkSmartPointer<vtkDoubleArray> rLocal = createArray<vtkDoubleArray>(AirwayWallDetail::rLocalArrayName(), size);
	vtkSmartPointer<vtkDoubleArray> weight = createArray<vtkDoubleArray>(AirwayWallDetail::bifurcationWeightArrayName(), size);
	for(vtkIdType i = 0; i < size; ++i)
	{
		branchId->SetValue(i, vertices[i].branchId);
		generation->SetValue(i, vertices[i].generation);
		s->SetValue(i, vertices[i].s);
		theta->SetValue(i, vertices[i].theta);
		rLocal->SetValue(i, vertices[i].rLocal);
		weight->SetValue(i, vertices[i].bifurcationWeight);
	}
	vtkPointData* pointData = polyData->GetPointData();
	pointData->AddArray(branchId);
	pointData->AddArray(generation);
	pointData->AddArray(s);
	pointData->AddArray(theta);
	pointData->AddArray(rLocal);
	pointData->AddArray(weight);
}

std::vector<std::vector<AirwayRing> > createRingsForBranches(BranchListPtr branches_r, const AirwayWallDetailParameters& parameters)
{
	std::vector<std::vector<AirwayRing> > retval;
	std::vector<BranchPtr> branches = branches_r ? branches_r->getBranches() : std::vector<BranchPtr>();
	std::vector<AirwaySegment> segments = findAirwaySegments(branches);
	for(size_t i = 0; i < branches.size(); ++i)
	{
		// The same rings for all branches of a segment: same seed, length and generation
		unsigned int seed = parameters.seed*1000003u + unsigned(segments[i].firstBranchId);
		retval.push_back(AirwayWallDetail::createRings(segments[i].length + parameters.ringPitch, branches[i]->findGenerationNumber(), seed, parameters));
	}
	return retval;
}

/** Smooth low-frequency noise in about [-1,1], from a sum of plane waves with random directions */
class ColorNoise
{
public:
	ColorNoise(unsigned int seed, double wavelength)
	{
		std::mt19937 rng(seed);
		for(int i = 0; i < mNumberOfWaves; ++i)
		{
			double z = 2.0*uniform(rng) - 1.0;
			double phi = 2.0*M_PI*uniform(rng);
			double r = std::sqrt(1.0 - z*z);
			double length = 2.0*M_PI/(wavelength*(0.6 + 0.8*uniform(rng)));
			mWaveVectors.push_back(length*Vector3D(r*std::cos(phi), r*std::sin(phi), z));
			mPhases.push_back(2.0*M_PI*uniform(rng));
		}
	}
	double value(Vector3D position) const
	{
		double sum = 0;
		for(int i = 0; i < mNumberOfWaves; ++i)
		{
			sum += std::sin(dot(mWaveVectors[i], position) + mPhases[i]);
		}
		return sum/std::sqrt(0.5*mNumberOfWaves);
	}
private:
	const int mNumberOfWaves = 8;
	std::vector<Vector3D> mWaveVectors;
	std::vector<double> mPhases;
};

Vector3D toVector(QColor color)
{
	return Vector3D(color.red(), color.green(), color.blue());
}

Vector3D mix(Vector3D a, Vector3D b, double t)
{
	return (1.0 - t)*a + t*b;
}

Vector3D debugColor(const VertexParameters& vertex, AIRWAY_WALL_DEBUG_COLORING coloring)
{
	const QColor generationColors[] = {Qt::gray, Qt::red, Qt::yellow, Qt::green, Qt::cyan, Qt::blue, Qt::magenta};
	QColor retval = Qt::gray;
	if(coloring == awdcTHETA)
	{
		double hue = std::fmod(vertex.theta/(2.0*M_PI) + 1.0, 1.0); // posterior red, left yellow-green, anterior cyan, right purple
		retval = QColor::fromHsvF(hue, 0.9, 0.9);
	}
	else if(coloring == awdcS)
	{
		retval = QColor::fromHsvF(0.6, 0.8, 0.55 + 0.45*std::cos(2.0*M_PI*vertex.s/10.0));
	}
	else if(coloring == awdcGENERATION)
	{
		retval = generationColors[std::min(std::max(vertex.generation, 0), 6)];
	}
	return toVector(retval);
}

struct WallDetail
{
	double ring = 0;
	double membranous = 0;
	double displacement = 0;
};

WallDetail computeWallDetail(const VertexParameters& vertex, const std::vector<std::vector<AirwayRing> >& rings, const AirwayWallDetailParameters& parameters)
{
	WallDetail retval;
	double weight = AirwayWallDetail::generationWeight(vertex.generation)*vertex.bifurcationWeight;
	if(weight > 0 && vertex.branchId >= 0 && vertex.branchId < int(rings.size()))
	{
		// Further out, the cartilage plates go all around the airway
		bool membranousWall = AirwayWallDetail::hasMembranousWall(vertex.generation);
		double cartilage = membranousWall ? AirwayWallDetail::cartilageMask(vertex.theta, parameters) : 1.0;
		retval.ring = weight*cartilage*AirwayWallDetail::ringProfile(vertex.s, vertex.theta, rings[vertex.branchId]);
		double membranousWeight = membranousWall ? weight : 0.0;
		retval.membranous = membranousWeight*(1.0 - cartilage);
		double folds = AirwayWallDetail::membranousFolds(vertex.theta, vertex.airwayRadius, parameters); // the smooth radius gives even folds
		retval.displacement = parameters.ringAmplitude*retval.ring + membranousWeight*folds;
	}
	return retval;
}

Vector3D wallColor(const WallDetail& detail, double brightnessNoise, double hueNoise, const AirwayWallDetailParameters& parameters)
{
	double strength = parameters.colorStrength;
	Vector3D color = mix(toVector(parameters.mucosaColor), toVector(parameters.membranousColor), strength*detail.membranous);
	color = mix(color, toVector(parameters.ringColor), strength*detail.ring);
	color *= 1.0 + parameters.colorVariation*std::min(1.5, std::max(-1.5, brightnessNoise));
	double hue = parameters.colorHueVariation*std::min(1.5, std::max(-1.5, hueNoise)); // positive is redder
	color = Vector3D(color[0]*(1.0 + 0.4*hue), color[1]*(1.0 - hue), color[2]*(1.0 - hue));
	return color;
}

/** Strongly smoothed copy of the surface, with the same points */
vtkPolyDataPtr smoothSurface(vtkPolyDataPtr polyData)
{
	vtkSmartPointer<vtkWindowedSincPolyDataFilter> smoother = vtkSmartPointer<vtkWindowedSincPolyDataFilter>::New();
	smoother->SetInputData(polyData);
	smoother->SetNumberOfIterations(40);
	smoother->SetPassBand(0.005);
	smoother->BoundarySmoothingOff();
	smoother->FeatureEdgeSmoothingOff();
	smoother->NonManifoldSmoothingOn();
	smoother->NormalizeCoordinatesOn();
	smoother->Update();
	return smoother->GetOutput();
}

/** Smooth away the corrugations of the segmented airway wall, blended with the original surface by surfaceSmoothing */
typedef std::tuple<int, int, int> RadiusBinKey; ///< segment, s bin, theta bin. By segment, so that the neighbourhood continues through joints
typedef std::map<RadiusBinKey, std::vector<double> > RadiusBins;
const double radiusBinLength = 1.0; //mm
const int numberOfThetaBins = 36;

RadiusBinKey radiusBin(const VertexParameters& vertex)
{
	int thetaBin = int(std::floor((vertex.theta + M_PI)/(2.0*M_PI)*numberOfThetaBins));
	return RadiusBinKey(vertex.segmentId, int(std::floor(vertex.s/radiusBinLength)), (thetaBin + numberOfThetaBins)%numberOfThetaBins);
}

RadiusBins collectRadii(const std::vector<VertexParameters>& vertices)
{
	RadiusBins retval;
	for(size_t i = 0; i < vertices.size(); ++i)
	{
		if(vertices[i].branchId >= 0 && vertices[i].bifurcationWeight > 0)
		{
			retval[radiusBin(vertices[i])].push_back(vertices[i].rLocal);
		}
	}
	return retval;
}

/** Median radius in the neighbourhood of a bin, along and around the branch */
double neighbourhoodMedianRadius(const RadiusBins& bins, RadiusBinKey key, const AirwayWallDetailParameters& parameters)
{
	int sRange = int(std::ceil(parameters.radiusFilterDistance/radiusBinLength));
	int thetaRange = int(std::ceil(parameters.radiusFilterAngle/(2.0*M_PI)*numberOfThetaBins));
	std::vector<double> radii;
	for(int ds = -sRange; ds <= sRange; ++ds)
	{
		for(int dt = -thetaRange; dt <= thetaRange; ++dt)
		{
			int thetaBin = (std::get<2>(key) + dt + numberOfThetaBins)%numberOfThetaBins;
			RadiusBins::const_iterator bin = bins.find(RadiusBinKey(std::get<0>(key), std::get<1>(key) + ds, thetaBin));
			if(bin != bins.end())
			{
				radii.insert(radii.end(), bin->second.begin(), bin->second.end());
			}
		}
	}
	std::nth_element(radii.begin(), radii.begin() + radii.size()/2, radii.end());
	return radii.empty() ? 0.0 : radii[radii.size()/2];
}

/** Limit pits and flaps in the segmented airway wall: deviations from the local median radius are softly limited. Not at bifurcations. */
void filterRadius(vtkPolyDataPtr polyData, const std::vector<VertexParameters>& vertices, const AirwayWallDetailParameters& parameters)
{
	RadiusBins bins = collectRadii(vertices);
	std::map<RadiusBinKey, double> medians;
	vtkPoints* points = polyData->GetPoints();
	for(size_t i = 0; i < vertices.size() && vertices.size() == size_t(polyData->GetNumberOfPoints()); ++i)
	{
		const VertexParameters& vertex = vertices[i];
		RadiusBinKey key = radiusBin(vertex);
		if(vertex.branchId >= 0 && vertex.bifurcationWeight > 0 && bins.count(key))
		{
			if(!medians.count(key))
			{
				medians[key] = neighbourhoodMedianRadius(bins, key, parameters);
			}
			double median = medians[key];
			double tolerance = std::max(parameters.radiusFilterTolerance, parameters.radiusFilterRelativeTolerance*median);
			double deviation = vertex.rLocal - median;
			double limited = tolerance*std::tanh(deviation/tolerance);
			double inward = vertex.bifurcationWeight*(deviation - limited);
			points->SetPoint(i, Vector3D(Vector3D(points->GetPoint(i)) + inward*vertex.inward).data());
		}
	}
	points->Modified();
}

const double shiftBinSize = 1.0; //mm

/** The vector from the centerline to the vertex after it is moved by shift, perpendicular to the centerline */
Vector3D shiftedPerpendicular(const VertexParameters& vertex, Vector3D shift)
{
	Vector3D shiftPerpendicular = shift - dot(shift, vertex.tangent)*vertex.tangent;
	return -vertex.rLocal*vertex.inward + shiftPerpendicular;
}

/** How much the vertex moves towards the centerline. Not just the inward part of the shift: in thin airways, the smoothing also moves
 *  the vertices a lot around the airway, which moves them away from the centerline. */
double inwardShift(const VertexParameters& vertex, Vector3D shift)
{
	return vertex.rLocal - shiftedPerpendicular(vertex, shift).length();
}

int shiftBin(double s)
{
	return int(std::floor(s/shiftBinSize));
}

/** The median of each bin, 0 for empty bins. Reorders the values within each bin. */
std::vector<double> binMedians(std::vector<std::vector<float> >& values)
{
	std::vector<double> retval(values.size(), 0.0);
	for(size_t k = 0; k < values.size(); ++k)
	{
		std::vector<float>& v = values[k];
		if(!v.empty())
		{
			std::nth_element(v.begin(), v.begin() + v.size()/2, v.end());
			retval[k] = v[v.size()/2];
		}
	}
	return retval;
}

/** Inward shift along an airway segment, in bins of shiftBinSize along s */
struct SegmentShifts
{
	int firstBin = 0;
	std::vector<std::vector<float> > values;
	std::vector<double> averages; ///< smoothed along the segment

	void add(int bin, double shift)
	{
		if(values.empty())
		{
			firstBin = bin;
		}
		if(bin < firstBin)
		{
			values.insert(values.begin(), firstBin - bin, std::vector<float>());
			firstBin = bin;
		}
		if(bin - firstBin >= int(values.size()))
		{
			values.resize(bin - firstBin + 1);
		}
		values[bin - firstBin].push_back(float(shift));
	}

	/** The median of each bin, Gaussian averaged along the segment: corrugations average out around the airway, shrinkage does not.
	 *  The median, as near the divisions the bins also have points of the crotch and carina, which the smoothing moves much more. */
	void smooth(double sigma)
	{
		std::vector<double> medians = binMedians(values);
		int range = (sigma > 0) ? int(std::ceil(3.0*sigma/shiftBinSize)) : 0;
		averages.assign(values.size(), 0.0);
		for(int k = 0; k < int(values.size()); ++k)
		{
			double sum = 0;
			double weights = 0;
			for(int l = std::max(0, k - range); l <= std::min(int(values.size()) - 1, k + range); ++l)
			{
				double distance = (l - k)*shiftBinSize;
				double weight = ((sigma > 0) ? std::exp(-0.5*distance*distance/(sigma*sigma)) : 1.0)*values[l].size(); // the medians without sigma
				sum += weight*medians[l];
				weights += weight;
			}
			averages[k] = (weights > 0) ? sum/weights : 0.0;
		}
	}

	/** Linear between the bin centers */
	double average(double s) const
	{
		double retval = 0.0;
		if(!averages.empty())
		{
			double x = s/shiftBinSize - 0.5 - firstBin;
			int k = int(std::floor(x));
			double t = x - k;
			k = std::min(std::max(k, 0), int(averages.size()) - 1);
			int k1 = std::min(k + 1, int(averages.size()) - 1);
			t = std::min(std::max(t, 0.0), 1.0);
			retval = (1.0 - t)*averages[k] + t*averages[k1];
		}
		return retval;
	}
};

/** Counts the vertices of each segment, all and those near the centerline */
void countVertices(const std::vector<VertexParameters>& vertices, std::map<int, int>& nearCenterline, std::map<int, int>& all)
{
	for(size_t i = 0; i < vertices.size(); ++i)
	{
		if(vertices[i].branchId >= 0)
		{
			all[vertices[i].segmentId] += 1;
			if(vertices[i].distanceWeight > 0.5)
			{
				nearCenterline[vertices[i].segmentId] += 1;
			}
		}
	}
}

/** How much the smoothing moves the wall towards the centerline, per airway segment and along it. Only from vertices near the
 *  centerline, where inward is well defined, unless they are less than half of the segment. */
std::map<int, SegmentShifts> collectInwardShifts(const std::vector<Vector3D>& shifts, const std::vector<VertexParameters>& vertices, double sigma)
{
	std::map<int, int> nearCenterline;
	std::map<int, int> all;
	countVertices(vertices, nearCenterline, all);
	std::map<int, SegmentShifts> retval;
	for(size_t i = 0; i < vertices.size(); ++i)
	{
		if(vertices[i].branchId >= 0)
		{
			bool useAll = 2*nearCenterline[vertices[i].segmentId] < all[vertices[i].segmentId];
			if(useAll || vertices[i].distanceWeight > 0.5)
			{
				retval[vertices[i].segmentId].add(shiftBin(vertices[i].s), inwardShift(vertices[i], shifts[i]));
			}
		}
	}
	for(std::map<int, SegmentShifts>::iterator iter = retval.begin(); iter != retval.end(); ++iter)
	{
		iter->second.smooth(sigma);
	}
	return retval;
}

/** Smooth away the corrugations of the segmented airway wall without shrinking the airways, blended with the original surface by surfaceSmoothing.
 *  The shrinkage compensation fades out at bifurcations, where the segments meet, so that it doesn't make steps there. */
void smoothAirwayWall(vtkPolyDataPtr polyData, const std::vector<VertexParameters>& vertices, const AirwayWallDetailParameters& parameters)
{
	vtkPolyDataPtr smoothed = smoothSurface(polyData);
	vtkPoints* points = polyData->GetPoints();
	double weight = std::min(1.0, std::max(0.0, parameters.surfaceSmoothing));
	if(smoothed->GetNumberOfPoints() == polyData->GetNumberOfPoints() && vertices.size() == size_t(polyData->GetNumberOfPoints()))
	{
		std::vector<Vector3D> shifts(vertices.size());
		for(size_t i = 0; i < vertices.size(); ++i)
		{
			shifts[i] = weight*(Vector3D(smoothed->GetPoint(i)) - Vector3D(points->GetPoint(i)));
		}
		std::map<int, SegmentShifts> segmentShifts = collectInwardShifts(shifts, vertices, parameters.shrinkageCompensationDistance);
		for(size_t i = 0; i < vertices.size(); ++i)
		{
			// Faded with the junction weight only, as the distance weight varies from vertex to vertex in thin airways
			double shrinkage = 0;
			std::map<int, SegmentShifts>::const_iterator segment = segmentShifts.find(vertices[i].segmentId);
			if(vertices[i].branchId >= 0 && segment != segmentShifts.end())
			{
				shrinkage = vertices[i].junctionWeight*segment->second.average(vertices[i].s);
			}
			// Along the original direction from the centerline, which is smooth over the wall
			Vector3D position = Vector3D(points->GetPoint(i)) + shifts[i] - shrinkage*vertices[i].inward;
			points->SetPoint(i, position.data());
		}
		points->Modified();
	}
}

typedef std::map<int, double> BranchRadii; ///< branch id -> radius of the airway wall mesh

/** Median distance from the centerline to the airway wall per branch, away from bifurcations */
BranchRadii meshRadii(vtkPolyDataPtr polyData)
{
	BranchRadii retval;
	vtkDataArray* branchIds = polyData->GetPointData()->GetArray(AirwayWallDetail::branchIdArrayName());
	vtkDataArray* rLocal = polyData->GetPointData()->GetArray(AirwayWallDetail::rLocalArrayName());
	vtkDataArray* weight = polyData->GetPointData()->GetArray(AirwayWallDetail::bifurcationWeightArrayName());
	if(branchIds && rLocal && weight)
	{
		std::map<int, std::vector<double> > radii;
		for(vtkIdType i = 0; i < polyData->GetNumberOfPoints(); ++i)
		{
			if(weight->GetTuple1(i) > 0.5)
			{
				radii[int(branchIds->GetTuple1(i))].push_back(rLocal->GetTuple1(i));
			}
		}
		for(std::map<int, std::vector<double> >::iterator it = radii.begin(); it != radii.end(); ++it)
		{
			std::vector<double>& values = it->second;
			std::nth_element(values.begin(), values.begin() + values.size()/2, values.end());
			retval[it->first] = values[values.size()/2];
		}
	}
	return retval;
}

/** The radius of the airway wall mesh around the branch if known, which is larger than the centerline radius in thin airways.
 *  Otherwise the median of the centerline radius, or the generation based radius. */
double branchRadius(BranchPtr branch, int branchId, const BranchRadii& radii)
{
	Eigen::VectorXd radius = branch->getRadius();
	std::vector<double> values;
	for(int i = 0; i < radius.size(); ++i)
	{
		if(radius(i) > 0)
		{
			values.push_back(radius(i));
		}
	}
	double retval = branch->findBranchRadius();
	BranchRadii::const_iterator meshRadius = radii.find(branchId);
	if(meshRadius != radii.end() && meshRadius->second > 0)
	{
		retval = meshRadius->second;
	}
	else if(!values.empty())
	{
		std::nth_element(values.begin(), values.begin() + values.size()/2, values.end());
		retval = values[values.size()/2];
	}
	return retval;
}

/** Direction from the bifurcation to the child centerline a few radii into the child, in d-space */
Vector3D childDirection(BranchPtr child, Vector3D junction_d, double radius, Transform3D dMr)
{
	Eigen::MatrixXd positions = child->getPositions();
	Vector3D retval = Vector3D::Zero();
	double length = 0;
	Vector3D previous = junction_d;
	for(int i = 0; i < positions.cols() && length < 2.5*radius; ++i)
	{
		Vector3D position = dMr.coord(Vector3D(positions.col(i)));
		length += (position - previous).length();
		previous = position;
		retval = position - junction_d;
	}
	return retval;
}

/** The wall between two child airways, in a frame at the bifurcation: h distally along the bisector of the children,
 *  w across the carina towards child A, z along the carina ridge */
struct Carina
{
	std::set<int> branchIds; ///< parent, children and their descendants within two generations: where the carina tip is searched for
	Vector3D junction = Vector3D::Zero();
	Vector3D bisector = Vector3D::Zero();
	Vector3D across = Vector3D::Zero();
	Vector3D ridge = Vector3D::Zero();
	double slopeA = 0; ///< w of the axis of child A is h*slopeA
	double slopeB = 0; ///< w of the axis of child B is -h*slopeB
	double radius = 0; ///< of the thinner child
	double parentRadius = 0;
};

void addBranchIds(BranchPtr branch, const std::vector<BranchPtr>& branches, int generations, std::set<int>& ids)
{
	ids.insert(int(std::find(branches.begin(), branches.end(), branch) - branches.begin()));
	branchVector children = branch->getChildBranches();
	for(size_t i = 0; i < children.size() && generations > 0; ++i)
	{
		addBranchIds(children[i], branches, generations - 1, ids);
	}
}

const double maxCarinaSlope = 2.5; ///< children more than 2*atan(2.5) = 136 degrees apart have no carina to sharpen

/** The carina between two child airways leaving the junction in the given directions. Returns false if they are too far apart. */
bool createCarina(Vector3D junction, Vector3D directionA, Vector3D directionB, double radius, Carina& carina)
{
	carina.junction = junction;
	carina.across = (directionA - directionB).normal();
	carina.ridge = cross(directionA, directionB).normal();
	carina.bisector = cross(carina.across, carina.ridge);
	if(dot(carina.bisector, directionA + directionB) < 0)
	{
		carina.bisector = -carina.bisector;
	}
	carina.slopeA = dot(directionA, carina.across)/dot(directionA, carina.bisector);
	carina.slopeB = -dot(directionB, carina.across)/dot(directionB, carina.bisector);
	carina.radius = radius;
	return carina.slopeA > 0 && carina.slopeB > 0 && carina.slopeA < maxCarinaSlope && carina.slopeB < maxCarinaSlope && carina.radius > 0;
}

/** A child airway between the two child airways of the carina, in about the same plane, so that they have no common carina */
bool isBetween(const Carina& carina, Vector3D direction)
{
	double h = dot(direction, carina.bisector);
	double w = dot(direction, carina.across);
	return std::abs(dot(direction, carina.ridge)) < 0.5 && h > 0 && w < h*carina.slopeA && w > -h*carina.slopeB;
}

/** Directions from the junction, unit length, or zero if unknown, and radii of the child airways */
void findChildDirections(const branchVector& children, const std::vector<BranchPtr>& branches, Vector3D junction, Transform3D dMr, const BranchRadii& radii,
						 std::vector<Vector3D>& directions, std::vector<double>& childRadii)
{
	for(size_t c = 0; c < children.size(); ++c)
	{
		int id = int(std::find(branches.begin(), branches.end(), children[c]) - branches.begin());
		childRadii.push_back(branchRadius(children[c], id, radii));
		Vector3D direction = childDirection(children[c], junction, childRadii.back(), dMr);
		directions.push_back((direction.length() > 1e-6) ? direction.normal() : Vector3D(Vector3D::Zero()));
	}
}

/** The carina between children a and b, unless their directions are unknown or parallel, or another child lies between them */
bool createCarinaBetweenChildren(Vector3D junction, const std::vector<Vector3D>& directions, const std::vector<double>& childRadii, size_t a, size_t b, Carina& carina)
{
	bool valid = directions[a].length() > 0.5 && directions[b].length() > 0.5 && cross(directions[a], directions[b]).length() > 0.1
			&& createCarina(junction, directions[a], directions[b], std::min(childRadii[a], childRadii[b]), carina);
	for(size_t c = 0; c < directions.size() && valid; ++c)
	{
		valid = (c == a) || (c == b) || directions[c].length() < 0.5 || !isBetween(carina, directions[c]);
	}
	return valid;
}

/** The parent, its children and their descendants within two generations */
std::set<int> carinaBranchIds(size_t parent, const branchVector& children, const std::vector<BranchPtr>& branches)
{
	std::set<int> retval;
	retval.insert(int(parent));
	for(size_t c = 0; c < children.size(); ++c)
	{
		addBranchIds(children[c], branches, 2, retval);
	}
	return retval;
}

/** The carinas between the children of branch i, which end at junction */
void addCarinasOfBranch(const std::vector<BranchPtr>& branches, size_t i, const branchVector& children, Vector3D junction, Transform3D dMr,
						const BranchRadii& radii, std::vector<Carina>& carinas)
{
	std::vector<Vector3D> directions;
	std::vector<double> childRadii;
	findChildDirections(children, branches, junction, dMr, radii, directions, childRadii);
	std::set<int> branchIds = carinaBranchIds(i, children, branches);
	for(size_t a = 0; a < children.size(); ++a)
	{
		for(size_t b = a + 1; b < children.size(); ++b)
		{
			Carina carina;
			if(createCarinaBetweenChildren(junction, directions, childRadii, a, b, carina))
			{
				carina.parentRadius = branchRadius(branches[i], int(i), radii);
				carina.branchIds = branchIds;
				carinas.push_back(carina);
			}
		}
	}
}

/** A carina between each pair of neighbouring child airways, also where an airway divides into more than two */
std::vector<Carina> findCarinas(BranchListPtr branches_r, Transform3D dMr, const BranchRadii& radii)
{
	std::vector<Carina> retval;
	std::vector<BranchPtr> branches = branches_r ? branches_r->getBranches() : std::vector<BranchPtr>();
	for(size_t i = 0; i < branches.size(); ++i)
	{
		branchVector children = branches[i]->getChildBranches();
		Eigen::MatrixXd positions = branches[i]->getPositions();
		if(children.size() >= 2 && positions.cols() != 0)
		{
			Vector3D junction = dMr.coord(Vector3D(positions.col(positions.cols() - 1)));
			addCarinasOfBranch(branches, i, children, junction, dMr, radii, retval);
		}
	}
	return retval;
}

const double maxCarinaWidth = 2.0; ///< in child airway radii

/** [0-1] position across the carina: 0 in the middle, 1 at the axis of a child or at maxCarinaWidth child radii from the middle.
 *  -1 if further out. */
double acrossCarina(const Carina& carina, double h, double w)
{
	double retval = -1;
	double widthA = std::min(h*carina.slopeA, maxCarinaWidth*carina.radius);
	double widthB = std::min(h*carina.slopeB, maxCarinaWidth*carina.radius);
	if(h > 0 && w < widthA && w > -widthB)
	{
		retval = (w >= 0) ? w/widthA : -w/widthB;
	}
	return retval;
}

/** Finds the mesh points near each carina, so that each carina only visits its own neighbourhood instead of all points */
class CarinaPointSearch
{
public:
	CarinaPointSearch(vtkPoints* points, vtkDataArray* branchIds) : mPoints(points), mLocator(vtkSmartPointer<vtkStaticPointLocator>::New())
	{
		vtkPolyDataPtr polyData = vtkPolyDataPtr::New();
		polyData->SetPoints(points);
		mLocator->SetDataSet(polyData);
		mLocator->BuildLocator();
		for(vtkIdType i = 0; i < points->GetNumberOfPoints() && branchIds; ++i)
		{
			mPointsOfBranch[int(branchIds->GetTuple1(i))].push_back(i);
		}
		mHasBranchIds = branchIds != nullptr;
	}
	/** The points of the carina's branches, or all points if the branches are unknown */
	std::vector<vtkIdType> pointsOfBranches(const Carina& carina) const
	{
		std::vector<vtkIdType> retval;
		if(mHasBranchIds)
		{
			for(int id : carina.branchIds)
			{
				std::map<int, std::vector<vtkIdType> >::const_iterator found = mPointsOfBranch.find(id);
				if(found != mPointsOfBranch.end())
				{
					retval.insert(retval.end(), found->second.begin(), found->second.end());
				}
			}
		}
		else
		{
			for(vtkIdType i = 0; i < mPoints->GetNumberOfPoints(); ++i)
			{
				retval.push_back(i);
			}
		}
		return retval;
	}
	/** All points within the radius of the center */
	std::vector<vtkIdType> pointsWithin(Vector3D center, double radius) const
	{
		vtkSmartPointer<vtkIdList> ids = vtkSmartPointer<vtkIdList>::New();
		mLocator->FindPointsWithinRadius(radius, center.data(), ids);
		std::vector<vtkIdType> retval(ids->GetNumberOfIds());
		for(vtkIdType k = 0; k < ids->GetNumberOfIds(); ++k)
		{
			retval[k] = ids->GetId(k);
		}
		return retval;
	}
	vtkPoints* points() const { return mPoints; }
private:
	vtkPoints* mPoints;
	vtkSmartPointer<vtkStaticPointLocator> mLocator;
	std::map<int, std::vector<vtkIdType> > mPointsOfBranch;
	bool mHasBranchIds = false;
};

const double maxCarinaTipDistance = 4.0; ///< in units of the child radius distally from the junction. Farther away, it is not this carina.

/** The most proximal point of the carina, along the bisector, among the points of the carina's branches. Returns false if not found,
 *  as when the segmentation lacks the proximal part of a child, so that the nearest point on the bisector is far distally. */
bool findCarinaTip(const Carina& carina, const CarinaPointSearch& search, double& tip)
{
	bool retval = false;
	double tipWidth = std::max(0.4, 0.2*carina.radius);
	double maxTip = maxCarinaTipDistance*carina.radius;
	for(vtkIdType i : search.pointsOfBranches(carina))
	{
		Vector3D v = Vector3D(search.points()->GetPoint(i)) - carina.junction;
		double h = dot(v, carina.bisector);
		double w = dot(v, carina.across);
		double z = dot(v, carina.ridge);
		if(acrossCarina(carina, h, w) >= 0 && std::abs(w) < tipWidth && std::abs(z) < 0.3*carina.radius && h < maxTip && (!retval || h < tip))
		{
			tip = h;
			retval = true;
		}
	}
	return retval;
}

/** Displacements of points that the carinas move, blended where the carinas overlap */
struct CarinaDisplacements
{
	std::vector<Vector3D> weightedSum;
	std::vector<double> weightSum;
	explicit CarinaDisplacements(vtkIdType numberOfPoints) : weightedSum(numberOfPoints, Vector3D::Zero()), weightSum(numberOfPoints, 0.0) {}
	/** Weighted by the length of the displacement: where several carinas move a point, the result is between theirs, not their sum,
	 *  which could fold the wall */
	void add(vtkIdType i, Vector3D displacement)
	{
		double weight = displacement.norm();
		weightedSum[i] += weight*displacement;
		weightSum[i] += weight;
	}
	void apply(vtkPoints* points) const
	{
		for(vtkIdType i = 0; i < points->GetNumberOfPoints(); ++i)
		{
			if(weightSum[i] > 0)
			{
				points->SetPoint(i, Vector3D(Vector3D(points->GetPoint(i)) + weightedSum[i]/weightSum[i]).data());
			}
		}
		points->Modified();
	}
};

/** Where and how much a carina is sharpened, along the bisector from the junction */
struct CarinaSharpening
{
	double tip = 0;
	double compression = 0;
	double distance = 0; ///< the sharpening fades out within this distance distally from the tip
	double fadeInStart = 0;
	double fadeInEnd = 0;
};

CarinaSharpening carinaSharpening(const Carina& carina, double tip, const AirwayWallDetailParameters& parameters)
{
	CarinaSharpening retval;
	retval.tip = tip;
	retval.compression = std::min(0.95, std::max(0.0, parameters.carinaSharpening));
	retval.distance = parameters.carinaSharpeningDistance*carina.radius;
	// Fade in from the bifurcation, where the child axes meet and the wall between them is infinitely thin
	retval.fadeInStart = std::max(0.0, tip - 2.0*carina.radius);
	retval.fadeInEnd = std::max(0.5*tip, tip - carina.radius);
	return retval;
}

/** The displacement of the point at v from the junction. Returns false if the point doesn't move. */
bool sharpeningDisplacement(const Carina& carina, const CarinaSharpening& sharpening, Vector3D v, const AirwayWallDetailParameters& parameters, Vector3D& displacement)
{
	bool retval = false;
	double h = dot(v, carina.bisector);
	double w = dot(v, carina.across);
	double z = dot(v, carina.ridge);
	double t = acrossCarina(carina, h, w);
	if(t >= 0)
	{
		double tip = sharpening.tip;
		double zFade = 1.0 - smoothstep(1.5*carina.parentRadius, 2.0*carina.parentRadius, std::abs(z));
		double fadeIn = smoothstep(sharpening.fadeInStart, sharpening.fadeInEnd, h);
		double fade = fadeIn*(1.0 - smoothstep(tip + 0.5*sharpening.distance, tip + sharpening.distance, h))*zFade;
		double extension = fadeIn*(1.0 - smoothstep(tip, tip + carina.radius, h))*zFade; // gentle along h, so the wall is not squeezed into stripes
		double dw = -sharpening.compression*fade*(1.0 - t*t)*(1.0 - t*t)*w; // keeps the order of the points across the carina, as compression < 1
		double dh = -parameters.carinaExtension*carina.radius*extension*(1.0 - t)*(1.0 - t);
		retval = dw != 0 || dh != 0;
		displacement = dw*carina.across + dh*carina.bisector;
	}
	return retval;
}

/** Compress the wall between the child airways towards the middle, most at the tip, and extend the tip proximally.
 *  A smooth deformation of space without folds, also of nearby walls of other airways, so that walls never cross. */
void sharpenCarina(const Carina& carina, const CarinaPointSearch& search, const AirwayWallDetailParameters& parameters, CarinaDisplacements& displacements)
{
	double tip = 0;
	if(findCarinaTip(carina, search, tip))
	{
		CarinaSharpening sharpening = carinaSharpening(carina, tip, parameters);
		// Points that move are within the sphere around fadeInStart < h < hMax, |w| < maxCarinaWidth*radius and |z| < 2*parentRadius
		double hMax = tip + std::max(sharpening.distance, carina.radius);
		double halfH = 0.5*(hMax - sharpening.fadeInStart);
		double searchRadius = std::sqrt(halfH*halfH + std::pow(maxCarinaWidth*carina.radius, 2) + std::pow(2.0*carina.parentRadius, 2));
		for(vtkIdType i : search.pointsWithin(carina.junction + (sharpening.fadeInStart + halfH)*carina.bisector, searchRadius))
		{
			Vector3D displacement = Vector3D::Zero();
			if(sharpeningDisplacement(carina, sharpening, Vector3D(search.points()->GetPoint(i)) - carina.junction, parameters, displacement))
			{
				displacements.add(i, displacement);
			}
		}
	}
}

/** [0-1] on the carina ridge, falling off fast across it and distally from the tip. The highest value of all carinas is kept. */
void highlightCarina(const Carina& carina, const CarinaPointSearch& search, const AirwayWallDetailParameters& parameters, std::vector<double>& highlight)
{
	double tip = 0;
	if(findCarinaTip(carina, search, tip))
	{
		double width = std::max(parameters.carinaHighlightWidth*carina.radius, parameters.carinaHighlightMinimumWidth);
		double length = std::max(parameters.carinaHighlightLength*carina.radius, 2.0*width);
		// The ridge runs across the parent airway between the two child airways, and curves proximally from the tip towards
		// the outer wall, which it meets about one child radius from the middle.
		double ridgeHalfLength = parameters.carinaHighlightRidgeLength*carina.radius;
		double hMin = 0.25*tip;
		double hMax = tip + length;
		Vector3D center = carina.junction + 0.5*(hMin + hMax)*carina.bisector;
		double searchRadius = std::sqrt(std::pow(0.5*(hMax - hMin), 2) + width*width + ridgeHalfLength*ridgeHalfLength);
		for(vtkIdType i : search.pointsWithin(center, searchRadius))
		{
			Vector3D v = Vector3D(search.points()->GetPoint(i)) - carina.junction;
			double h = dot(v, carina.bisector);
			double w = dot(v, carina.across);
			double z = dot(v, carina.ridge);
			// Gradual fades, so that the pale ridge blends into the redder wall
			double across = 1.0 - smoothstep(0.15*width, width, std::abs(w));
			double along = smoothstep(hMin, 2.0*hMin, h)*(1.0 - smoothstep(tip + 0.2*length, hMax, h));
			double ends = 1.0 - smoothstep(0.65*ridgeHalfLength, ridgeHalfLength, std::abs(z)); // before the outer wall
			highlight[i] = std::max(highlight[i], across*along*ends);
		}
	}
}

CarinaDisplacements findCarinaDisplacements(const std::vector<Carina>& carinas, vtkPoints* points, vtkDataArray* branchIds, const AirwayWallDetailParameters& parameters)
{
	CarinaDisplacements retval(points->GetNumberOfPoints());
	if(!carinas.empty())
	{
		CarinaPointSearch search(points, branchIds);
		for(size_t i = 0; i < carinas.size(); ++i)
		{
			sharpenCarina(carinas[i], search, parameters, retval);
		}
	}
	return retval;
}

/** Start of the neighbours of each point, and their end at the last, counting each edge once from each of its triangles */
std::vector<int> neighbourOffsets(vtkCellArray* polys, vtkIdType numberOfPoints)
{
	std::vector<int> retval(numberOfPoints + 1, 0);
	vtkSmartPointer<vtkIdList> cell = vtkSmartPointer<vtkIdList>::New();
	polys->InitTraversal();
	while(polys->GetNextCell(cell))
	{
		for(vtkIdType j = 0; j < cell->GetNumberOfIds(); ++j)
		{
			retval[cell->GetId(j) + 1] += 2;
		}
	}
	for(vtkIdType i = 0; i < numberOfPoints; ++i)
	{
		retval[i + 1] += retval[i];
	}
	return retval;
}

/** The neighbours of each point from offsets, with duplicates */
std::vector<int> listNeighbours(vtkCellArray* polys, const std::vector<int>& offsets)
{
	std::vector<int> retval(offsets.back());
	std::vector<int> filled(offsets.begin(), offsets.end() - 1);
	vtkSmartPointer<vtkIdList> cell = vtkSmartPointer<vtkIdList>::New();
	polys->InitTraversal();
	while(polys->GetNextCell(cell))
	{
		vtkIdType n = cell->GetNumberOfIds();
		for(vtkIdType j = 0; j < n; ++j)
		{
			vtkIdType a = cell->GetId(j);
			retval[filled[a]++] = int(cell->GetId((j + 1) % n));
			retval[filled[a]++] = int(cell->GetId((j + n - 1) % n));
		}
	}
	return retval;
}

/** Sorts the neighbours of each point and removes the duplicates, compacting ids and updating offsets */
void removeDuplicateNeighbours(std::vector<int>& offsets, std::vector<int>& ids)
{
	size_t numberOfPoints = offsets.size() - 1;
	int out = 0;
	for(size_t i = 0; i < numberOfPoints; ++i)
	{
		std::vector<int>::iterator first = ids.begin() + offsets[i];
		std::vector<int>::iterator last = ids.begin() + offsets[i + 1];
		std::sort(first, last);
		last = std::unique(first, last);
		offsets[i] = out;
		for(std::vector<int>::iterator iter = first; iter != last; ++iter)
		{
			ids[out++] = *iter;
		}
	}
	offsets[numberOfPoints] = out;
	ids.resize(out);
	ids.shrink_to_fit();
}

/** The neighbours of each point along the edges of the triangles, in one array (compressed sparse rows) to keep the memory low */
class PointNeighbours
{
public:
	struct Range
	{
		const int* first;
		const int* last;
		const int* begin() const { return first; }
		const int* end() const { return last; }
		size_t size() const { return last - first; }
		bool empty() const { return first == last; }
	};
	explicit PointNeighbours(vtkPolyDataPtr polyData)
	{
		vtkIdType numberOfPoints = polyData->GetNumberOfPoints();
		vtkCellArray* polys = polyData->GetPolys();
		mOffsets = neighbourOffsets(polys, numberOfPoints);
		mIds = listNeighbours(polys, mOffsets);
		removeDuplicateNeighbours(mOffsets, mIds);
	}
	Range operator[](size_t i) const { return Range{mIds.data() + mOffsets[i], mIds.data() + mOffsets[i + 1]}; }
	size_t size() const { return mOffsets.size() - 1; }
private:
	std::vector<int> mOffsets;
	std::vector<int> mIds;
};

/** [0-1] smoothing weight: 1 where the carinas move the wall, fading out over a few rings of neighbours around it */
std::vector<double> findSmoothingWeights(const CarinaDisplacements& displacements, const PointNeighbours& neighbours)
{
	const int growRings = 3;
	const double movedLimit = 0.01;
	std::vector<double> retval(neighbours.size(), 0.0);
	for(size_t i = 0; i < retval.size(); ++i)
	{
		if(displacements.weightSum[i] > 0 && (displacements.weightedSum[i]/displacements.weightSum[i]).norm() > movedLimit)
		{
			retval[i] = 1.0;
		}
	}
	for(int ring = 0; ring < growRings; ++ring)
	{
		std::vector<double> grown = retval;
		for(size_t i = 0; i < retval.size(); ++i)
		{
			double sum = 0;
			for(int j : neighbours[i])
			{
				sum += retval[j];
			}
			if(!neighbours[i].empty())
			{
				grown[i] = std::max(retval[i], sum/double(neighbours[i].size()));
			}
		}
		retval = grown;
	}
	return retval;
}

/** The points with weight > 0 and neighbours */
std::vector<vtkIdType> pointsToSmooth(const PointNeighbours& neighbours, const std::vector<double>& weight)
{
	std::vector<vtkIdType> retval;
	for(size_t i = 0; i < weight.size(); ++i)
	{
		if(weight[i] > 0 && !neighbours[i].empty())
		{
			retval.push_back(vtkIdType(i));
		}
	}
	return retval;
}

/** Taubin smoothing, which does not shrink, of the points with weight > 0 */
void taubinSmooth(vtkPoints* points, const PointNeighbours& neighbours, const std::vector<double>& weight)
{
	const int iterations = 30;
	const double lambda = 0.5;
	const double mu = -0.53;
	std::vector<vtkIdType> active = pointsToSmooth(neighbours, weight);
	std::vector<Vector3D> smoothed(active.size());
	for(int iteration = 0; iteration < 2*iterations && !active.empty(); ++iteration)
	{
		double factor = (iteration % 2 == 0) ? lambda : mu;
		for(size_t k = 0; k < active.size(); ++k)
		{
			vtkIdType i = active[k];
			Vector3D mean = Vector3D::Zero();
			for(int j : neighbours[i])
			{
				mean += Vector3D(points->GetPoint(j));
			}
			mean /= double(neighbours[i].size());
			Vector3D position(points->GetPoint(i));
			smoothed[k] = position + factor*weight[i]*(mean - position);
		}
		for(size_t k = 0; k < active.size(); ++k)
		{
			points->SetPoint(active[k], smoothed[k].data());
		}
	}
	points->Modified();
}

/** The thin carinas of small airways are often jagged in the segmented mesh. Sharpening steepens the jags into spikes along the ridge,
 *  so the wall is smoothed where the carinas will be sharpened, and a few rings around it. */
void smoothAroundCarinas(vtkPolyDataPtr polyData, const CarinaDisplacements& displacements)
{
	if(std::any_of(displacements.weightSum.begin(), displacements.weightSum.end(), [](double w) { return w > 0; }))
	{
		PointNeighbours neighbours(polyData);
		taubinSmooth(polyData->GetPoints(), neighbours, findSmoothingWeights(displacements, neighbours));
	}
}

void applyDetail(vtkPolyDataPtr polyData, const std::vector<VertexParameters>& vertices, BranchListPtr branches_r, const AirwayWallDetailParameters& parameters)
{
	std::vector<std::vector<AirwayRing> > rings = createRingsForBranches(branches_r, parameters);
	ColorNoise noise(parameters.seed, parameters.colorVariationScale);
	ColorNoise hueNoise(parameters.seed + 1, parameters.colorVariationScale);
	vtkSmartPointer<vtkUnsignedCharArray> colors = vtkSmartPointer<vtkUnsignedCharArray>::New();
	colors->SetName(AirwayWallDetail::colorArrayName());
	colors->SetNumberOfComponents(3);
	colors->SetNumberOfTuples(polyData->GetNumberOfPoints());
	vtkPoints* points = polyData->GetPoints();
	for(vtkIdType i = 0; i < polyData->GetNumberOfPoints(); ++i)
	{
		Vector3D position(points->GetPoint(i));
		WallDetail detail = computeWallDetail(vertices[i], rings, parameters);
		Vector3D color = (parameters.debugColoring == awdcNONE) ? wallColor(detail, noise.value(position), hueNoise.value(position), parameters) : debugColor(vertices[i], parameters.debugColoring);
		for(int c = 0; c < 3; ++c)
		{
			colors->SetValue(3*i + c, static_cast<unsigned char>(std::min(255.0, std::max(0.0, std::round(color[c])))));
		}
		points->SetPoint(i, Vector3D(position + detail.displacement*vertices[i].inward).data());
	}
	points->Modified();
	polyData->GetPointData()->SetScalars(colors);
}

/** Merge the points that the normals of the airway wall mesh were split into at sharp edges. Split points would not be smoothed together. */
vtkPolyDataPtr mergeDuplicatePoints(vtkPolyDataPtr polyData)
{
	vtkSmartPointer<vtkCleanPolyData> cleaner = vtkSmartPointer<vtkCleanPolyData>::New();
	cleaner->SetInputData(polyData);
	cleaner->PointMergingOn();
	cleaner->SetTolerance(0.0);
	cleaner->ConvertPolysToLinesOff(); // a triangle collapsed by the merge is removed, not left as a stray line
	cleaner->ConvertLinesToPointsOff();
	// The smoothing near the carinas walks the triangles: also for meshes with strips or polygons
	vtkSmartPointer<vtkTriangleFilter> triangles = vtkSmartPointer<vtkTriangleFilter>::New();
	triangles->SetInputConnection(cleaner->GetOutputPort());
	triangles->Update();
	vtkPolyDataPtr retval = vtkPolyDataPtr::New();
	retval->DeepCopy(triangles->GetOutput());
	return retval;
}

/** Normals pointing out of the airways, as the virtual bronchoscopy shading expects. Not split, for smooth shading.
 *  AutoOrientNormals assumes a closed surface, as the segmented airway walls are. */
vtkPolyDataPtr computeNormals(vtkPolyDataPtr polyData)
{
	vtkSmartPointer<vtkPolyDataNormals> normals = vtkSmartPointer<vtkPolyDataNormals>::New();
	normals->SetInputData(polyData);
	normals->SetComputeCellNormals(true);
	normals->SplittingOff();
	normals->AutoOrientNormalsOn();
	normals->Update();
	vtkPolyDataPtr retval = vtkPolyDataPtr::New();
	retval->DeepCopy(normals->GetOutput());
	return retval;
}

/** Runs the steps that add the detail to polyData, which the last step replaces, until cancelled */
void addDetail(vtkPolyDataPtr& polyData, Transform3D rMd, BranchListPtr branches_r, const AirwayWallDetailParameters& parameters, std::function<bool()> cancelled)
{
	std::vector<VertexParameters> vertices;
	std::vector<std::function<void()> > steps = {
		[&]() { vertices = parametrize(polyData, rMd, branches_r, parameters); addParameterArrays(polyData, vertices); },
		[&]() { filterRadius(polyData, vertices, parameters); },
		[&]() { smoothAirwayWall(polyData, vertices, parameters); },
		[&]() { AirwayWallDetail::sharpenCarinas(polyData, rMd, branches_r, parameters); },
		[&]() { AirwayWallDetail::addCarinaHighlight(polyData, rMd, branches_r, parameters); },
		[&]() { applyDetail(polyData, vertices, branches_r, parameters); },
		[&]() { polyData = computeNormals(polyData); }
	};
	for(size_t i = 0; i < steps.size() && !cancelled(); ++i)
	{
		steps[i]();
	}
}
} // namespace

vtkPolyDataPtr AirwayWallDetail::createDetailedMesh(vtkPolyDataPtr airwayWalls_d, Transform3D rMd, BranchListPtr branches_r, const AirwayWallDetailParameters& parameters,
												  std::function<bool()> isCancelled)
{
	std::function<bool()> cancelled = [&]() { return isCancelled && isCancelled(); };
	vtkPolyDataPtr retval = vtkPolyDataPtr::New();
	if(airwayWalls_d)
	{
		retval->DeepCopy(airwayWalls_d);
		retval->GetCellData()->Initialize(); // remove the cell colors and normals of the input
		retval = mergeDuplicatePoints(retval);
		bool empty = retval->GetNumberOfPoints() == 0 || !retval->GetPoints();
		if(!empty)
		{
			addDetail(retval, rMd, branches_r, parameters, cancelled);
		}
		if(empty || cancelled())
		{
			retval = vtkPolyDataPtr::New(); // without a version, as it is not a detailed mesh
		}
		else
		{
			vtkSmartPointer<vtkIntArray> version = createArray<vtkIntArray>(versionArrayName(), 1);
			version->SetValue(0, currentVersion());
			retval->GetFieldData()->AddArray(version);
		}
	}
	return retval;
}

/// Increase when the detailed mesh changes, so that meshes already stored in patients are recreated
int AirwayWallDetail::currentVersion()
{
	return 27;
}

/// The version that created the detailed mesh, or 0 if unknown
int AirwayWallDetail::getVersion(vtkPolyDataPtr detailedMesh)
{
	vtkDataArray* version = detailedMesh ? detailedMesh->GetFieldData()->GetArray(versionArrayName()) : nullptr;
	return (version && version->GetNumberOfTuples() > 0) ? int(version->GetTuple1(0)) : 0;
}

/** CT blurs the thin carinas into broad humps. Make them sharp ridges as seen in bronchoscopy, at bifurcations into two or more airways. */
void AirwayWallDetail::sharpenCarinas(vtkPolyDataPtr airwayWalls_d, Transform3D rMd, BranchListPtr branches_r, const AirwayWallDetailParameters& parameters)
{
	if(airwayWalls_d && airwayWalls_d->GetPoints() && parameters.carinaSharpening > 0)
	{
		std::vector<Carina> carinas = findCarinas(branches_r, rMd.inverse(), meshRadii(airwayWalls_d));
		vtkDataArray* branchIds = airwayWalls_d->GetPointData()->GetArray(branchIdArrayName());
		// Twice: the displacements show where to smooth, and are found again on the smoothed wall, whose carina tips have moved
		smoothAroundCarinas(airwayWalls_d, findCarinaDisplacements(carinas, airwayWalls_d->GetPoints(), branchIds, parameters));
		findCarinaDisplacements(carinas, airwayWalls_d->GetPoints(), branchIds, parameters).apply(airwayWalls_d->GetPoints());
	}
}

/** The carinaHighlight array, on the final wall, after the carinas are sharpened */
void AirwayWallDetail::addCarinaHighlight(vtkPolyDataPtr airwayWalls_d, Transform3D rMd, BranchListPtr branches_r, const AirwayWallDetailParameters& parameters)
{
	if(airwayWalls_d && airwayWalls_d->GetPoints())
	{
		vtkIdType size = airwayWalls_d->GetNumberOfPoints();
		std::vector<double> highlight(size, 0.0);
		std::vector<Carina> carinas = findCarinas(branches_r, rMd.inverse(), meshRadii(airwayWalls_d));
		if(!carinas.empty())
		{
			CarinaPointSearch search(airwayWalls_d->GetPoints(), airwayWalls_d->GetPointData()->GetArray(branchIdArrayName()));
			for(const Carina& carina : carinas)
			{
				highlightCarina(carina, search, parameters, highlight);
			}
		}
		vtkSmartPointer<vtkFloatArray> array = createArray<vtkFloatArray>(carinaHighlightArrayName(), size);
		for(vtkIdType i = 0; i < size; ++i)
		{
			array->SetValue(i, float(highlight[i]));
		}
		airwayWalls_d->GetPointData()->AddArray(array);
	}
}

void AirwayWallDetail::addParametrization(vtkPolyDataPtr airwayWalls_d, Transform3D rMd, BranchListPtr branches_r, const AirwayWallDetailParameters& parameters)
{
	addParameterArrays(airwayWalls_d, parametrize(airwayWalls_d, rMd, branches_r, parameters));
}

/** Cartilage detail fades with generation: full in trachea and main bronchi, none from generation 6 */
double AirwayWallDetail::generationWeight(int generation)
{
	const double weights[] = {0.0, 1.0, 1.0, 0.75, 0.5, 0.25};
	return (generation >= 1 && generation <= 5) ? weights[generation] : 0.0;
}

/** The posterior membranous wall, with its color and longitudinal folds, is in the trachea and main bronchi only */
bool AirwayWallDetail::hasMembranousWall(int generation)
{
	return generation == 1 || generation == 2;
}

/** 0 in the posterior membranous sector around theta = 0, 1 where there is cartilage, with a soft edge */
double AirwayWallDetail::cartilageMask(double theta, const AirwayWallDetailParameters& parameters)
{
	double halfAngle = parameters.membranousAngle/2.0;
	double halfEdge = parameters.membranousEdge/2.0;
	return smoothstep(halfAngle - halfEdge, halfAngle + halfEdge, std::abs(wrapAngle(theta)));
}

/** 0 at a bifurcation, rising to 1 within bifurcationDistance airway radii from it */
double AirwayWallDetail::bifurcationWeight(double s, double branchLength, double radius, bool hasParent, bool hasChildren, const AirwayWallDetailParameters& parameters)
{
	double fadeDistance = parameters.bifurcationDistance*radius;
	double retval = 1.0;
	if(hasParent)
	{
		retval = std::min(retval, smoothstep(0.0, fadeDistance, s));
	}
	if(hasChildren)
	{
		retval = std::min(retval, smoothstep(0.0, fadeDistance, branchLength - s));
	}
	return retval;
}

std::vector<AirwayRing> AirwayWallDetail::createRings(double branchLength, int generation, unsigned int seed, const AirwayWallDetailParameters& parameters)
{
	std::vector<AirwayRing> retval;
	std::mt19937 rng(seed);
	double breakProbability = (generation <= 2) ? parameters.ringBreakProbability : parameters.ringBreakProbabilityLobar;
	double s = parameters.ringPitch*uniform(rng) - parameters.ringPitch;
	while(s < branchLength && parameters.ringPitch > 0)
	{
		AirwayRing ring;
		ring.center = s;
		ring.width = parameters.ringWidth*(1.0 + parameters.ringWidthVariation*(2.0*uniform(rng) - 1.0));
		ring.tilt = parameters.ringTilt*uniform(rng);
		ring.tiltPhase = 2.0*M_PI*uniform(rng);
		ring.hasBreak = uniform(rng) < breakProbability;
		ring.breakTheta = 2.0*M_PI*uniform(rng) - M_PI;
		ring.breakHalfWidth = 0.15 + 0.35*uniform(rng);
		retval.push_back(ring);
		s += parameters.ringPitch*(1.0 + parameters.ringPitchVariation*(2.0*uniform(rng) - 1.0));
	}
	return retval;
}

/** [0-1] raised-cosine ring ridges along s, with tilt and breaks varying around the circumference */
double AirwayWallDetail::ringProfile(double s, double theta, const std::vector<AirwayRing>& rings)
{
	double retval = 0;
	for(size_t i = 0; i < rings.size(); ++i)
	{
		const AirwayRing& ring = rings[i];
		double distance = std::abs(s - ring.center - ring.tilt*std::cos(theta - ring.tiltPhase));
		if(distance < ring.width/2.0)
		{
			double value = 0.5*(1.0 + std::cos(2.0*M_PI*distance/ring.width));
			if(ring.hasBreak)
			{
				value *= smoothstep(0.6*ring.breakHalfWidth, ring.breakHalfWidth, std::abs(wrapAngle(theta - ring.breakTheta)));
			}
			retval = std::max(retval, value);
		}
	}
	return retval;
}

/** Faint longitudinal folds (inward displacement) on the posterior membranous wall */
double AirwayWallDetail::membranousFolds(double theta, double rLocal, const AirwayWallDetailParameters& parameters)
{
	double membranous = 1.0 - cartilageMask(theta, parameters);
	double arcLength = wrapAngle(theta)*rLocal;
	double retval = 0;
	if(parameters.foldSpacing > 0)
	{
		retval = membranous*parameters.foldAmplitude*0.5*(1.0 + std::cos(2.0*M_PI*arcLength/parameters.foldSpacing));
	}
	return retval;
}

/** Angle in [-pi, pi] */
double AirwayWallDetail::wrapAngle(double angle)
{
	return std::atan2(std::sin(angle), std::cos(angle));
}

const char* AirwayWallDetail::branchIdArrayName() { return "branchId"; }
const char* AirwayWallDetail::generationArrayName() { return "generation"; }
const char* AirwayWallDetail::sArrayName() { return "s"; }
const char* AirwayWallDetail::thetaArrayName() { return "theta"; }
const char* AirwayWallDetail::rLocalArrayName() { return "rLocal"; }
const char* AirwayWallDetail::bifurcationWeightArrayName() { return "bifurcationWeight"; }
const char* AirwayWallDetail::carinaHighlightArrayName() { return "carinaHighlight"; } // also used by AirwayMucosaShader
const char* AirwayWallDetail::colorArrayName() { return "Colors"; }
const char* AirwayWallDetail::versionArrayName() { return "AirwayWallDetailVersion"; }

} // namespace cx
