/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "cxImportPreview.h"

#include <algorithm>
#include <vtkImageData.h>
#include <QLabel>
#include <QPixmap>
#include <QSlider>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QWheelEvent>
#include "cxImage.h"

namespace cx
{

QImage ImportPreview::createMiddleSlice(vtkImageDataPtr image, double windowWidth, double windowLevel, int maxSize)
{
	return createSlice(image, getSliceCount(image)/2, windowWidth, windowLevel, maxSize);
}

int ImportPreview::getSliceCount(vtkImageDataPtr image)
{
	int dims[3] = {0, 0, 0};
	if (image)
	{
		image->GetDimensions(dims);
	}
	return dims[2];
}

void ImportPreview::getSliceWindow(vtkImageDataPtr image, int slice, double* windowWidth, double* windowLevel)
{
	double range[2];
	getSliceRange(image, image->GetExtent()[4] + slice, range);
	*windowWidth = std::max(range[1] - range[0], 1.0);
	*windowLevel = (range[0] + range[1]) / 2;
}

QImage ImportPreview::createSlice(vtkImageDataPtr image, int slice, double windowWidth, double windowLevel, int maxSize)
{
	QImage retval;
	int dims[3] = {0, 0, 0};
	if (image)
	{
		image->GetDimensions(dims);
	}
	if ((dims[0] > 0) && (dims[1] > 0) && (slice >= 0) && (slice < dims[2]) && (maxSize > 0))
	{
		int* extent = image->GetExtent();
		if (windowWidth <= 0)
		{
			getSliceWindow(image, slice, &windowWidth, &windowLevel);
		}
		slice += extent[4];

		double scale = std::min(1.0, double(maxSize) / double(std::max(dims[0], dims[1])));
		int width = std::max(1, int(dims[0] * scale));
		int height = std::max(1, int(dims[1] * scale));
		retval = QImage(width, height, QImage::Format_Grayscale8);
		for (int y = 0; y < height; ++y)
		{
			uchar* line = retval.scanLine(y);
			int j = extent[2] + (y * dims[1]) / height;
			for (int x = 0; x < width; ++x)
			{
				int i = extent[0] + (x * dims[0]) / width;
				line[x] = toGray(getValue(image, i, j, slice), windowWidth, windowLevel);
			}
		}
	}
	return retval;
}

ImportPreviewLabel::ImportPreviewLabel(QWidget* parent) :
	QLabel(parent)
{
	this->setAlignment(Qt::AlignCenter);
	this->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void ImportPreviewLabel::setImage(QImage image)
{
	mImage = image;
	this->updatePixmap();
}

QSize ImportPreviewLabel::sizeHint() const
{
	return QSize(300, 300);
}

QSize ImportPreviewLabel::minimumSizeHint() const
{
	return QSize(50, 50);
}

void ImportPreviewLabel::resizeEvent(QResizeEvent* event)
{
	QLabel::resizeEvent(event);
	this->updatePixmap();
}

void ImportPreviewLabel::updatePixmap()
{
	if (mImage.isNull())
	{
		this->clear();
	}
	else
	{
		this->setPixmap(QPixmap::fromImage(mImage.scaled(this->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation)));
	}
}

void ImportPreview::getSliceRange(vtkImageDataPtr image, int slice, double* range)
{
	int* extent = image->GetExtent();
	range[0] = getValue(image, extent[0], extent[2], slice);
	range[1] = range[0];
	for (int j = extent[2]; j <= extent[3]; ++j)
	{
		for (int i = extent[0]; i <= extent[1]; ++i)
		{
			double value = getValue(image, i, j, slice);
			range[0] = std::min(range[0], value);
			range[1] = std::max(range[1], value);
		}
	}
}

double ImportPreview::getValue(vtkImageDataPtr image, int i, int j, int k)
{
	double retval = image->GetScalarComponentAsDouble(i, j, k, 0);
	if (image->GetNumberOfScalarComponents() >= 3)
	{
		retval = (retval + image->GetScalarComponentAsDouble(i, j, k, 1) + image->GetScalarComponentAsDouble(i, j, k, 2)) / 3;
	}
	return retval;
}

unsigned char ImportPreview::toGray(double value, double windowWidth, double windowLevel)
{
	double normalized = (value - (windowLevel - windowWidth/2)) / windowWidth;
	normalized = std::min(1.0, std::max(0.0, normalized));
	return static_cast<unsigned char>(normalized * 255 + 0.5);
}

ImportPreviewWidget::ImportPreviewWidget(QWidget* parent) :
	QWidget(parent)
{
	mLabel = new ImportPreviewLabel(this);
	mSlider = new QSlider(Qt::Horizontal, this);
	mSlider->setToolTip("Slice. Also the mouse wheel over the image, or the left and right arrow keys");
	mSliceText = new QLabel(this);
	connect(mSlider, &QSlider::valueChanged, this, [this](int) { this->showSlice(); });
	connect(mSlider, &QSlider::actionTriggered, this, &ImportPreviewWidget::sliceChangedByUser);
	QHBoxLayout* sliderLayout = new QHBoxLayout();
	sliderLayout->addWidget(mSlider, 1);
	sliderLayout->addWidget(mSliceText);
	QVBoxLayout* layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(1);
	layout->addWidget(mLabel, 1);
	layout->addLayout(sliderLayout);
	mSlider->setFocusPolicy(Qt::NoFocus);
	this->setData(DataPtr());
}

void ImportPreviewWidget::setData(DataPtr data)
{
	ImagePtr image = std::dynamic_pointer_cast<Image>(data);
	mImage = image ? image->getBaseVtkImageData() : vtkImageDataPtr();
	int slices = ImportPreview::getSliceCount(mImage);
	mWindowWidth = image ? image->getInitialWindowWidth() : 0;
	mWindowLevel = image ? image->getInitialWindowLevel() : 0;
	if (mImage && (slices > 0) && (mWindowWidth <= 0))
	{
		ImportPreview::getSliceWindow(mImage, slices/2, &mWindowWidth, &mWindowLevel);
	}
	mSlider->blockSignals(true);
	mSlider->setRange(0, std::max(slices - 1, 0));
	mSlider->setValue(slices/2);
	mSlider->blockSignals(false);
	mSlider->setVisible(slices > 1);
	mSliceText->setVisible(slices > 1);
	this->showSlice();
}

void ImportPreviewWidget::stepSlice(int step)
{
	mSlider->setValue(mSlider->value() + step);
}

int ImportPreviewWidget::getSlice() const
{
	return mSlider->value();
}

void ImportPreviewWidget::showSlice()
{
	int maxSize = 512;
	mLabel->setImage(ImportPreview::createSlice(mImage, mSlider->value(), mWindowWidth, mWindowLevel, maxSize));
	mSliceText->setText(QString("%1/%2").arg(mSlider->value() + 1).arg(mSlider->maximum() + 1));
}

void ImportPreviewWidget::wheelEvent(QWheelEvent* event)
{
	int step = (event->angleDelta().y() > 0) ? 1 : -1;
	this->stepSlice((event->angleDelta().y() == 0) ? 0 : step);
	event->accept();
	emit sliceChangedByUser();
}

int ImportPreview::getSliceStep(int key)
{
	int retval = 0;
	if (key == Qt::Key_Right)
	{
		retval = 1;
	}
	else if (key == Qt::Key_Left)
	{
		retval = -1;
	}
	return retval;
}

} // namespace cx
