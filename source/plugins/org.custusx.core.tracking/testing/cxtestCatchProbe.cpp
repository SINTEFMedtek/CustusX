/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "catch.hpp"
#include "cxtestProbeFixture.h"

#include <QString>

#include "ProbeXmlConfigParserMock.h"
#include "cxProbeDefinition.h"
#include "cxTestVideoSource.h"


//Disabled for now. Test will output a warning. Use the test below with the Mock XmlParser instead
TEST_CASE_METHOD(cxtest::ProbeFixture, "Probe: Create with default XML parser", "[service][tracking][hide][org.custus.core.tracking]")
{
	mProbe = cx::ProbeImpl::New(mProbeName, mScannerName);

	REQUIRE(mProbe);

	{
		INFO("Probe's config id is not empty. It should be since the test probe setup is not present in the config id list");
		CHECK(mProbe->getConfigId().isEmpty());
	}

	{
		INFO("Test probe is valid. It should not be.");
		CHECK(!mProbe->isValid());
	}
}

TEST_CASE_METHOD(cxtest::ProbeFixture, "Probe: Create with mock XML parser", "[unit][service][tracking][org.custus.core.tracking]")
{
	REQUIRE(mProbe);
	INFO(mProbe->getConfigId().toStdString());
	CHECK(!mProbe->getConfigId().isEmpty());
	CHECK(mProbe->getConfigId().compare(mScannerName + " " + mProbeName + " " + mDefaultRtSourceName) == 0);
	CHECK(mProbe->isValid());
}

TEST_CASE_METHOD(cxtest::ProbeFixture, "Probe: Use digital video setting", "[unit][service][tracking][org.custus.core.tracking]")
{
	CHECK(!mProbe->getProbeDefinition().getUseDigitalVideo());
	INFO(mProbe->getRtSourceName().toStdString());
	CHECK(mProbe->getRtSourceName().compare(mDefaultRtSourceName) == 0);
	cx::ProbeDefinition data = mProbe->getProbeDefinition();
	data.setUseDigitalVideo(true);
	mProbe->setProbeDefinition(data);
	CHECK(mProbe->getProbeDefinition().getUseDigitalVideo());
//	CHECK(mProbe->getRtSourceName().compare("Digital") == 0);
	CHECK(mProbe->getConfigId().compare("Digital") == 0);
}

TEST_CASE_METHOD(cxtest::ProbeFixture, "Probe: Use digital video setting with no RT source", "[unit][service][tracking][org.custus.core.tracking]")
{
	testProbeWithNoRTSource();
	CHECK(!mProbe->getProbeDefinition().getUseDigitalVideo());
	INFO(mProbe->getRtSourceName().toStdString());
	CHECK(mProbe->getRtSourceName().compare(mDefaultRtSourceName) == 0);
	cx::ProbeDefinition data = mProbe->getProbeDefinition();
	data.setUseDigitalVideo(true);
	mProbe->setProbeDefinition(data);
	CHECK(mProbe->getProbeDefinition().getUseDigitalVideo());
//	CHECK(mProbe->getRtSourceName().compare("Digital") == 0);
	CHECK(mProbe->getConfigId().compare("Digital") == 0);
}

TEST_CASE_METHOD(cxtest::ProbeFixture, "Probe: Use VideoSource", "[unit][service][tracking][org.custus.core.tracking]")
{
	CHECK(!mProbe->getRTSource());
	cx::TestVideoSourcePtr videoSource(new cx::TestVideoSource("TestVideoSourceUid", "TestVideoSource" , 80, 40));
	mProbe->setRTSource(videoSource);
	CHECK(mProbe->getRTSource());
	CHECK(mProbe->getRTSource()->getUid().compare("TestVideoSourceUid") == 0);
	CHECK(mProbe->getRTSource()->getName().compare("TestVideoSource") == 0);
}

