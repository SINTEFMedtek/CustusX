/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#ifndef CXIMPORTPREVIEW_H
#define CXIMPORTPREVIEW_H

#include "org_custusx_core_filemanager_Export.h"
#include <QImage>
#include <QLabel>
class QSlider;
#include "vtkForwardDeclarations.h"
#include "cxForwardDeclarations.h"

namespace cx
{

/**
 * Fast grayscale preview of a slice of a volume, used when choosing series to import.
 *
 * \ingroup org_custusx_core_filemanager
 */
class org_custusx_core_filemanager_EXPORT ImportPreview
{
public:
	static QImage createSlice(vtkImageDataPtr image, int slice, double windowWidth, double windowLevel, int maxSize); ///< slice from 0. A window width <= 0 uses the range of the slice
	static QImage createMiddleSlice(vtkImageDataPtr image, double windowWidth, double windowLevel, int maxSize);
	static int getSliceCount(vtkImageDataPtr image);
	static void getSliceWindow(vtkImageDataPtr image, int slice, double* windowWidth, double* windowLevel); ///< The value range of the slice
	static int getSliceStep(int key); ///< +1 for the right arrow key, -1 for the left, else 0

private:
	static void getSliceRange(vtkImageDataPtr image, int slice, double* range);
	static double getValue(vtkImageDataPtr image, int i, int j, int k); ///< Mean of the color components for RGB images
	static unsigned char toGray(double value, double windowWidth, double windowLevel);
};

/**
 * Shows an image scaled to the size of the label.
 *
 * \ingroup org_custusx_core_filemanager
 */
class org_custusx_core_filemanager_EXPORT ImportPreviewLabel : public QLabel
{
public:
	explicit ImportPreviewLabel(QWidget* parent = NULL);
	void setImage(QImage image);
	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;
protected:
	void resizeEvent(QResizeEvent* event) override;
private:
	void updatePixmap();
	QImage mImage;
};

/**
 * Preview of the slices of a series, starting at the middle slice.
 * Change slice with the slider or the mouse wheel. Never takes the keyboard focus, so the arrow keys stay in the series list.
 *
 * \ingroup org_custusx_core_filemanager
 */
class org_custusx_core_filemanager_EXPORT ImportPreviewWidget : public QWidget
{
	Q_OBJECT
public:
	explicit ImportPreviewWidget(QWidget* parent = NULL);
	void setData(DataPtr data); ///< Clears the preview if data is not an image
	void stepSlice(int step);
	int getSlice() const;
signals:
	void sliceChangedByUser(); ///< With the slider or the mouse wheel
protected:
	void wheelEvent(QWheelEvent* event) override;
private:
	void showSlice();
	ImportPreviewLabel* mLabel;
	QSlider* mSlider;
	QLabel* mSliceText;
	vtkImageDataPtr mImage;
	double mWindowWidth = 0;
	double mWindowLevel = 0;
};

} // namespace cx

#endif // CXIMPORTPREVIEW_H
