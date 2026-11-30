/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#ifndef CXAIRWAYMUCOSASHADER_H_
#define CXAIRWAYMUCOSASHADER_H_

#include "cxResourceVisualizationExport.h"
#include <QString>
#include "vtkForwardDeclarations.h"
#include "cxVector3D.h"

namespace cx
{

/**
 * Parameters for the blood vessels drawn on the airway walls. Distances in mm, on the mesh.
 */
struct cxResourceVisualization_EXPORT AirwayMucosaShaderParameters
{
	double vesselStrength = 0.6; ///< 0 turns the vessels off, 1 is as measured from bronchoscopy video, up to 2 for stronger vessels
	double vesselSpacing = 3.0; ///< typical size of the loops of the larger vessels
	double vesselWidth = 0.03; ///< half width of the larger vessels
	double capillarySpacing = 1.2; ///< typical size of the loops of the fine vessels
	double capillaryWidth = 0.02;
	double capillaryStrength = 0.7; ///< [0-1] relative to the larger vessels
	double tortuosity = 0.35; ///< [0-1] how wavy the vessels are
	double patchiness = 0.5; ///< [0-1] variation of the vessel density over the wall
	double patchSize = 10.0;
	Vector3D vesselColorFactor = Vector3D(0.95, 0.62, 0.55); ///< color in the middle of a vessel relative to the mucosa: redder, as in bronchoscopy video
	double tileSize = 16.0; ///< the vessel pattern repeats after this distance
	int textureSize = 1024; ///< pixels along each side of the vessel texture
	unsigned int seed = 55;

	// Fine relief of the mucosa, which breaks up the highlights as on the walls in bronchoscopy video
	double bumpStrength = 0.15; ///< 0 smooth, up to 3
	double bumpSize = 0.4; ///< typical size of the relief
	double bumpTileSize = 6.0; ///< the relief repeats after this distance
	int bumpTextureSize = 512;
	double cavityDarkening = 0.06; ///< the deeper parts of the relief are this much darker
	double wetness = 1.0; ///< 0 the scope material, 1 wet: sharper and stronger highlights, up to 2

	// The carina ridges are paler and brighter in bronchoscopy, as the stretched mucosa over them shows fewer vessels.
	// Where the mesh has the carinaHighlight array, made by AirwayWallDetail.
	double carinaHighlight = 0.8; ///< 0 off, 1 paler and without vessels on the middle of the ridge, up to 2 for a wider and stronger effect
	Vector3D carinaColorFactor = Vector3D(1.08, 1.4, 1.55); ///< color on the ridge relative to the mucosa: brighter and paler

	// Vessel texture made from bronchoscopy video, built in as a Qt resource.
	// RGB = color factor relative to the mucosa divided by videoTextureScale. Empty: the generated vessels are used.
	QString videoTexture;
	double videoTextureTileSize = 5.0;
	double videoTextureScale = 1.25;
	static QString builtInVideoTexture();
	static AirwayMucosaShaderParameters withVideoTexture();

	/// The defaults, with vessel strength and size from the settings, which apply at once.
	static AirwayMucosaShaderParameters fromSettings();
	static QString vesselStrengthSettingKey();
	static QString vesselTileSizeSettingKey();
	static QString bumpStrengthSettingKey();
	static QString wetnessSettingKey();
	static QString carinaHighlightSettingKey();
	static bool isSettingKey(QString key);
};

/**
 * Blood vessels on the airway walls in the virtual bronchoscopy. The vessel pattern is computed once into a repeating texture,
 * which the fragment shader projects onto the walls along 13 directions, blended by the surface normal. The pattern follows the
 * mesh coordinates, so it stays fixed to the wall, and mipmapping fades out the vessels that are thinner than a pixel.
 * A second texture holds a fine relief, which tilts the normals used for the lighting, and the highlights are made sharper for a wet look.
 * The carina ridges, marked by a per-point array of the mesh, are made paler and the vessels fade out there.
 */
class cxResourceVisualization_EXPORT AirwayMucosaShader
{
public:
	static void apply(vtkActorPtr actor, const AirwayMucosaShaderParameters& parameters = AirwayMucosaShaderParameters());
	static void remove(vtkActorPtr actor);

	// Used by apply(). Public for the tests.
	static vtkImageDataPtr createVesselImage(const AirwayMucosaShaderParameters& parameters);
	static vtkImageDataPtr createBumpImage(const AirwayMucosaShaderParameters& parameters);
	static QString vertexDeclarations(bool carinaHighlight);
	static QString vertexImplementation(bool carinaHighlight);
	static QString fragmentDeclarations(const AirwayMucosaShaderParameters& parameters);
	static QString fragmentImplementation(const AirwayMucosaShaderParameters& parameters);
	static const char* textureName();
	static const char* bumpTextureName();
	static const char* carinaHighlightArrayName();
	static QString normalImplementation();
};

} // namespace cx

#endif // CXAIRWAYMUCOSASHADER_H_