TEST_CASE_METHOD(cxtest::ProbeFixture, "Probe: Use Default probe sector", "[unit][service][tracking][org.custus.core.tracking]")
{
	CHECK(mProbe->getSector());
	CHECK(mProbe->getProbeDefinition().getUid().compare(mDefaultProbeDefinitionUid) == 0);
	CHECK(cx::similar(mProbe->getProbeDefinition().getTemporalCalibration(), mDefaultTemporalCalibration));
}

TEST_CASE_METHOD(cxtest::ProbeFixture, "Probe: Use Custom probe sector", "[unit][service][tracking][org.custus.core.tracking]")
{
	mProbe->setProbeDefinition(this->createProbeDefinition());
	CHECK(mProbe->getSector(mProbeDefinitionUid));
	CHECK(mProbe->getProbeDefinition(mProbeDefinitionUid).getUid().compare(mProbeDefinitionUid) == 0);
	CHECK(cx::similar(mProbe->getProbeDefinition(mProbeDefinitionUid).getTemporalCalibration(), mTemporalCalibration));
}

TEST_CASE_METHOD(cxtest::ProbeFixture, "Probe: Set active stream to custom probe sector", "[unit][service][tracking][org.custus.core.tracking]")
{
	mProbe->setProbeDefinition(this->createProbeDefinition());
	CHECK(mProbe->getProbeDefinition().getUid().compare(mDefaultProbeDefinitionUid) == 0);

	mProbe->setActiveStream(mProbeDefinitionUid);
	CHECK(mProbe->getProbeDefinition().getUid().compare(mProbeDefinitionUid) == 0);
	CHECK(cx::similar(mProbe->getProbeDefinition().getTemporalCalibration(), mTemporalCalibration));

	mProbe->setActiveStream(mDefaultProbeDefinitionUid);
	CHECK(mProbe->getSector());
	CHECK(mProbe->getProbeDefinition().getUid().compare(mDefaultProbeDefinitionUid) == 0);
	CHECK(cx::similar(mProbe->getProbeDefinition().getTemporalCalibration(), mDefaultTemporalCalibration));
}

TEST_CASE_METHOD(cxtest::ProbeFixture, "Probe: Set active stream", "[unit][service][tracking][org.custus.core.tracking]")
{
	CHECK(mProbe->getActiveStream().compare(mDefaultProbeDefinitionUid) == 0);
	QString streamName = "TestStream";
	mProbe->setActiveStream(streamName);
	CHECK(mProbe->getActiveStream().compare(streamName) == 0);
	CHECK(mProbe->getProbeDefinition().getUid().compare(streamName) == 0);
}


TEST_CASE_METHOD(cxtest::ProbeFixture, "Probe: live probe definitions get the tool's calibration reference, recorded ones keep theirs", "[unit][service][tracking][org.custus.core.tracking]")
{
	// CustusX#78: a tool calibrated to the array center
	mProbe->setCalibrationReference(cx::ProbeDefinition::crARRAY_CENTER);
	CHECK(mProbe->getProbeDefinition().getCalibrationReference() == cx::ProbeDefinition::crARRAY_CENTER);

	cx::ProbeDefinition definition(cx::ProbeDefinition::tSECTOR);
	definition.setUid("stream");
	mProbe->setProbeDefinition(definition);
	CHECK(mProbe->getProbeDefinition("stream").getCalibrationReference() == cx::ProbeDefinition::crARRAY_CENTER);

	// A recording made while the tool was calibrated to the sector origin: its positions are relative to that
	mProbe->setRecordedProbeDefinition(definition);
	CHECK(mProbe->getProbeDefinition("stream").getCalibrationReference() == cx::ProbeDefinition::crSECTOR_ORIGIN);
	// Also when the recorded definition is changed later, e.g. resampled to the size of the played back frames
	cx::ProbeDefinition resampled = mProbe->getProbeDefinition("stream");
	resampled.setCalibrationReference(cx::ProbeDefinition::crARRAY_CENTER);// As if it was lost on the way
	mProbe->setProbeDefinition(resampled);
	CHECK(mProbe->getProbeDefinition("stream").getCalibrationReference() == cx::ProbeDefinition::crSECTOR_ORIGIN);
}
