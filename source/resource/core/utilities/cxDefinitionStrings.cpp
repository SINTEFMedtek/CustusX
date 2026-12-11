/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "cxDefinitionStrings.h"

DEFINE_ENUM_STRING_CONVERTERS_BEGIN(cx, ORIENTATION_TYPE, otCOUNT)
{
	"Oblique",
	"Orthogonal"
}
DEFINE_ENUM_STRING_CONVERTERS_END(cx, ORIENTATION_TYPE, otCOUNT);

DEFINE_ENUM_STRING_CONVERTERS_BEGIN(cx, PLANE_TYPE, ptCOUNT)
{
	"NoPlane",
	"Sagittal",
	"Coronal",
	"Axial",
	"Any",
	"Dual",
	"Radial",
	"ToolSide",
	"InverseAny"
}
DEFINE_ENUM_STRING_CONVERTERS_END(cx, PLANE_TYPE, ptCOUNT)

DEFINE_ENUM_STRING_CONVERTERS_BEGIN(cx, FOLLOW_TYPE, ftCOUNT)
{
	"Follow tool",
	"Fixed center"
}
DEFINE_ENUM_STRING_CONVERTERS_END(cx, FOLLOW_TYPE, ftCOUNT)

DEFINE_ENUM_STRING_CONVERTERS_BEGIN(cx, CLINICAL_VIEW, mdCOUNT)
{
	"Neurological",
	"Radiological",
}
DEFINE_ENUM_STRING_CONVERTERS_END(cx, CLINICAL_VIEW, mdCOUNT)

DEFINE_ENUM_STRING_CONVERTERS_BEGIN(cx, MESSAGE_LEVEL, mlCOUNT)
{
	"INFO",
	"WARNING",
	"ERROR",
	"DEBUG",
	"COUT",
	"CERR",
	"SUCCESS",
	"STATUS",
	"RAW"
}
DEFINE_ENUM_STRING_CONVERTERS_END(cx, MESSAGE_LEVEL, mlCOUNT)

DEFINE_ENUM_STRING_CONVERTERS_BEGIN(cx, LOG_SEVERITY, msCOUNT)
{
	"ERROR",
	"WARNING",
	"INFO",
	"DEBUG"
}
DEFINE_ENUM_STRING_CONVERTERS_END(cx, LOG_SEVERITY, msCOUNT)


DEFINE_ENUM_STRING_CONVERTERS_BEGIN(cx, PATIENT_COORDINATE_SYSTEM, pcsCOUNT)
{
	"LPS",
	"RAS"
}
DEFINE_ENUM_STRING_CONVERTERS_END(cx, PATIENT_COORDINATE_SYSTEM, pcsCOUNT)


DEFINE_ENUM_STRING_CONVERTERS_BEGIN(cx, COORDINATE_SYSTEM, csCOUNT)
{
	"reference",
	"data",
	"patient reference",
	"tool",
	"sensor",
	"tool offset",
	"voxel"
}
DEFINE_ENUM_STRING_CONVERTERS_END(cx, COORDINATE_SYSTEM, csCOUNT)

DEFINE_ENUM_STRING_CONVERTERS_BEGIN(cx, TRACKING_SYSTEM, tsCOUNT)
{
	"none",
	"polaris",
	"polaris spectra",
	"polaris vicra",
	"polaris classic",
	"aurora",
	"micron"
}
DEFINE_ENUM_STRING_CONVERTERS_END(cx, TRACKING_SYSTEM, tsCOUNT)

/*DEFINE_ENUM_STRING_CONVERTERS_BEGIN(ssc, TOOL_TYPE, ttCOUNT)
{
	"none",
	"reference",
	"manual",
	"pointer",
	"usprobe"
}
DEFINE_ENUM_STRING_CONVERTERS_END(ssc, TOOL_TYPE, ttCOUNT)*/


DEFINE_ENUM_STRING_CONVERTERS_BEGIN(cx, IMAGE_MODALITY, imCOUNT)
{
	"UNKNOWN",
	"CT",
	"MR",
	"US",
	"PET",
	"SC"
}
DEFINE_ENUM_STRING_CONVERTERS_END(cx, IMAGE_MODALITY, imCOUNT)

DEFINE_ENUM_STRING_CONVERTERS_BEGIN(cx, IMAGE_SUBTYPE, istCOUNT)
{
	"UNKNOWN",
	"",
	"T1",
	"T2",
	"FLAIR",
	"B-Mode",
	"Angio",
	"Segmentation",
	"PET CT",
	"Thorax CT",
	"PET",
	"Registered PET",
	"Copy"
}
DEFINE_ENUM_STRING_CONVERTERS_END(cx, IMAGE_SUBTYPE, istCOUNT)


DEFINE_ENUM_STRING_CONVERTERS_BEGIN(cx, LUNG_STRUCTURES, lsCOUNT)
{
	"UNKNOWN",
	"Lungs",
	"Lobe",
	"Tumor",
	"Lymph Nodes",
	"Vena Azygos",
	"Vena Cava",
	"Aorta",
	"Subclavian Artery",
	"Pulmonary Arteries",
	"Pulmonary Veins",
	"Heart",
	"Esophagus",
	"Spine",
	"Nodules",
	"Airways",
	"Centerlines",
	"Medium Organs",
	"Small Organs",
	"PET",
	"Pulmonary Arteries And Veins"
}
DEFINE_ENUM_STRING_CONVERTERS_END(cx, LUNG_STRUCTURES, lsCOUNT)

DEFINE_ENUM_STRING_CONVERTERS_BEGIN(cx, LUNG_MODELS, lmCOUNT)
{
	"UNKNOWN",
	"MediumOrgansMediastinum",
	"PulmSystHeart",
	"SmallOrgansMediastinum"
}
DEFINE_ENUM_STRING_CONVERTERS_END(cx, LUNG_MODELS, lmCOUNT)

DEFINE_ENUM_STRING_CONVERTERS_BEGIN(cx, ORGAN_TYPE, organtypeCOUNT)
{
	"UNKNOWN",
	"Airways",
	"Lungs",
	"Tumor",
	"LymphNodes",
	"VenaCava",
	"AorticArch",
	"AscendingAorta",
	"DescendingAorta",
	"Spine",
	"Heart",
	"BrachiocephalicVeins",
	"SubclavianArtery", //"SubCarArt" in Raidionics
	"Azygos",
	"Esophagus",
	"Nodules",
	"LobeLUL",
	"LobeLLL",
	"LobeRUL",
	"LobeRML",
	"LobeRLL",
	"PulmonaryArteries",
	"PulmonaryVeins",
	"AirwaysEnhanced",
	"AirwaysEnhancedCopy",
	"AirwaysEnhancedDetailed",
	"Centerlines",
	"AirwayCenterlines",
	"RouteToTarget",
	"RouteToTargetExtended",
	"Liver",
	"Pancreas",
	"LiverVessels",
	"LiverLesions",
	"LiverSegment1",
	"LiverSegment2",
	"LiverSegment3",
	"LiverSegment4",
	"LiverSegment5",
	"LiverSegment6",
	"LiverSegment7",
	"LiverSegment8"
}
DEFINE_ENUM_STRING_CONVERTERS_END(cx, ORGAN_TYPE, organtypeCOUNT)
