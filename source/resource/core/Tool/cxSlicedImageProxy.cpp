/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/


#include "cxSlicedImageProxy.h"

#include <vtkImageReslice.h>
#include <vtkImageMapToWindowLevelColors.h>
#include <vtkWindowLevelLookupTable.h>
#include <vtkImageData.h>
#include <vtkMatrix4x4.h>
#include <vtkImageAlgorithm.h>
#include <vtkImageChangeInformation.h>
#include <vtkImageExtractComponents.h>
#include <vtkImageAppendComponents.h>
#include <vtkImageMathematics.h>
#include <vtkImageMapToColors.h>

#include "cxImage.h"
#include "cxSliceProxy.h"
#include "cxImageLUT2D.h"
#include "cxTypeConversions.h"


namespace cx
{


ApplyLUTToImage2DProxy::ApplyLUTToImage2DProxy()
{
	mDummyImage = Image::createDummyImageData(1, 0);

	mRedirecter = vtkSmartPointer<vtkImageChangeInformation>::New(); // used for forwarding only.
	mRedirecter->SetInputData(mDummyImage);
}

ApplyLUTToImage2DProxy::~ApplyLUTToImage2DProxy()
{

}

void ApplyLUTToImage2DProxy::setInputData(vtkImageDataPtr image, vtkLookupTablePtr lut)
{
	vtkImageChangeInformationPtr redirecter = vtkImageChangeInformationPtr::New();
	redirecter->SetInputData(image);
	redirecter->Update();
	this->setInput(redirecter, lut);
}

void ApplyLUTToImage2DProxy::setInput(vtkImageAlgorithmPtr input, vtkLookupTablePtr lut)
{
	if (input)
	{
		input->Update();
	}

	if (input && input->GetOutput())
	{
		int numScalarComponents = input->GetOutput()->GetNumberOfScalarComponents();
		if (numScalarComponents == 3)
		{
			mRedirecter->SetInputConnection(createRGBA(input, lut)->GetOutputPort());
		}
		else if (numScalarComponents > 3)
		{
			mRedirecter->SetInputConnection(createColorWithLastComponentAlpha(input, lut, numScalarComponents)->GetOutputPort());
		}
		else // grayscale
		{
			vtkImageMapToColorsPtr windowLevel = vtkImageMapToColorsPtr::New();
			windowLevel->SetOutputFormatToRGBA();
			windowLevel->SetInputConnection(input->GetOutputPort());
			windowLevel->SetLookupTable(lut);
			mRedirecter->SetInputConnection(windowLevel->GetOutputPort());
		}
	}
	else // no image
	{
		mRedirecter->SetInputData(mDummyImage);
	}

	mRedirecter->Update();
}

vtkImageMapToColorsPtr ApplyLUTToImage2DProxy::mapComponent(vtkImageAlgorithmPtr input, vtkLookupTablePtr lut, int component, bool withAlpha)
{
	vtkImageMapToColorsPtr retval = vtkImageMapToColorsPtr::New();
	retval->SetInputConnection(input->GetOutputPort());
	retval->SetActiveComponent(component);
	retval->SetLookupTable(lut);
	if (withAlpha)
	{
		retval->SetOutputFormatToLuminanceAlpha();
	}
	else
	{
		retval->SetOutputFormatToLuminance();
	}
	return retval;
}

/** The lut is applied to each channel, and the opacity is from the brightest channel, so colors are not see-through */
vtkImageAlgorithmPtr ApplyLUTToImage2DProxy::createRGBA(vtkImageAlgorithmPtr input, vtkLookupTablePtr lut)
{
	vtkImageAppendComponentsPtr merger = vtkImageAppendComponentsPtr::New();
	for (int i = 0; i < 3; ++i)
	{
		merger->AddInputConnection(mapComponent(input, lut, i, false)->GetOutputPort());
	}

	vtkImageAlgorithmPtr brightest = createMax(createMax(extractComponent(input, 0), extractComponent(input, 1)), extractComponent(input, 2));
	vtkImageExtractComponentsPtr alpha = vtkImageExtractComponentsPtr::New();
	alpha->SetInputConnection(mapComponent(brightest, lut, 0, true)->GetOutputPort());
	alpha->SetComponents(1);
	merger->AddInputConnection(alpha->GetOutputPort());
	return merger;
}

vtkImageAlgorithmPtr ApplyLUTToImage2DProxy::extractComponent(vtkImageAlgorithmPtr input, int component)
{
	vtkImageExtractComponentsPtr retval = vtkImageExtractComponentsPtr::New();
	retval->SetInputConnection(input->GetOutputPort());
	retval->SetComponents(component);
	return retval;
}

vtkImageAlgorithmPtr ApplyLUTToImage2DProxy::createMax(vtkImageAlgorithmPtr first, vtkImageAlgorithmPtr second)
{
	vtkImageMathematicsPtr retval = vtkImageMathematicsPtr::New();
	retval->SetOperationToMax();
	retval->SetInputConnection(0, first->GetOutputPort());
	retval->SetInputConnection(1, second->GetOutputPort());
	return retval;
}

vtkImageAlgorithmPtr ApplyLUTToImage2DProxy::createColorWithLastComponentAlpha(vtkImageAlgorithmPtr input, vtkLookupTablePtr lut, int components)
{
	vtkImageAppendComponentsPtr merger = vtkImageAppendComponentsPtr::New();
	for (int i = 0; i < components; ++i)
	{
		merger->AddInputConnection(mapComponent(input, lut, i, false)->GetOutputPort());
	}
	return merger;
}

vtkImageAlgorithmPtr ApplyLUTToImage2DProxy::getOutputPort()
{
	return mRedirecter;
}

vtkImageDataPtr ApplyLUTToImage2DProxy::getOutput()
{
	return mRedirecter->GetOutput();
}

///--------------------------------------------------------
///--------------------------------------------------------
///--------------------------------------------------------
///--------------------------------------------------------


SlicedImageProxy::SlicedImageProxy()
{
	mMatrixAxes = vtkMatrix4x4Ptr::New();

	mReslicer = vtkImageReslicePtr::New();
	mReslicer->SetInterpolationModeToLinear();
	mReslicer->SetOutputDimensionality(2);
	mReslicer->SetResliceAxes(mMatrixAxes);
	// A slice is small: with one thread per core, starting the threads costs more than the slicing. Matters for video at 40 Hz.
	mReslicer->SetNumberOfThreads(2);
	//mReslicer->SetAutoCropOutput(false); //faster update rate
	mReslicer->AutoCropOutputOn(); // fix used in 2.0.9, but slower update rate

	mImageWithLUTProxy.reset(new ApplyLUTToImage2DProxy());

	mRedirecter = vtkImageChangeInformationPtr::New();
}

SlicedImageProxy::~SlicedImageProxy()
{
}

void SlicedImageProxy::setOutputFormat(Vector3D origin, Eigen::Array3i dim, Vector3D spacing)
{
	mReslicer->SetOutputOrigin(origin.data());
	mReslicer->SetOutputExtent(0, dim[0], 0, dim[1], 0, 0);
	// this looks like the correct way, but gives incorrect output (the way it is used)
	// TODO investigate
//	mReslicer->SetOutputExtent(0, dim[0]-1, 0, dim[1]-1, 0, 0);
	mReslicer->SetOutputSpacing(spacing.data());
}

void SlicedImageProxy::setSliceProxy(SliceProxyInterfacePtr slicer)
{
	if (mSlicer)
	{
		disconnect(mSlicer.get(), SIGNAL(transformChanged(Transform3D)), this, SLOT(transformChangedSlot()));
	}
	mSlicer = slicer;
	if (mSlicer)
	{
		connect(mSlicer.get(), SIGNAL(transformChanged(Transform3D)), this, SLOT(transformChangedSlot()));
		update();
	}
}

void SlicedImageProxy::transferFunctionsChangedSlot()
{
	mReslicer->SetInputData(mImage->getBaseVtkImageData());
	mReslicer->SetBackgroundLevel(mImage->getMin());
	mImageWithLUTProxy->setInput(mRedirecter, mImage->getLookupTable2D()->getOutputLookupTable());
}

void SlicedImageProxy::updateRedirecterSlot()
{
	// The image data object is replaced e.g. when a video stream reconnects
	if (mImage && mReslicer->GetInput() != mImage->getBaseVtkImageData().Get())
	{
		mReslicer->SetInputData(mImage->getBaseVtkImageData());
	}
	mRedirecter->SetInputConnection(mReslicer->GetOutputPort());
	update();
}

void SlicedImageProxy::setImage(ImagePtr image)
{
	if (mImage)
	{
		disconnect(mImage.get(), SIGNAL(transferFunctionsChanged()), this, SLOT(transferFunctionsChangedSlot()));
		disconnect(mImage.get(), SIGNAL(transformChanged()), this, SLOT(transformChangedSlot()));
		disconnect(mImage.get(), SIGNAL(vtkImageDataChanged()), this, SLOT(updateRedirecterSlot()));
	}

	mImage = image;

	if (mImage)
	{
		connect(mImage.get(), SIGNAL(transferFunctionsChanged()), this, SLOT(transferFunctionsChangedSlot()));
		connect(mImage.get(), SIGNAL(transformChanged()), this, SLOT(transformChangedSlot()));
		connect(mImage.get(), SIGNAL(vtkImageDataChanged()), this, SLOT(updateRedirecterSlot()));
	}

	if (mImage)
	{
		this->updateRedirecterSlot();
		this->transferFunctionsChangedSlot();
	}
	else // no image
	{
		mImageWithLUTProxy->setInput(vtkImageAlgorithmPtr(), vtkLookupTablePtr());
	}

	this->update();
}

ImagePtr SlicedImageProxy::getImage() const
{
	return mImage;
}

vtkImageDataPtr SlicedImageProxy::getOutput()
{
	return mImageWithLUTProxy->getOutput();
}

vtkImageAlgorithmPtr SlicedImageProxy::getOutputPort()
{
	return mImageWithLUTProxy->getOutputPort();
}

vtkImageDataPtr SlicedImageProxy::getOutputWithoutLUT()
{
	return mRedirecter->GetOutput();
}

vtkImageAlgorithmPtr SlicedImageProxy::getOutputPortWithoutLUT()
{
	return mRedirecter;
}

void SlicedImageProxy::update()
{
	if (!mImage)
		return;

	Transform3D rMs = Transform3D::Identity();
	if (mSlicer)
		rMs = mSlicer->get_sMr().inv();
	Transform3D iMr = mImage->get_rMd().inv();
	Transform3D M = iMr * rMs;

	// Only when changed: setting the same axes would slice again. The image and the plane often move together,
	// e.g. a probe image in a view that follows the probe.
	if (!similar(Transform3D(mMatrixAxes), M))
	{
		mMatrixAxes->DeepCopy(M.getVtkMatrix());
	}
}

void SlicedImageProxy::transformChangedSlot()
{
	update();
}

void SlicedImageProxy::printSelf(std::ostream & os, Indent indent)
{
	//os << indent << "PlaneType: " << mType << std::endl;
	os << indent << "mImage: " << (mImage ? mImage->getUid() : "NULL") << std::endl;
	os << indent << "mSlicer: " << (mSlicer ? mSlicer.get() : 0) << std::endl;
	if (mSlicer)
	{
		mSlicer->printSelf(os, indent.stepDown());
	}
	os << indent << "mReslicer->GetOutput(): " << mReslicer->GetOutput() << std::endl;
	os << indent << "mReslicer->GetInput() : " << mReslicer->GetInput() << std::endl;
	Transform3D test(mReslicer->GetResliceAxes());
	os << indent << "resliceaxes: " << std::endl;
	test.put(os, indent.getIndent() + 3);
	os << std::endl;
	//os << indent << "rMs_debug: " << std::endl;
	//rMs_debug.put(os, indent.getIndent()+3);

}

//---------------------------------------------------------
}//end namespace
//---------------------------------------------------------
