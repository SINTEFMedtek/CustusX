/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxAirwayMucosaShader.h"
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <map>
#include <vector>
#include <QStringList>
#include <vtkActor.h>
#include <vtkProperty.h>
#include <vtkTexture.h>
#include <vtkImageData.h>
#include <vtkUnsignedCharArray.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>
#include <vtkShaderProperty.h>
#include <vtkOpenGLShaderProperty.h>
#include <vtkShader.h>
#include <vtkUniforms.h>
#include <vtkOpenGLPolyDataMapper.h>
#include <vtkOpenGLVertexBufferObject.h>
#include <vtkOpenGLVertexBufferObjectGroup.h>
#include <vtkShaderProgram.h>
#include <vtkCallbackCommand.h>
#include <vtkSmartPointer.h>
#include <QImage>
#include "cxLogger.h"
#include <QFile>
#include <QFileInfo>
#include "cxSettings.h"

namespace cx
{

namespace
{
QString glslNumber(double value)
{
	return QString::number(value, 'f', 6);
}

QString glslVector(Vector3D value)
{
	return QString("vec3(%1, %2, %3)").arg(glslNumber(value[0])).arg(glslNumber(value[1])).arg(glslNumber(value[2]));
}

/** The 13 directions to the neighbours in a 3x3x3 grid, one of each opposite pair: axes, face diagonals and cube diagonals.
 *  Each has two texture axes perpendicular to it, and an offset so that the projections show different parts of the texture. */
QString projectionConstants()
{
	std::vector<Vector3D> directions;
	for(int x = -1; x <= 1; ++x)
		for(int y = -1; y <= 1; ++y)
			for(int z = -1; z <= 1; ++z)
			{
				Vector3D d(x, y, z);
				bool firstOfPair = x > 0 || (x == 0 && y > 0) || (x == 0 && y == 0 && z > 0);
				if(firstOfPair)
					directions.push_back(d.normalized());
			}
	QStringList d, u, v, offsets;
	for(size_t i = 0; i < directions.size(); ++i)
	{
		Vector3D helper = std::abs(directions[i][2]) < 0.9 ? Vector3D(0, 0, 1) : Vector3D(1, 0, 0);
		Vector3D uAxis = helper.cross(directions[i]).normalized();
		Vector3D vAxis = directions[i].cross(uAxis);
		d << glslVector(directions[i]);
		u << glslVector(uAxis);
		v << glslVector(vAxis);
		offsets << QString("vec2(%1, %2)").arg(glslNumber(std::fmod(0.37*i, 1.0))).arg(glslNumber(std::fmod(0.61*i, 1.0)));
	}
	return QString("const vec3 mucosaDirection[13] = vec3[](%1);\n"
				   "const vec3 mucosaU[13] = vec3[](%2);\n"
				   "const vec3 mucosaV[13] = vec3[](%3);\n"
				   "const vec2 mucosaOffset[13] = vec2[](%4);\n").arg(d.join(", ")).arg(u.join(", ")).arg(v.join(", ")).arg(offsets.join(", "));
}

const char* meshShiftUniform = "mucosaMeshShift";
const char* meshScaleUniform = "mucosaMeshScale";

/** Sets the shift and scale that VTK has put in the position buffer, so that the shader can get the mesh coordinates in mm back.
 *  Read at each draw, as the buffer is shared with any other mapper of the mesh in the window, which may upload it again. */
void setMeshShiftAndScaleUniforms(vtkObject* caller, unsigned long, void*, void* callData)
{
	vtkOpenGLPolyDataMapper* mapper = vtkOpenGLPolyDataMapper::SafeDownCast(caller);
	vtkShaderProgram* program = static_cast<vtkShaderProgram*>(callData);
	if(!mapper || !program || !program->IsUniformUsed(meshShiftUniform))
		return;
	float shift[3] = {0, 0, 0};
	float scale[3] = {1, 1, 1};
	vtkOpenGLVertexBufferObject* positions = mapper->GetVBOs() ? mapper->GetVBOs()->GetVBO("vertexMC") : nullptr;
	if(positions && positions->GetCoordShiftAndScaleEnabled())
		for(int i = 0; i < 3; ++i)
		{
			shift[i] = positions->GetShift()[i];
			scale[i] = positions->GetScale()[i];
		}
	program->SetUniform3f(meshShiftUniform, shift);
	program->SetUniform3f(meshScaleUniform, scale);
}

vtkCallbackCommand* meshShiftAndScaleCommand()
{
	static vtkSmartPointer<vtkCallbackCommand> command;
	if(!command)
	{
		command = vtkSmartPointer<vtkCallbackCommand>::New();
		command->SetCallback(setMeshShiftAndScaleUniforms);
	}
	return command;
}

/** The pattern is projected from the mesh coordinates in mm. VTK shifts and scales them in the buffers of large meshes,
 *  so the shader is given the shift and scale at each draw. Turning that off instead doesn't last when another mapper of the mesh
 *  in the same window uploads the shared buffer again. */
void setMeshCoordinatesInShader(vtkActorPtr actor, bool on)
{
	vtkMapper* mapper = actor->GetMapper();
	if(!mapper)
		return;
	vtkCallbackCommand* command = meshShiftAndScaleCommand();
	if(on && !mapper->HasObserver(vtkCommand::UpdateShaderEvent, command))
		mapper->AddObserver(vtkCommand::UpdateShaderEvent, command);
	if(!on)
		mapper->RemoveObserver(command);
}

/** Hands the carinaHighlight array of the mesh to the vertex shader. Returns false if off or the mesh has no such array. */
bool setCarinaHighlightInShader(vtkActorPtr actor, bool on)
{
	const char* attribute = "carinaHighlightMC";
	vtkOpenGLPolyDataMapper* mapper = vtkOpenGLPolyDataMapper::SafeDownCast(actor->GetMapper());
	vtkPolyData* polyData = mapper ? mapper->GetInput() : nullptr;
	bool retval = on && polyData && polyData->GetPointData()->GetArray(AirwayMucosaShader::carinaHighlightArrayName());
	if(mapper)
	{
		mapper->RemoveVertexAttributeMapping(attribute);
		if(retval)
			mapper->MapDataArrayToVertexAttribute(attribute, AirwayMucosaShader::carinaHighlightArrayName(), vtkDataObject::FIELD_ASSOCIATION_POINTS, -1);
	}
	return retval;
}

bool hasCarinaHighlightArray(vtkActorPtr actor)
{
	vtkOpenGLPolyDataMapper* mapper = vtkOpenGLPolyDataMapper::SafeDownCast(actor->GetMapper());
	vtkPolyData* polyData = mapper ? mapper->GetInput() : nullptr;
	return polyData && polyData->GetPointData()->GetArray(AirwayMucosaShader::carinaHighlightArrayName());
}

// Uniforms for the values that are tuned live, so that a change doesn't compile the shader again
const char* vesselStrengthUniform = "mucosaVesselStrength";
const char* tileSizeUniform = "mucosaTileSize";
const char* bumpStrengthUniform = "mucosaBumpStrength";
const char* carinaStrengthUniform = "mucosaCarinaStrength";
const char* cavityDarkeningUniform = "mucosaCavityDarkening";
const char* specularPowerFactorUniform = "mucosaSpecularPowerFactor";
const char* specularFactorUniform = "mucosaSpecularFactor";

bool hasShaderReplacement(vtkShaderProperty* shaderProperty, vtkShader::Type type, const std::string& tag, const std::string& code)
{
	vtkOpenGLShaderProperty* openGLProperty = vtkOpenGLShaderProperty::SafeDownCast(shaderProperty);
	if(!openGLProperty)
		return false;
	const vtkOpenGLShaderProperty::ReplacementMap& replacements = openGLProperty->GetAllShaderReplacements();
	vtkOpenGLShaderProperty::ReplacementMap::const_iterator iter = replacements.find(vtkShader::ReplacementSpec{tag, type, true});
	return iter != replacements.end() && iter->second.Replacement == code;
}

/** Replaces the earlier replacement of the tag, if the code differs */
void setShaderReplacement(vtkShaderProperty* shaderProperty, vtkShader::Type type, const std::string& tag, const std::string& code)
{
	if(hasShaderReplacement(shaderProperty, type, tag, code))
		return;
	if(type == vtkShader::Vertex)
		shaderProperty->AddVertexShaderReplacement(tag, true, code, false);
	else
		shaderProperty->AddFragmentShaderReplacement(tag, true, code, false);
}

vtkTexturePtr createMipmappedTexture(vtkImageDataPtr image);

/** Sets a texture of the image, unless it has it already. Removes it if there is no image. */
void setTexture(vtkProperty* property, const char* name, vtkImageDataPtr image)
{
	vtkTexture* current = property->GetTexture(name);
	if(current && image && current->GetInput() == image.Get())
		return;
	if(current)
		property->RemoveTexture(name); // SetTexture warns when replacing a texture
	if(image)
		property->SetTexture(name, createMipmappedTexture(image));
}

double smoothstep(double edge0, double edge1, double x)
{
	double t = std::min(1.0, std::max(0.0, (x - edge0)/(edge1 - edge0)));
	return t*t*(3.0 - 2.0*t);
}

uint32_t hashInt(int x, int y, uint32_t seed)
{
	uint32_t h = seed*0x9E3779B9u ^ uint32_t(x)*0x85EBCA6Bu ^ uint32_t(y)*0xC2B2AE35u;
	h ^= h >> 16;
	h *= 0x7FEB352Du;
	h ^= h >> 15;
	h *= 0x846CA68Bu;
	h ^= h >> 16;
	return h;
}

double random01(int x, int y, uint32_t seed)
{
	return double(hashInt(x, y, seed) & 0xFFFFFFu)/double(0x1000000u);
}

int wrap(int i, int period)
{
	int retval = i % period;
	return (retval < 0) ? retval + period : retval;
}

/** Smooth value noise [0-1], repeating after period */
double periodicNoise(double x, double y, int period, uint32_t seed)
{
	int ix = int(std::floor(x));
	int iy = int(std::floor(y));
	double fx = x - ix;
	double fy = y - iy;
	double ux = fx*fx*(3.0 - 2.0*fx);
	double uy = fy*fy*(3.0 - 2.0*fy);
	double n00 = random01(wrap(ix, period), wrap(iy, period), seed);
	double n10 = random01(wrap(ix + 1, period), wrap(iy, period), seed);
	double n01 = random01(wrap(ix, period), wrap(iy + 1, period), seed);
	double n11 = random01(wrap(ix + 1, period), wrap(iy + 1, period), seed);
	return (n00*(1.0 - ux) + n10*ux)*(1.0 - uy) + (n01*(1.0 - ux) + n11*ux)*uy;
}

/** Difference between the distances to the second nearest and nearest random cell points, in cell units: 0 on the walls between the cells */
double cellWall(double x, double y, int period, uint32_t seed)
{
	int ix = int(std::floor(x));
	int iy = int(std::floor(y));
	double d1 = 8.0;
	double d2 = 8.0;
	for(int cx = ix - 1; cx <= ix + 1; ++cx)
	{
		for(int cy = iy - 1; cy <= iy + 1; ++cy)
		{
			double px = cx + random01(wrap(cx, period), wrap(cy, period), seed);
			double py = cy + random01(wrap(cx, period), wrap(cy, period), seed + 1);
			double d = (px - x)*(px - x) + (py - y)*(py - y);
			if(d < d1)
			{
				d2 = d1;
				d1 = d;
			}
			else if(d < d2)
			{
				d2 = d;
			}
		}
	}
	return std::sqrt(d2) - std::sqrt(d1);
}

/** [0-1] coverage at (u, v) in the tile of wavy vessels of varying width, along parts of the walls between random cells */
double vesselCoverage(double u, double v, double tileSize, double spacing, double halfWidth, double tortuosity, double pixel, uint32_t seed)
{
	int cells = std::max(1, int(std::round(tileSize/spacing)));
	spacing = tileSize/cells;
	double x = u*cells;
	double y = v*cells;
	double wx = periodicNoise(2.0*x, 2.0*y, 2*cells, seed + 10) - 0.5;
	double wy = periodicNoise(2.0*x, 2.0*y, 2*cells, seed + 11) - 0.5;
	x += tortuosity*wx;
	y += tortuosity*wy;
	double sx = periodicNoise(7.0*x, 7.0*y, 7*cells, seed + 12) - 0.5; // small wiggles
	double sy = periodicNoise(7.0*x, 7.0*y, 7*cells, seed + 13) - 0.5;
	x += 0.25*tortuosity*sx;
	y += 0.25*tortuosity*sy;
	double distance = 0.5*spacing*cellWall(x, y, cells, seed);
	double width = halfWidth*(0.6 + 0.6*periodicNoise(3.0*x, 3.0*y, 3*cells, seed + 14)); // varying along the vessel
	double present = smoothstep(0.25, 0.45, periodicNoise(2.0*x + 7.3, 2.0*y + 7.3, 2*cells, seed + 15)); // not every cell wall is a vessel, so the network is broken into branches
	double line = 1.0 - smoothstep(width - pixel, width + pixel, distance);
	return present*line*std::min(1.0, width/pixel);
}

/** [0-1] varying density of the vessels over the wall */
double vesselDensity(double u, double v, const AirwayMucosaShaderParameters& parameters)
{
	int patches = std::max(1, int(std::round(parameters.tileSize/parameters.patchSize)));
	double noise = periodicNoise(u*patches, v*patches, patches, parameters.seed + 200);
	return 1.0 - parameters.patchiness*(1.0 - smoothstep(0.25, 0.75, noise));
}

/** RGB image with the color factor from bronchoscopy video. Seamless, as the generated one. */
vtkImageDataPtr loadVideoVesselImage(QString fileName)
{
	QImage qimage = QImage(fileName).convertToFormat(QImage::Format_RGB888);
	if(qimage.isNull())
		return vtkImageDataPtr();
	vtkImageDataPtr image = vtkImageDataPtr::New();
	image->SetDimensions(qimage.width(), qimage.height(), 1);
	image->AllocateScalars(VTK_UNSIGNED_CHAR, 3);
	unsigned char* data = static_cast<unsigned char*>(image->GetScalarPointer());
	for(int j = 0; j < qimage.height(); ++j)
		std::copy(qimage.constScanLine(j), qimage.constScanLine(j) + 3*qimage.width(), data + 3*size_t(j)*qimage.width());
	return image;
}

QString imageKey(const AirwayMucosaShaderParameters& p)
{
	if(!p.videoTexture.isEmpty())
		return p.videoTexture;
	return QString("%1 %2 %3 %4 %5 %6 %7 %8 %9 %10").arg(p.vesselSpacing).arg(p.vesselWidth).arg(p.capillarySpacing).arg(p.capillaryWidth)
			.arg(p.tortuosity).arg(p.patchiness).arg(p.patchSize).arg(p.tileSize).arg(p.textureSize).arg(p.seed);
}

/** The vessel image is the same for all views, and takes some time to compute */
vtkImageDataPtr cachedVesselImage(const AirwayMucosaShaderParameters& parameters)
{
	static std::map<QString, vtkImageDataPtr> cache;
	QString key = imageKey(parameters);
	if(cache.find(key) == cache.end())
	{
		vtkImageDataPtr image = parameters.videoTexture.isEmpty() ? AirwayMucosaShader::createVesselImage(parameters) : loadVideoVesselImage(parameters.videoTexture);
		if(!image)
			return image; // not cached, so that it is tried again
		if(cache.size() >= 4) // the generated vessels depend on the tile size setting: don't keep all sizes tried
			cache.clear();
		cache[key] = image;
	}
	return cache[key];
}

QString bumpImageKey(const AirwayMucosaShaderParameters& p)
{
	return QString("%1 %2 %3 %4").arg(p.bumpSize).arg(p.bumpTileSize).arg(p.bumpTextureSize).arg(p.seed);
}

vtkImageDataPtr cachedBumpImage(const AirwayMucosaShaderParameters& parameters)
{
	static std::map<QString, vtkImageDataPtr> cache;
	QString key = bumpImageKey(parameters);
	if(cache.find(key) == cache.end())
	{
		if(cache.size() >= 4)
			cache.clear();
		cache[key] = AirwayMucosaShader::createBumpImage(parameters);
	}
	return cache[key];
}

vtkTexturePtr createMipmappedTexture(vtkImageDataPtr image)
{
	vtkTexturePtr texture = vtkTexturePtr::New();
	texture->SetInputData(image);
	texture->SetColorModeToDirectScalars();
	texture->InterpolateOn();
	texture->MipmapOn();
	texture->RepeatOn();
	return texture;
}

bool hasRelief(const AirwayMucosaShaderParameters& parameters)
{
	return parameters.bumpStrength > 0.0;
}

} // namespace

QString AirwayMucosaShaderParameters::builtInVideoTexture()
{
	return ":/Rep3D/textures/airway_vessels.png";
}

/** The built-in vessel texture, or $CX_VESSEL_VIDEO_TEXTURE for trying out another one. The tile size in mm of
 *  the latter can be given in a .txt file with the same base name. The generated vessels if the texture can't be loaded. */
AirwayMucosaShaderParameters AirwayMucosaShaderParameters::withVideoTexture()
{
	AirwayMucosaShaderParameters parameters;
	QString fileName = qEnvironmentVariable("CX_VESSEL_VIDEO_TEXTURE");
	bool builtIn = fileName.isEmpty();
	if(builtIn)
		fileName = builtInVideoTexture();
	AirwayMucosaShaderParameters loaded = parameters;
	loaded.videoTexture = fileName;
	if(!cachedVesselImage(loaded)) // loaded once, and kept for the textures
	{
		CX_LOG_WARNING() << "Could not load the airway vessel texture " << fileName << ". Using generated vessels.";
		return parameters;
	}
	parameters.videoTexture = fileName;
	if(builtIn)
		return parameters;
	QFile sizeFile(QFileInfo(fileName).path() + "/" + QFileInfo(fileName).completeBaseName() + ".txt");
	if(sizeFile.open(QIODevice::ReadOnly))
	{
		bool ok = false;
		double tileSize = QString(sizeFile.readAll()).trimmed().toDouble(&ok);
		if(ok && tileSize > 0)
			parameters.videoTextureTileSize = tileSize;
	}
	return parameters;
}

QString AirwayMucosaShaderParameters::vesselStrengthSettingKey()
{
	return "View3D/airwayVesselStrength";
}

/// The vessel texture repeats after this distance in mm: videoTextureTileSize for the texture from video, else tileSize. Larger values give larger and fewer vessels.
QString AirwayMucosaShaderParameters::vesselTileSizeSettingKey()
{
	return "View3D/airwayVesselTileSize";
}

QString AirwayMucosaShaderParameters::bumpStrengthSettingKey()
{
	return "View3D/airwayMucosaBump";
}

QString AirwayMucosaShaderParameters::wetnessSettingKey()
{
	return "View3D/airwayMucosaWetness";
}

QString AirwayMucosaShaderParameters::carinaHighlightSettingKey()
{
	return "View3D/airwayCarinaHighlight";
}

bool AirwayMucosaShaderParameters::isSettingKey(QString key)
{
	return key == vesselStrengthSettingKey() || key == vesselTileSizeSettingKey() || key == bumpStrengthSettingKey() || key == wetnessSettingKey() || key == carinaHighlightSettingKey();
}

namespace
{
/** The setting limited to [min, max], or the default value if it isn't a number */
double limitedSetting(QString key, double defaultValue, double min, double max)
{
	bool ok = false;
	double value = settings()->value(key, defaultValue).toDouble(&ok);
	return (ok && std::isfinite(value)) ? std::min(std::max(value, min), max) : defaultValue;
}
}

AirwayMucosaShaderParameters AirwayMucosaShaderParameters::fromSettings()
{
	AirwayMucosaShaderParameters parameters = withVideoTexture();
	parameters.vesselStrength = limitedSetting(vesselStrengthSettingKey(), parameters.vesselStrength, 0.0, 2.0);
	double& tileSize = parameters.videoTexture.isEmpty() ? parameters.tileSize : parameters.videoTextureTileSize;
	tileSize = limitedSetting(vesselTileSizeSettingKey(), tileSize, 1.0, 100.0);
	parameters.bumpStrength = limitedSetting(bumpStrengthSettingKey(), parameters.bumpStrength, 0.0, 3.0);
	parameters.wetness = limitedSetting(wetnessSettingKey(), parameters.wetness, 0.0, 2.0);
	parameters.carinaHighlight = limitedSetting(carinaHighlightSettingKey(), parameters.carinaHighlight, 0.0, 2.0);
	return parameters;
}

const char* AirwayMucosaShader::textureName()
{
	return "mucosaVesselTexture";
}

const char* AirwayMucosaShader::bumpTextureName()
{
	return "mucosaBumpTexture";
}

/// The array of AirwayWallDetail, which marks the carina ridges [0-1]
const char* AirwayMucosaShader::carinaHighlightArrayName()
{
	return "carinaHighlight";
}

void AirwayMucosaShader::apply(vtkActorPtr actor, const AirwayMucosaShaderParameters& parameters)
{
	if(!actor)
		return;
	// Only what has changed, as a new texture, attribute mapping or shader code makes VTK upload the textures, rebuild the buffers
	// of the large mesh or compile the shader again. The values that are tuned live are uniforms.
	AirwayMucosaShaderParameters shaderParameters = parameters;
	if(!cachedVesselImage(shaderParameters))
		shaderParameters.videoTexture.clear(); // the generated vessels
	setMeshCoordinatesInShader(actor, true);
	vtkShaderProperty* shaderProperty = actor->GetShaderProperty();
	bool carinaHighlight = parameters.carinaHighlight > 0.0 && hasCarinaHighlightArray(actor);
	std::string vertexDeclarationCode = vertexDeclarations(carinaHighlight).toStdString();
	if(!hasShaderReplacement(shaderProperty, vtkShader::Vertex, "//VTK::PositionVC::Dec", vertexDeclarationCode))
		setCarinaHighlightInShader(actor, carinaHighlight);
	if(!carinaHighlight)
		shaderParameters.carinaHighlight = 0.0;

	setTexture(actor->GetProperty(), textureName(), cachedVesselImage(shaderParameters));
	setTexture(actor->GetProperty(), bumpTextureName(), hasRelief(shaderParameters) ? cachedBumpImage(shaderParameters) : vtkImageDataPtr());

	setShaderReplacement(shaderProperty, vtkShader::Vertex, "//VTK::PositionVC::Dec", vertexDeclarationCode);
	setShaderReplacement(shaderProperty, vtkShader::Vertex, "//VTK::PositionVC::Impl", vertexImplementation(carinaHighlight).toStdString());
	setShaderReplacement(shaderProperty, vtkShader::Fragment, "//VTK::TMap::Dec", fragmentDeclarations(shaderParameters).toStdString());
	setShaderReplacement(shaderProperty, vtkShader::Fragment, "//VTK::Color::Impl", fragmentImplementation(shaderParameters).toStdString());
	setShaderReplacement(shaderProperty, vtkShader::Fragment, "//VTK::Normal::Impl", normalImplementation().toStdString());

	vtkUniforms* uniforms = shaderProperty->GetFragmentCustomUniforms();
	uniforms->SetUniformf(vesselStrengthUniform, shaderParameters.vesselStrength);
	uniforms->SetUniformf(tileSizeUniform, shaderParameters.videoTexture.isEmpty() ? shaderParameters.tileSize : shaderParameters.videoTextureTileSize);
	uniforms->SetUniformf(bumpStrengthUniform, shaderParameters.bumpStrength);
	uniforms->SetUniformf(carinaStrengthUniform, shaderParameters.carinaHighlight);
	uniforms->SetUniformf(cavityDarkeningUniform, shaderParameters.cavityDarkening*std::min(shaderParameters.bumpStrength, 1.0));
	uniforms->SetUniformf(specularPowerFactorUniform, 1.0 + 2.0*shaderParameters.wetness);
	uniforms->SetUniformf(specularFactorUniform, 1.0 + 0.7*shaderParameters.wetness);
}

void AirwayMucosaShader::remove(vtkActorPtr actor)
{
	if(actor)
	{
		setCarinaHighlightInShader(actor, false);
		setMeshCoordinatesInShader(actor, false);
		actor->GetProperty()->RemoveTexture(textureName());
		actor->GetProperty()->RemoveTexture(bumpTextureName());
		actor->GetShaderProperty()->ClearAllShaderReplacements();
		actor->GetShaderProperty()->GetFragmentCustomUniforms()->RemoveAllUniforms();
	}
}

/** Red: the larger vessels, green: the fine vessels, blue: their density. Repeats seamlessly. */
vtkImageDataPtr AirwayMucosaShader::createVesselImage(const AirwayMucosaShaderParameters& parameters)
{
	int size = parameters.textureSize;
	double pixel = parameters.tileSize/size;
	vtkImageDataPtr image = vtkImageDataPtr::New();
	image->SetDimensions(size, size, 1);
	image->AllocateScalars(VTK_UNSIGNED_CHAR, 3);
	unsigned char* data = static_cast<unsigned char*>(image->GetScalarPointer());
	for(int j = 0; j < size; ++j)
	{
		for(int i = 0; i < size; ++i)
		{
			double u = (i + 0.5)/size;
			double v = (j + 0.5)/size;
			double vessels = vesselCoverage(u, v, parameters.tileSize, parameters.vesselSpacing, parameters.vesselWidth, parameters.tortuosity, pixel, parameters.seed);
			double capillaries = vesselCoverage(u, v, parameters.tileSize, parameters.capillarySpacing, parameters.capillaryWidth, parameters.tortuosity, pixel, parameters.seed + 100);
			unsigned char* rgb = data + 3*(size_t(j)*size + i);
			rgb[0] = static_cast<unsigned char>(std::round(255.0*vessels));
			rgb[1] = static_cast<unsigned char>(std::round(255.0*capillaries));
			rgb[2] = static_cast<unsigned char>(std::round(255.0*vesselDensity(u, v, parameters)));
		}
	}
	return image;
}

/** Red and green: the slope of the relief along the two texture axes, 0.5 is flat. Blue: the height. Repeats seamlessly.
 *  The relief is smooth noise with details at the bump size and at half and a quarter of it. */
vtkImageDataPtr AirwayMucosaShader::createBumpImage(const AirwayMucosaShaderParameters& parameters)
{
	int size = parameters.bumpTextureSize;
	std::vector<double> height(size_t(size)*size, 0.0);
	int cells = std::max(1, int(std::round(parameters.bumpTileSize/parameters.bumpSize)));
	for(int j = 0; j < size; ++j)
	{
		for(int i = 0; i < size; ++i)
		{
			double u = (i + 0.5)/size;
			double v = (j + 0.5)/size;
			double h = 0.0;
			double amplitude = 1.0;
			for(int octave = 0; octave < 3; ++octave)
			{
				int n = cells << octave;
				h += amplitude*periodicNoise(u*n, v*n, n, parameters.seed + 300 + octave);
				amplitude *= 0.5;
			}
			height[size_t(j)*size + i] = h/1.75;
		}
	}
	auto at = [&](int i, int j) { return height[size_t(wrap(j, size))*size + wrap(i, size)]; };
	// Slopes from the height in texture units, scaled to a typical slope of 0.25, which the bump strength multiplies
	std::vector<double> slopeU(height.size()), slopeV(height.size());
	double sumSquares = 0.0;
	for(int j = 0; j < size; ++j)
	{
		for(int i = 0; i < size; ++i)
		{
			size_t k = size_t(j)*size + i;
			slopeU[k] = (at(i + 1, j) - at(i - 1, j))*0.5;
			slopeV[k] = (at(i, j + 1) - at(i, j - 1))*0.5;
			sumSquares += slopeU[k]*slopeU[k] + slopeV[k]*slopeV[k];
		}
	}
	double scale = 0.25/std::max(std::sqrt(sumSquares/height.size()), 1e-9);
	double minHeight = *std::min_element(height.begin(), height.end());
	double maxHeight = *std::max_element(height.begin(), height.end());
	vtkImageDataPtr image = vtkImageDataPtr::New();
	image->SetDimensions(size, size, 1);
	image->AllocateScalars(VTK_UNSIGNED_CHAR, 3);
	unsigned char* data = static_cast<unsigned char*>(image->GetScalarPointer());
	auto toByte = [](double value) { return static_cast<unsigned char>(std::round(255.0*std::min(1.0, std::max(0.0, value)))); };
	for(size_t k = 0; k < height.size(); ++k)
	{
		data[3*k + 0] = toByte(0.5 + 0.5*scale*slopeU[k]);
		data[3*k + 1] = toByte(0.5 + 0.5*scale*slopeV[k]);
		data[3*k + 2] = toByte((height[k] - minHeight)/std::max(maxHeight - minHeight, 1e-9));
	}
	return image;
}

QString AirwayMucosaShader::vertexDeclarations(bool carinaHighlight)
{
	QString retval = "//VTK::PositionVC::Dec\n"
					 "uniform vec3 mucosaMeshShift;\n"
					 "uniform vec3 mucosaMeshScale;\n"
					 "out vec3 mucosaPositionMC;\n"
					 "out vec3 mucosaNormalMC;\n";
	if(carinaHighlight)
		retval += "in float carinaHighlightMC;\n"
				  "out float mucosaCarina;\n";
	return retval;
}

QString AirwayMucosaShader::vertexImplementation(bool carinaHighlight)
{
	QString retval = "//VTK::PositionVC::Impl\n"
					 "  mucosaPositionMC = vertexMC.xyz/mucosaMeshScale + mucosaMeshShift;\n"
					 "  mucosaNormalMC = normalMC;\n";
	if(carinaHighlight)
		retval += "  mucosaCarina = carinaHighlightMC;\n";
	return retval;
}

/** After the texture declarations, which the vessel texture is among */
QString AirwayMucosaShader::fragmentDeclarations(const AirwayMucosaShaderParameters& parameters)
{
	QString code = R"(//VTK::TMap::Dec
in vec3 mucosaPositionMC;
in vec3 mucosaNormalMC;

// The vessel texture projected along 13 directions, blended by the surface normal. With only the three axes, the vessels
// are stretched up to 1.7 times on walls that are oblique to all of them, as in many of the small airways.
const int MUCOSA_DIRECTIONS = 13;
PROJECTION_CONSTANTS
vec3 mucosaVesselColorFactor(vec3 vessels)
{
VESSEL_FACTOR_CODE
}

// At the mesh position p with normal n: the vessel color factor, the normal tilted by the fine relief and the height of the relief [0-1]
void mucosaDetail(vec3 p, vec3 n, out vec3 colorFactor, out vec3 bumpedNormal, out float height)
{
  n = (length(n) > 1e-6) ? normalize(n) : vec3(0.0, 0.0, 1.0); // interpolated normals can cancel on very sharp ridges
  vec3 q = p/TILE_SIZE;
  vec3 qb = p/BUMP_TILE_SIZE;
  // One mipmap level for all lookups, computed here because the derivatives are undefined inside the branches below
  float lod = log2(max(max(length(dFdx(q)), length(dFdy(q)))*TEXTURE_SIZE, 1e-6));
  float bumpLod = log2(max(max(length(dFdx(qb)), length(dFdy(qb)))*BUMP_TEXTURE_SIZE, 1e-6));
  vec3 vessels = vec3(0.0);
  vec3 gradient = vec3(0.0);
  vec3 bump = vec3(0.5);
  vec3 bumpSum = vec3(0.0);
  float bumpWeightSum = 0.0;
  float weightSum = 0.0;
  for(int i = 0; i < MUCOSA_DIRECTIONS; ++i)
  {
    float w = max(abs(dot(n, mucosaDirection[i])) - 0.86, 0.0); // the nearest direction is within 28 degrees, usually 1-2 lookups
    if(w > 0.0)
    {
      w *= w;
      vec2 uv = vec2(dot(q, mucosaU[i]), dot(q, mucosaV[i])) + mucosaOffset[i];
      vessels += w*textureLod(TEXTURE_NAME, uv, lod).rgb;
#if MUCOSA_RELIEF
      // The relief is fine noise and needs no smooth blend: skip the directions with a small weight. The nearest direction
      // has at least 0.0007, at 27.6 degrees from the normal.
      if(w > 0.0005)
      {
        vec2 bumpUV = vec2(dot(qb, mucosaU[i]), dot(qb, mucosaV[i])) + mucosaOffset[i].yx;
        vec3 b = textureLod(BUMP_TEXTURE_NAME, bumpUV, bumpLod).rgb;
        vec2 slope = 2.0*b.rg - 1.0;
        gradient += w*(slope.x*mucosaU[i] + slope.y*mucosaV[i]);
        bumpSum += w*b;
        bumpWeightSum += w;
      }
#endif
      weightSum += w;
    }
  }
  weightSum = max(weightSum, 1e-6);
  vessels /= weightSum;
#if MUCOSA_RELIEF
  if(bumpWeightSum > 0.0)
  {
    bump = bumpSum/bumpWeightSum;
    gradient /= bumpWeightSum;
  }
#endif
  gradient -= dot(gradient, n)*n; // along the wall
  bumpedNormal = normalize(n - BUMP_STRENGTH*gradient);
  height = bump.b;
  colorFactor = mucosaVesselColorFactor(vessels);
}
)";
	if(parameters.videoTexture.isEmpty())
		code.replace("VESSEL_FACTOR_CODE", "  float coverage = VESSEL_STRENGTH*vessels.b*max(vessels.r, CAPILLARY_STRENGTH*vessels.g);\n"
										   "  return max(mix(vec3(1.0), VESSEL_COLOR_FACTOR, coverage), 0.0);");
	else
		code.replace("VESSEL_FACTOR_CODE", "  return max(mix(vec3(1.0), VIDEO_TEXTURE_SCALE*vessels, VESSEL_STRENGTH), 0.0);");
	if(parameters.carinaHighlight > 0.0)
		code.replace("in vec3 mucosaNormalMC;\n", "in vec3 mucosaNormalMC;\nin float mucosaCarina; // [0-1] on the carina ridges\n");
	code.replace("PROJECTION_CONSTANTS", projectionConstants());
	code.replace("BUMP_TEXTURE_SIZE", glslNumber(parameters.bumpTextureSize));
	code.replace("BUMP_TILE_SIZE", glslNumber(parameters.bumpTileSize));
	vtkImageDataPtr vesselImage = cachedVesselImage(parameters);
	int* dimensions = vesselImage ? vesselImage->GetDimensions() : nullptr;
	code.replace("TEXTURE_SIZE", glslNumber(dimensions ? std::max(dimensions[0], dimensions[1]) : parameters.textureSize));
	code.replace("VIDEO_TEXTURE_SCALE", glslNumber(parameters.videoTextureScale));
	code.replace("MUCOSA_RELIEF", hasRelief(parameters) ? "1" : "0");
	code.replace("BUMP_TEXTURE_NAME", bumpTextureName());
	code.replace("BUMP_STRENGTH", bumpStrengthUniform);
	code.replace("TEXTURE_NAME", textureName());
	code.replace("TILE_SIZE", tileSizeUniform);
	code.replace("CAPILLARY_STRENGTH", glslNumber(parameters.capillaryStrength));
	code.replace("VESSEL_STRENGTH", vesselStrengthUniform);
	code.replace("VESSEL_COLOR_FACTOR", glslVector(parameters.vesselColorFactor));
	return code;
}

