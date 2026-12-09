/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/


#ifndef CXPROBEDATA_H_
#define CXPROBEDATA_H_

#include "cxResourceExport.h"
#include <memory>

#include <QSize>
#include <QMap>
#include <QVariant>
class QDomNode;
#include "cxVector3D.h"
#include "cxBoundingBox3D.h"

namespace cx
{

/**
 *
 * \brief Definition of characteristics for an Ultrasound Probe Sector.
 *
 * NOTE: This documentation has been replaced by \ref cx_us_probe_definition.
 *
 *  \verbatim
 *
 *  * Definitions of probe geometry:
 *
 *  Sector probe:
 *
 *                    *   -------------- origin (origin_p): origin of t space with calibrationReference
 *                  '   '                sectorOrigin (the default)
 *                '       '
 *              '           '
 *            '  '         '  '
 *          '      ' '#' '      '  ----- depth start. # = array center (arrayCenter_p): origin of t space
 *        '                       '      with calibrationReference arrayCenter, like the linear probe
 *      '                           '
 *        ' ' '               ' ' '
 *              ' ' ' ' ' ' '  --------- depth end
 *
 *             width in radians
 *
 *  Calibrating to the array center (CustusX#78): on some scanners (BK) the sector origin moves when the
 *  sector width changes, while the array center stays put, so a calibration relative to the origin only
 *  holds for one width. The array center is received (ArrayCenter metadata) or computed as depth start
 *  below the origin. origin_p is always the sector origin, also with calibrationReference arrayCenter.
 *
 *  With an array radius (sector probes, optional) the lines start at the curved array face instead of at
 *  depth start, and are depth end - depth start long: needed when the lines are steered to meet closer to the
 *  array than the center of the face (BK above 100% width). Without it, the sector is as drawn above.
 *
 *
 * Linear probe:
 *
 *         ' ' ' ' ' '*' ' ' ' ' ------- depth start, origin (*) of t space
 *         '                   '
 *         '                   '
 *         '                   '
 *         '                   '
 *         '                   '
 *         '                   '
 *         ' ' ' ' ' ' ' ' ' ' ' ------- depth end
 *
 *              width in mm
 *
 *
 * Associated image:
 *
 *            x                   coordinate space v (image): origin upper left corner, spacing in mm
 *      v*---->
 *       |
 *       | ' ' ' ' ' ' ' ' ' ' '
 *      y. '                   '  spacing in mm
 *         '    y<--t@         '  @ = calibration center = origin of t (tool) space: the origin, or the array center (CALIBRATION_REFERENCE).
 *         '         |         '  (See also sscTool.h for definition of t space)
 *      y^ '        z.         '
 *       | '                   '
 *       | ' ' ' ' ' ' ' ' ' ' '
 *      u*---->                  coordinate space u (image): origin lower left corner
 *            x
 *
 *
 *
 *            x                   coordinate space p (image in pixels): origin upper left corner, spacing in pixels
 *      p*---->
 *       |
 *       | ' ' ' ' ' ' ' ' ' ' '  size: pixel dimensions (width, height)
 *      y. '                   '
 *         '                   '
 *         '                   '
 *         '                   '
 *         '                   '
 *         ' ' ' ' ' ' ' ' ' ' '
 *
 *
 * \endverbatim
 *
 * \ingroup cx_resource_core_tool
 */
class cxResource_EXPORT ProbeDefinition
{
public: 
	enum TYPE { tNONE=0,   ///< undefined
				tSECTOR=1, ///< US beam is emitted radially in a flat cone. 
				tLINEAR=2  ///< US beam is emitted straight forward.
				};

public:
	/** The point in the image that is the origin of the probe tool space t, which the probe calibration
	 *  (sMt) is relative to. CustusX#78
	 *  - crSECTOR_ORIGIN: the origin of the sector (origin_p), as before. The default.
	 *  - crARRAY_CENTER: the center of the transducer array (arrayCenter_p), the top of the sector on its
	 *    center line. Use it for scanners where the sector origin moves when the sector width changes
	 *    (e.g. BK), so that the calibration holds for all widths and depths.
	 */
	enum CALIBRATION_REFERENCE { crSECTOR_ORIGIN=0, crARRAY_CENTER=1 };
	static QString calibrationReferenceToString(CALIBRATION_REFERENCE reference);
	static CALIBRATION_REFERENCE calibrationReferenceFromString(QString text, bool* ok = nullptr);

	ProbeDefinition(TYPE type = tNONE);
	void addXml(QDomNode dataNode) const;
	void parseXml(QDomNode dataNode);

	TYPE getType() const;
	double getDepthStart() const;
	double getDepthEnd() const;
	double getWidth() const;
	double getTemporalCalibration() const;
	double getCenterOffset() const;
	void resample(QSize mSize); ///< Set a new image size. Resample all other parameters to match this new image size, keeping sizes in millimeters fixed.
	QString getUid() const;

	void setTemporalCalibration(double value);
	void setType(TYPE type);
	void setSector(double depthStart, double depthEnd, double width, double centerOffset = 0);
	void setUid(QString uid);

