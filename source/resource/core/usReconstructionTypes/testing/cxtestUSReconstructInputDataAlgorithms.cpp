/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "catch.hpp"
#include "cxUSReconstructInputDataAlgoritms.h"
#include <vtkImageData.h>

namespace cxtest
{

TEST_CASE("Slerp Interpolation", "[usreconstruction][unit]")
{
//	cx::ReconstructCorePtr reconstructer(new cx::ReconstructCore());

	cx::Transform3D a;
	cx::Transform3D b;

	Eigen::Matrix3d am;
	am =
			Eigen::AngleAxisd(0/*M_PI / 3.0*/, Eigen::Vector3d::UnitX()) * //60 deg
			Eigen::AngleAxisd(M_PI / 180.0*2.0, Eigen::Vector3d::UnitY()) * // 2 deg
			Eigen::AngleAxisd(0/*M_PI / 180.0*10.0*/, Eigen::Vector3d::UnitZ()); // 10 deg

	a.matrix().block<3, 3>(0, 0) = am;
	a.matrix().block<4, 1>(0, 3) = Eigen::Vector4d(0.0, 0.0, 0.0, 1.0);

	Eigen::Matrix3d bm;
	bm =
			Eigen::AngleAxisd(0, Eigen::Vector3d::UnitX()) * //0 deg
			Eigen::AngleAxisd(0, Eigen::Vector3d::UnitY()) *
			Eigen::AngleAxisd(0, Eigen::Vector3d::UnitZ());

	b.matrix().block<3, 3>(0, 0) = bm;
	b.matrix().block<4, 1>(0, 3) = Eigen::Vector4d(10.0, 10.0, 10.0, 1.0);

	double t = 0.5;

	cx::Transform3D c = cx::USReconstructInputDataAlgorithm::slerpInterpolate(a, b, t);
	//Transform3D c = reconstructer->interpolate(a, b, t);

	Eigen::Matrix3d goalm;
	goalm =
			Eigen::AngleAxisd(0/*M_PI / 6.0*/, Eigen::Vector3d::UnitX()) * //30 deg
			Eigen::AngleAxisd(M_PI / 180.0, Eigen::Vector3d::UnitY()) * // 1 deg
			Eigen::AngleAxisd(0/*M_PI / 180.0*5.0*/, Eigen::Vector3d::UnitZ()); // 5 deg

	cx::Transform3D goal;
	goal.matrix().block<3, 3>(0, 0) = goalm;
	goal.matrix().block<4, 1>(0, 3) = Eigen::Vector4d(5.0, 5.0, 5.0, 1.0);

	if (!cx::similar(c, goal))
	{
		std::cout << "result: "<< std::endl << c << std::endl;
		std::cout << "goal: "<< std::endl << goal << std::endl;
	}
	REQUIRE(cx::similar(c, goal));

	// Test if normalized = the column lengths are 1
	double norm = goal.matrix().block<3, 1>(0, 0).norm();
	//	std::cout << "norm: " << norm << std::endl;
	REQUIRE(cx::similar(norm, 1.0));
	norm = goal.matrix().block<3, 1>(0, 1).norm();
	REQUIRE(cx::similar(norm, 1.0));
	norm = goal.matrix().block<3, 1>(0, 2).norm();
	REQUIRE(cx::similar(norm, 1.0));
}

TEST_CASE("USReconstructInputDataAlgorithm: flipImageLaterally mirrors each row and keeps the input", "[usreconstruction][unit]")
{
	vtkImageDataPtr image = vtkImageDataPtr::New();
	image->SetDimensions(3, 2, 1);
	image->AllocateScalars(VTK_UNSIGNED_CHAR, 3);
	unsigned char* pixels = static_cast<unsigned char*>(image->GetScalarPointer());
	for (int i = 0; i < 3*2*3; ++i)
	{
		pixels[i] = static_cast<unsigned char>(i);
	}

	vtkImageDataPtr flipped = cx::USReconstructInputDataAlgorithm::flipImageLaterally(image);

	const unsigned char* result = static_cast<const unsigned char*>(flipped->GetScalarPointer());
	for (int y = 0; y < 2; ++y)
	{
		for (int x = 0; x < 3; ++x)
		{
			for (int c = 0; c < 3; ++c)
			{
				CHECK(int(result[(y*3 + x)*3 + c]) == (y*3 + 2 - x)*3 + c);
				CHECK(int(pixels[(y*3 + x)*3 + c]) == (y*3 + x)*3 + c);
			}
		}
	}
	CHECK_FALSE(cx::USReconstructInputDataAlgorithm::flipImageLaterally(vtkImageDataPtr()));
}

TEST_CASE("USReconstructInputDataAlgorithm: flipProbeDefinitionLaterally mirrors the origin and the clip rect", "[usreconstruction][unit]")
{
	cx::ProbeDefinition probe(cx::ProbeDefinition::tSECTOR);
	probe.setSize(QSize(101, 50));
	probe.setOrigin_p(cx::Vector3D(30, 5, 0));
	probe.setClipRect_p(cx::DoubleBoundingBox3D(10, 60, 0, 49, 0, 0));
	cx::USReconstructInputData data;
	data.mProbeDefinition.setData(probe);

	cx::USReconstructInputDataAlgorithm::flipProbeDefinitionLaterally(&data);

	cx::ProbeDefinition flipped = data.mProbeDefinition.mData;
	CHECK(flipped.getOrigin_p().isApprox(cx::Vector3D(70, 5, 0)));
	CHECK(flipped.getClipRect_p()[0] == Approx(40));
	CHECK(flipped.getClipRect_p()[1] == Approx(90));
	CHECK(flipped.getClipRect_p()[2] == Approx(0));
	CHECK(flipped.getClipRect_p()[3] == Approx(49));
}

TEST_CASE("USReconstructInputDataAlgorithm: flipProbeDefinitionLaterally mirrors a received array center", "[usreconstruction][unit]")
{
	cx::ProbeDefinition probe(cx::ProbeDefinition::tSECTOR);
	probe.setSize(QSize(101, 50));
	probe.setOrigin_p(cx::Vector3D(30, 5, 0));
	probe.setArrayCenter_p(cx::Vector3D(32, 20, 0));
	cx::USReconstructInputData data;
	data.mProbeDefinition.setData(probe);

	cx::USReconstructInputDataAlgorithm::flipProbeDefinitionLaterally(&data);

	cx::ProbeDefinition flipped = data.mProbeDefinition.mData;
	REQUIRE(flipped.hasArrayCenter_p());
	CHECK(flipped.getArrayCenter_p().isApprox(cx::Vector3D(68, 20, 0)));
}

} // namespace cxtest


