/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#ifndef CXUSFRAMEFILTERS_H
#define CXUSFRAMEFILTERS_H

#include <functional>
#include <vector>
#include "vtkForwardDeclarations.h"

namespace cx
{

/** Gives the frames to reconstruct (true), one value per frame, from the frames of a recording and the mask, e.g. without artifacts.
 *  angio is true for angio frames of a color recording. Runs in the reconstruction thread. */
typedef std::function<std::vector<bool>(const std::vector<vtkImageDataPtr>& frames, vtkImageDataPtr mask, bool angio)> USFrameSelector;

/** Cleans a color frame of a recording before the angio frame is made from it, e.g. removes artifacts by making them gray.
 *  Gets the frames in time order, and the mask of the same size. Returns a frame of the same size and type. Runs in the reconstruction thread. */
typedef std::function<vtkImageDataPtr(vtkImageDataPtr colorFrame, vtkImageDataPtr mask)> USColorFrameFilter;

} // namespace cx

#endif // CXUSFRAMEFILTERS_H
