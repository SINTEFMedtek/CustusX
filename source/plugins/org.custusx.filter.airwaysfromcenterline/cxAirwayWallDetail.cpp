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
#include <tuple>
#include <vtkPolyData.h>
#include <vtkPointData.h>
#include <vtkCellData.h>
#include <vtkFieldData.h>
#include <vtkPoints.h>
#include <vtkIntArray.h>
#include <vtkDoubleArray.h>
#include <vtkUnsignedCharArray.h>
#include <vtkStaticPointLocator.h>
#include <vtkPolyDataNormals.h>
#include <vtkWindowedSincPolyDataFilter.h>
#include <vtkCleanPolyData.h>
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
	int generation = 0;
	double s = 0;
	double branchLength = 0;
	bool hasParent = false;
	bool hasChildren = false;
	double radius = 0;
	Vector3D position = Vector3D::Zero();
	Vector3D tangent = Vector3D::UnitZ();
	Vector3D posteriorAxis = Vector3D::UnitY();
};

struct VertexParameters
{
	int branchId = -1;
	int generation = 0;
	double s = 0;
	double theta = 0;
	double rLocal = 0;
	double airwayRadius = 0; ///< smooth radius from the centerline, rLocal if unknown
	double bifurcationWeight = 0;
	Vector3D inward = Vector3D::Zero();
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

/** Direction perpendicular to the branch that points posterior. Falls back to the left axis when the branch is nearly anterior-posterior. */
Vector3D findPosteriorAxis(Vector3D tangent, Vector3D posterior, Vector3D left)
{
	Vector3D retval = posterior - dot(posterior, tangent)*tangent;
	if(retval.length() < 0.2)
	{
		retval = left - dot(left, tangent)*tangent;
	}
	return retval.normal();
}

void addBranchSamples(BranchPtr branch, int branchId, Transform3D dMr, std::vector<CenterlineSample>& samples)
{
	Eigen::MatrixXd positions = branch->getPositions();
	Eigen::MatrixXd orientations = branch->getOrientations();
	Eigen::VectorXd radius = branch->getRadius();
	Vector3D posterior_d = dMr.vector(Vector3D(0, 1, 0)).normal(); // reference space is LPS
	Vector3D left_d = dMr.vector(Vector3D(1, 0, 0)).normal();
	size_t first = samples.size();
	double s = 0;
	for(int j = 0; j < positions.cols(); ++j)
	{
		CenterlineSample sample;
		sample.branchId = branchId;
		sample.generation = branch->findGenerationNumber();
		sample.position = dMr.coord(Vector3D(positions.col(j)));
		s += (j > 0) ? (sample.position - samples.back().position).length() : 0.0;
		sample.s = s;
		Vector3D tangent = (j < orientations.cols()) ? dMr.vector(Vector3D(orientations.col(j))) : Vector3D::Zero();
		sample.tangent = (tangent.length() > 1e-10) ? tangent.normal() : Vector3D::UnitZ();
		sample.posteriorAxis = findPosteriorAxis(sample.tangent, posterior_d, left_d);
		sample.radius = (radius.size() == positions.cols()) ? radius(j) : 0.0;
		sample.hasParent = bool(branch->getParentBranch());
		sample.hasChildren = !branch->getChildBranches().empty();
		samples.push_back(sample);
	}
	for(size_t i = first; i < samples.size(); ++i)
	{
		samples[i].branchLength = s;
	}
}

std::vector<CenterlineSample> createCenterlineSamples(BranchListPtr branches_r, Transform3D dMr)
{
	std::vector<CenterlineSample> retval;
	std::vector<BranchPtr> branches = branches_r ? branches_r->getBranches() : std::vector<BranchPtr>();
	for(int i = 0; i < int(branches.size()); ++i)
	{
		addBranchSamples(branches[i], i, dMr, retval);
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

VertexParameters parametrizeVertex(Vector3D position, const CenterlineSample& sample, AirwayWallDetailParameters parameters)
{
	VertexParameters retval;
	Vector3D v = position - sample.position;
	double along = dot(v, sample.tangent);
	Vector3D perpendicular = v - along*sample.tangent;
	Vector3D e1 = cross(sample.tangent, sample.posteriorAxis);
	retval.branchId = sample.branchId;
	retval.generation = sample.generation;
	retval.s = sample.s + along;
	retval.rLocal = perpendicular.length();
	retval.theta = std::atan2(dot(perpendicular, e1), dot(perpendicular, sample.posteriorAxis));
	retval.inward = (retval.rLocal > 1e-10) ? Vector3D(-perpendicular/retval.rLocal) : Vector3D(Vector3D::Zero());
	retval.airwayRadius = (sample.radius > 0) ? sample.radius : retval.rLocal;
	retval.bifurcationWeight = AirwayWallDetail::bifurcationWeight(retval.s, sample.branchLength, retval.airwayRadius, sample.hasParent, sample.hasChildren, parameters);
	if(sample.radius > 0 && retval.rLocal > parameters.maxDistanceFactor*sample.radius)
	{
		retval.bifurcationWeight = 0;
	}
	return retval;
}

std::vector<VertexParameters> parametrize(vtkPolyDataPtr polyData_d, Transform3D rMd, BranchListPtr branches_r, AirwayWallDetailParameters parameters)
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
			retval[i] = parametrizeVertex(position, samples[closest], parameters);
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

std::vector<std::vector<AirwayRing> > createRingsForBranches(BranchListPtr branches_r, AirwayWallDetailParameters parameters)
{
	std::vector<std::vector<AirwayRing> > retval;
	std::vector<BranchPtr> branches = branches_r ? branches_r->getBranches() : std::vector<BranchPtr>();
	for(size_t i = 0; i < branches.size(); ++i)
	{
		Eigen::MatrixXd positions = branches[i]->getPositions();
		double length = 0;
		for(int j = 1; j < positions.cols(); ++j)
		{
			length += (positions.col(j) - positions.col(j-1)).norm();
		}
		unsigned int seed = parameters.seed*1000003u + unsigned(i);
		retval.push_back(AirwayWallDetail::createRings(length + parameters.ringPitch, branches[i]->findGenerationNumber(), seed, parameters));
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

WallDetail computeWallDetail(const VertexParameters& vertex, const std::vector<std::vector<AirwayRing> >& rings, AirwayWallDetailParameters parameters)
{
	WallDetail retval;
	double weight = AirwayWallDetail::generationWeight(vertex.generation)*vertex.bifurcationWeight;
	if(weight > 0 && vertex.branchId >= 0 && vertex.branchId < int(rings.size()))
	{
		double cartilage = AirwayWallDetail::cartilageMask(vertex.theta, parameters);
		retval.ring = weight*cartilage*AirwayWallDetail::ringProfile(vertex.s, vertex.theta, rings[vertex.branchId]);
		double membranousWeight = AirwayWallDetail::hasMembranousWall(vertex.generation) ? weight : 0.0;
		retval.membranous = membranousWeight*(1.0 - cartilage);
		double folds = AirwayWallDetail::membranousFolds(vertex.theta, vertex.airwayRadius, parameters); // the smooth radius gives even folds
		retval.displacement = parameters.ringAmplitude*retval.ring + membranousWeight*folds;
	}
	return retval;
}

Vector3D wallColor(const WallDetail& detail, double brightnessNoise, double hueNoise, AirwayWallDetailParameters parameters)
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
typedef std::tuple<int, int, int> RadiusBinKey; ///< branch, s bin, theta bin
typedef std::map<RadiusBinKey, std::vector<double> > RadiusBins;
const double radiusBinLength = 1.0; //mm
const int numberOfThetaBins = 36;

RadiusBinKey radiusBin(const VertexParameters& vertex)
{
	int thetaBin = int(std::floor((vertex.theta + M_PI)/(2.0*M_PI)*numberOfThetaBins));
	return RadiusBinKey(vertex.branchId, int(std::floor(vertex.s/radiusBinLength)), (thetaBin + numberOfThetaBins)%numberOfThetaBins);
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
double neighbourhoodMedianRadius(const RadiusBins& bins, RadiusBinKey key, AirwayWallDetailParameters parameters)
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
void filterRadius(vtkPolyDataPtr polyData, const std::vector<VertexParameters>& vertices, AirwayWallDetailParameters parameters)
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

typedef std::map<std::pair<int, int>, std::pair<double, int> > ShiftBins; ///< (branch, s bin) -> (sum of inward shifts, count)
const double shiftBinSize = 1.0; //mm

int shiftBin(double s)
{
	return int(std::floor(s/shiftBinSize));
}

ShiftBins collectInwardShifts(const std::vector<Vector3D>& shifts, const std::vector<VertexParameters>& vertices)
{
	ShiftBins retval;
	for(size_t i = 0; i < vertices.size(); ++i)
	{
		if(vertices[i].branchId >= 0)
		{
			std::pair<double, int>& bin = retval[std::make_pair(vertices[i].branchId, shiftBin(vertices[i].s))];
			bin.first += dot(shifts[i], vertices[i].inward);
			bin.second += 1;
		}
	}
	return retval;
}

/** Inward shift averaged around the branch and, with a Gaussian, along it. Corrugations average out, shrinkage does not. */
double averageInwardShift(const ShiftBins& bins, int branchId, double s, double sigma)
{
	double sum = 0;
	double weights = 0;
	int range = int(std::ceil(3.0*sigma/shiftBinSize));
	for(int k = shiftBin(s) - range; k <= shiftBin(s) + range; ++k)
	{
		ShiftBins::const_iterator bin = bins.find(std::make_pair(branchId, k));
		if(bin != bins.end())
		{
			double distance = (k + 0.5)*shiftBinSize - s;
			double weight = std::exp(-0.5*distance*distance/(sigma*sigma));
			sum += weight*bin->second.first;
			weights += weight*bin->second.second;
		}
	}
	return (weights > 0) ? sum/weights : 0.0;
}

/** Smooth away the corrugations of the segmented airway wall without shrinking the airways, blended with the original surface by surfaceSmoothing */
void smoothAirwayWall(vtkPolyDataPtr polyData, const std::vector<VertexParameters>& vertices, AirwayWallDetailParameters parameters)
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
		ShiftBins bins = collectInwardShifts(shifts, vertices);
		for(size_t i = 0; i < vertices.size(); ++i)
		{
			double shrinkage = averageInwardShift(bins, vertices[i].branchId, vertices[i].s, parameters.shrinkageCompensationDistance);
			Vector3D position = Vector3D(points->GetPoint(i)) + shifts[i] - shrinkage*vertices[i].inward;
			points->SetPoint(i, position.data());
		}
		points->Modified();
	}
}

void applyDetail(vtkPolyDataPtr polyData, const std::vector<VertexParameters>& vertices, BranchListPtr branches_r, AirwayWallDetailParameters parameters)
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
	cleaner->Update();
	vtkPolyDataPtr retval = vtkPolyDataPtr::New();
	retval->DeepCopy(cleaner->GetOutput());
	return retval;
}

/** Normals pointing out of the airways, as in ContourFilter, which created the airway wall mesh. Not split, for smooth shading. */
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
} // namespace

vtkPolyDataPtr AirwayWallDetail::createDetailedMesh(vtkPolyDataPtr airwayWalls_d, Transform3D rMd, BranchListPtr branches_r, AirwayWallDetailParameters parameters)
{
	vtkPolyDataPtr retval = vtkPolyDataPtr::New();
	if(airwayWalls_d)
	{
		retval->DeepCopy(airwayWalls_d);
		retval->GetCellData()->Initialize(); // remove the cell colors and normals of the input
		retval = mergeDuplicatePoints(retval);
		std::vector<VertexParameters> vertices = parametrize(retval, rMd, branches_r, parameters);
		addParameterArrays(retval, vertices);
		filterRadius(retval, vertices, parameters);
		smoothAirwayWall(retval, vertices, parameters);
		applyDetail(retval, vertices, branches_r, parameters);
		retval = computeNormals(retval);
		vtkSmartPointer<vtkIntArray> version = createArray<vtkIntArray>(versionArrayName(), 1);
		version->SetValue(0, currentVersion());
		retval->GetFieldData()->AddArray(version);
	}
	return retval;
}

/// Increase when the detailed mesh changes, so that meshes already stored in patients are recreated
int AirwayWallDetail::currentVersion()
{
	return 6; // 2: smoothing without shrinking thin airways. 3: membranous wall in trachea and main bronchi only. 4: weaker, even folds. 5: pits and flaps limited. 6: split points merged
}

/// The version that created the detailed mesh, or 0 if unknown
int AirwayWallDetail::getVersion(vtkPolyDataPtr detailedMesh)
{
	vtkDataArray* version = detailedMesh ? detailedMesh->GetFieldData()->GetArray(versionArrayName()) : nullptr;
	return (version && version->GetNumberOfTuples() > 0) ? int(version->GetTuple1(0)) : 0;
}

void AirwayWallDetail::addParametrization(vtkPolyDataPtr airwayWalls_d, Transform3D rMd, BranchListPtr branches_r, AirwayWallDetailParameters parameters)
{
	addParameterArrays(airwayWalls_d, parametrize(airwayWalls_d, rMd, branches_r, parameters));
}

/** Cartilage detail fades with generation: full in trachea and main bronchi, none from generation 5 */
double AirwayWallDetail::generationWeight(int generation)
{
	const double weights[] = {0.0, 1.0, 1.0, 0.5, 0.25};
	return (generation >= 1 && generation <= 4) ? weights[generation] : 0.0;
}

/** The posterior membranous wall, with its color and longitudinal folds, is in the trachea and main bronchi only */
bool AirwayWallDetail::hasMembranousWall(int generation)
{
	return generation == 1 || generation == 2;
}

/** 0 in the posterior membranous sector around theta = 0, 1 where there is cartilage, with a soft edge */
double AirwayWallDetail::cartilageMask(double theta, AirwayWallDetailParameters parameters)
{
	double halfAngle = parameters.membranousAngle/2.0;
	double halfEdge = parameters.membranousEdge/2.0;
	return smoothstep(halfAngle - halfEdge, halfAngle + halfEdge, std::abs(wrapAngle(theta)));
}

/** 0 at a bifurcation, rising to 1 within bifurcationDistance airway radii from it */
double AirwayWallDetail::bifurcationWeight(double s, double branchLength, double radius, bool hasParent, bool hasChildren, AirwayWallDetailParameters parameters)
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

std::vector<AirwayRing> AirwayWallDetail::createRings(double branchLength, int generation, unsigned int seed, AirwayWallDetailParameters parameters)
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
double AirwayWallDetail::membranousFolds(double theta, double rLocal, AirwayWallDetailParameters parameters)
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
const char* AirwayWallDetail::colorArrayName() { return "Colors"; }
const char* AirwayWallDetail::versionArrayName() { return "AirwayWallDetailVersion"; }

} // namespace cx