	void updateClipRectFromSector();
	void updateSectorFromClipRect();
	void applySoundSpeedCompensationFactor(double factor);///< Compensate for soundspeed for linear probes
    double getSoundSpeedCompensationFactor() const;

	Vector3D getOrigin_u() const; ///< probe origin in image space u. (lower-left corner origin)
	Vector3D getCalibrationReference_u() const; ///< origin of the probe tool space t in image space u: the sector origin or the array center (see CALIBRATION_REFERENCE)
	CALIBRATION_REFERENCE getCalibrationReference() const;
	/** Distance from the origin to the origin of t space (the calibration reference) along the probe axis: 0 for
	 *  sectorOrigin, depthStart for arrayCenter. Subtract it from depths, which are from the origin, to get
	 *  positions along the z axis of t space, e.g. the sector center */
	double getCalibrationReferenceDepth() const;
	double getArrayFaceDepth() const; ///< Distance from the origin to the array face on the center line: from the received array center, else depthStart
	double getArrayFaceOffset() const; ///< Distance from the origin of t space to the array face along its z axis: the tool tip. 0 for arrayCenter
	void setCalibrationReference(CALIBRATION_REFERENCE reference);
	/** The center of the transducer array in pixels (upper-left corner origin), as received (ArrayCenter
	 *  OpenIGTLink metadata) or recorded. If it isn't set: the top of the sector on its center line, depthStart
	 *  below origin_p. origin_p is still the sector origin. */
	Vector3D getArrayCenter_p() const;
	bool hasArrayCenter_p() const; ///< Set, not computed from origin_p and depthStart
	void setArrayCenter_p(Vector3D arrayCenter_p);
	void clearArrayCenter_p(); ///< Compute it from origin_p and depthStart again
	void moveOrigin_p(Vector3D origin_p); ///< Set origin_p, and move a received array center by the same amount
	/** Sector probes: the radius (mm) of the curved array face, which passes through the array center (depthStart
	 *  from the origin on the center line, unless the image starts deeper). The lines start at the face (as much
	 *  deeper as depthStart is beyond the array center) and are depthEnd - depthStart long.
	 *  0 (default) or depthStart: an ordinary sector, where all lines start depthStart from the origin. On the BK
	 *  scanner above 100% sector width the lines are steered, and meet closer to the array than the center of
	 *  the face (CustusX#78) */
	double getArrayRadius() const;
	void setArrayRadius(double radius_mm);
	double getSectorLineStart(double angle) const; ///< Sector probes: distance from the origin to the start of the line at angle (rad) from the probe axis
	double getSectorLineEnd(double angle) const; ///< Sector probes: distance from the origin to the end of that line
	DoubleBoundingBox3D getClipRect_u() const; ///< sector clipping rect in image space u. (lower-left corner origin)

	Vector3D getOrigin_p() const;
	Vector3D getSpacing() const;
	DoubleBoundingBox3D getClipRect_p() const;
	QSize getSize() const;

	void setOrigin_p(Vector3D origin_p);
	void setSpacing(Vector3D spacing);
	void setClipRect_p(DoubleBoundingBox3D clipRect_p);
	void setSize(QSize size);

	void setUseDigitalVideo(bool val); ///< RTSource is digital (eg. US sector is set digitally, not read from .xml file)
	bool getUseDigitalVideo() const;

	void setVariable(QString variableName, QVariant value);
	QVariant getVariable(QString variableName);

private:
	TYPE mType; ///< type of probe
	double mDepthStart; ///< start of sector, mm
	double mDepthEnd; ///< end of sector, mm
	double mWidth; ///< width of sector in radians (SECTOR) or millimeters (LINEAR).
	double mTemporalCalibration;
	double mCenterOffset; ///< Offset of center point for sectors, mm
	double mSoundSpeedCompensationFactor; ///< The used sound speed compensation factor
	QString mUid; ///<  the uid of the stream data this probe data applies to.

	//ProbeImageData variables
	Vector3D mOrigin_p; ///< probe origin in space p, measured in pixels. (upper-left corner origin)
	Vector3D mArrayCenter_p; ///< center of the transducer array in space p, if mHasArrayCenter_p
	bool mHasArrayCenter_p;
	double mArrayRadius; ///< mm, 0 for an ordinary sector
	CALIBRATION_REFERENCE mCalibrationReference;
	Vector3D mSpacing;//(_p)
	DoubleBoundingBox3D mClipRect_p; ///< sector clipping rect, in addition to the standard sector definition. The probe sector is the intersection of the sector definition and the clip rect.
	QSize mSize;//_p
	bool mDigital; ///< RTSource is digital (eg. US sector is set digitally, not read from .xml file)

	//ProbeImageData
	Vector3D transform_p_to_u(const Vector3D& q_p) const;
	void addImageXml(QDomNode dataNode) const;
	void parseImageXml(QDomNode dataNode);

	QMap<QString, QVariant> mAdditionalVariables;
};

typedef std::shared_ptr<ProbeDefinition> ProbeDefinitionPtr;

} // namespace cx

#endif /*CXPROBEDATA_H_*/
