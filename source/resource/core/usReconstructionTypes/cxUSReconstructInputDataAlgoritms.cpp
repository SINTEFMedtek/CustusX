/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxUSReconstructInputDataAlgoritms.h"
#include <vtkPolyData.h>
#include <vtkImageData.h>
#include <cstring>

namespace cx
{

void USReconstructInputDataAlgorithm::transformTrackingPositionsTo_prMu(USReconstructInputData* data)
{
    // Transform from image coordinate syst with origin in upper left corner
    // to t (tool) space. TODO check is u is ul corner or ll corner.
    Transform3D tMu = data->mProbeDefinition.get_tMu() * data->mProbeDefinition.get_uMv();

    //mPos is prMt
    for (unsigned i = 0; i < data->mPositions.size(); i++)
    {
        Transform3D prMt = data->mPositions[i].mPos;
        data->mPositions[i].mPos = prMt * tMu;
    }
    //mPos is prMu
}

void USReconstructInputDataAlgorithm::transformFramePositionsTo_rMu(USReconstructInputData* data)
{
	Transform3D rMpr = data->rMpr;
    // Transform from image coordinate syst with origin in upper left corner to t (tool) space.
    Transform3D tMv = data->mProbeDefinition.get_tMu() * data->mProbeDefinition.get_uMv();

	//mFrames is prMt
    for (unsigned i = 0; i < data->mFrames.size(); i++)
    {
        Transform3D prMt = data->mFrames[i].mPos;
        data->mFrames[i].mPos = rMpr * prMt * tMv;
    }
    //mFrames is rMu
}

std::vector<double> USReconstructInputDataAlgorithm::interpolateFramePositionsFromTracking(USReconstructInputData *data)
{
    std::vector<double> error(data->mFrames.size(), 1000);

	if (data->mPositions.empty())
		return error;

	for (unsigned i_frame = 0; i_frame < data->mFrames.size(); i_frame++)
    {
        std::vector<TimedPosition>::iterator posIter;
        posIter = lower_bound(data->mPositions.begin(), data->mPositions.end(), data->mFrames[i_frame]);

        unsigned i_pos = distance(data->mPositions.begin(), posIter);
        if (i_pos != 0)
            i_pos--;

        if (i_pos >= data->mPositions.size() - 1)
            i_pos = data->mPositions.size() - 2;

        double diff1 = fabs(data->mFrames[i_frame].mTime - data->mPositions[i_pos].mTime);
        double diff2 = fabs(data->mFrames[i_frame].mTime - data->mPositions[i_pos + 1].mTime);
        double diff = std::max(diff1, diff2);

        double t_delta_tracking = data->mPositions[i_pos + 1].mTime - data->mPositions[i_pos].mTime;
        double t = 0;
        if (!similar(t_delta_tracking, 0))
            t = (data->mFrames[i_frame].mTime - data->mPositions[i_pos].mTime) / t_delta_tracking;
        data->mFrames[i_frame].mPos = slerpInterpolate(data->mPositions[i_pos].mPos, data->mPositions[i_pos + 1].mPos, t);
        error[i_frame] = diff;
    }

    return error;
}

Transform3D USReconstructInputDataAlgorithm::slerpInterpolate(const Transform3D& a, const Transform3D& b, double t)
{
    //Convert input transforms to Quaternions
    Eigen::Quaterniond aq = Eigen::Quaterniond(a.matrix().block<3, 3>(0,0));
    Eigen::Quaterniond bq = Eigen::Quaterniond(b.matrix().block<3, 3>(0,0));

    Eigen::Quaterniond cq = aq.slerp(t, bq);

    Transform3D c;
    c.matrix().block<3, 3>(0, 0) = Eigen::Matrix3d(cq);

    for (int i = 0; i < 4; i++)
        c(i, 3) = (1 - t) * a(i, 3) + t * b(i, 3);
    return c;
}

Transform3D USReconstructInputDataAlgorithm::interpolate(const Transform3D& a, const Transform3D& b, double t)
{
    Transform3D c;
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++)
            c(i, j) = (1 - t) * a(i, j) + t * b(i, j);
    return c;
}


/** The input image is not changed, as it may be kept for reuse. */
vtkImageDataPtr USReconstructInputDataAlgorithm::flipImageLaterally(vtkImageDataPtr image)
{
	vtkImageDataPtr retval;
	if (image)
	{
		retval = vtkImageDataPtr::New();
		retval->DeepCopy(image);
		int dims[3];
		image->GetDimensions(dims);
		size_t pixelSize = size_t(image->GetScalarSize()) * size_t(image->GetNumberOfScalarComponents());
		const unsigned char* source = static_cast<const unsigned char*>(image->GetScalarPointer());
		unsigned char* target = static_cast<unsigned char*>(retval->GetScalarPointer());
		for (int row = 0; row < dims[1]*dims[2]; ++row) //All rows (lines of constant y and z)
		{
			size_t rowStart = size_t(row) * size_t(dims[0]);
			for (int x = 0; x < dims[0]; ++x)
			{
				std::memcpy(target + (rowStart + x)*pixelSize, source + (rowStart + dims[0] - 1 - x)*pixelSize, pixelSize);
			}
		}
		retval->Modified();
	}
	return retval;
}

/** The sector (or linear) shape is symmetric about the origin, so the mask is mirrored too. Uses the size of the probe definition, i.e. of the images. */
void USReconstructInputDataAlgorithm::flipProbeDefinitionLaterally(USReconstructInputData* data)
{
	ProbeDefinition sector = data->mProbeDefinition.mData;
	double lastColumn = sector.getSize().width() - 1;

	Vector3D origin_p = sector.getOrigin_p();
	origin_p[0] = lastColumn - origin_p[0];

	DoubleBoundingBox3D clipRect_p = sector.getClipRect_p();
	double xMin = clipRect_p[0];
	double xMax = clipRect_p[1];
	clipRect_p[0] = lastColumn - xMax;
	clipRect_p[1] = lastColumn - xMin;

	sector.setOrigin_p(origin_p);
	sector.setClipRect_p(clipRect_p);
	if (sector.hasArrayCenter_p())
	{
		Vector3D arrayCenter_p = sector.getArrayCenter_p();
		arrayCenter_p[0] = lastColumn - arrayCenter_p[0];
		sector.setArrayCenter_p(arrayCenter_p);
	}
	data->mProbeDefinition.setData(sector);
}

} // namespace cx