/** Color, paler on the carina ridges, and the sharper highlights of the wet mucosa. The fine relief tilts the normal, which normalImplementation() hands on to the lighting. */
QString AirwayMucosaShader::fragmentImplementation(const AirwayMucosaShaderParameters& parameters)
{
	QString code = R"(//VTK::Color::Impl
  vec3 mucosaBumpedNormalMC;
  {
    vec3 vesselFactor;
    float mucosaHeight;
    mucosaDetail(mucosaPositionMC, mucosaNormalMC, vesselFactor, mucosaBumpedNormalMC, mucosaHeight);
#if MUCOSA_CARINA
    // The stretched mucosa over the carina ridge: fewer vessels, paler and brighter
    float carina = clamp(CARINA_STRENGTH*mucosaCarina, 0.0, 1.0);
    vesselFactor = mix(vesselFactor, vec3(1.0), carina)*mix(vec3(1.0), CARINA_COLOR_FACTOR, carina);
#endif
    vesselFactor *= 1.0 + CAVITY_DARKENING*(2.0*mucosaHeight - 1.0);
    ambientColor *= vesselFactor;
    diffuseColor *= vesselFactor;
    specularPower *= SPECULAR_POWER_FACTOR;
    specularColor *= SPECULAR_FACTOR;
  }
)";
	code.replace("MUCOSA_CARINA", parameters.carinaHighlight > 0.0 ? "1" : "0");
	code.replace("CARINA_STRENGTH", carinaStrengthUniform);
	code.replace("CARINA_COLOR_FACTOR", glslVector(parameters.carinaColorFactor));
	code.replace("CAVITY_DARKENING", cavityDarkeningUniform);
	code.replace("SPECULAR_POWER_FACTOR", specularPowerFactorUniform);
	code.replace("SPECULAR_FACTOR", specularFactorUniform);
	return code;
}

/** After VTK's normal, which faces the camera */
QString AirwayMucosaShader::normalImplementation()
{
	return "//VTK::Normal::Impl\n"
		   "  {\n"
		   "    vec3 bumpedNormalVC = normalize(normalMatrix*mucosaBumpedNormalMC);\n"
		   "    normalVCVSOutput = dot(bumpedNormalVC, normalVCVSOutput) < 0.0 ? -bumpedNormalVC : bumpedNormalVC;\n"
		   "  }\n";
}

} // namespace cx
