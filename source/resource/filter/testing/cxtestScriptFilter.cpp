/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "catch.hpp"
#include <functional>
#include <memory>
#include <QDir>
#include <QElapsedTimer>
#include <QMutex>
#include <QThread>
#include "cxGenericScriptFilter.h"
#include "cxtestVisServices.h"
#include "cxProperty.h"
#include "cxLogger.h"
#include "cxSelectDataStringPropertyBase.h"
#include "cxDataLocations.h"
#include "cxtestPatientModelServiceMock.h"
#include "cxLogicManager.h"
#include "cxFileManagerServiceProxy.h"
#include "cxFilePathProperty.h"
#include "cxFilePreviewProperty.h"
#include "cxImage.h"
#include "cxSelectDataStringProperty.h"
#include "cxtestUtilities.h"
#include "cxRaidionics.h"

namespace cxtest
{
typedef std::shared_ptr<class TestGenericScriptFilter> TestGenericScriptFilterPtr;

class TestGenericScriptFilter : public cx::GenericScriptFilter
{
public:
	bool mGotOutput;
	TestGenericScriptFilter() :
		GenericScriptFilter(cx::VisServices::getNullObjects()),
		mGotOutput(false)
	{
		connect(this, &cx::GenericScriptFilter::scriptOutput, this, [this](const QString& line) { mCapturedLines << line; });
	}
	TestGenericScriptFilter(cx::VisServicesPtr services) :
		GenericScriptFilter(services),
		mGotOutput(false)
	{
		connect(this, &cx::GenericScriptFilter::scriptOutput, this, [this](const QString& line) { mCapturedLines << line; });
	}
	void testCreateOptions()
	{
		createOptions();
	}
	bool testRunCommandString(QString command)
	{
		return runCommandStringAndWait(command);
	}

	std::vector<cx::PropertyPtr> getOptionsAdapters()
	{
		return mOptionsAdapters;
	}
	bool testCreateProcess()
	{
		return createProcess();
	}
	bool testDeleteProcess()
	{
		return deleteProcess();
	}
	cx::ProcessWrapperPtr getProcessWrapper()
	{
		return mCommandLine;
	}
	qint64 getProcessId()
	{
		return mProcessId.loadAcquire();
	}
	void testFlushLineBuffer()
	{
		flushLineBuffer();
	}
	void connectTestSlotsAndTurnOffOtherReporting()
	{
		mCommandLine->turnOffReporting();
		disconnect(mCommandLine->getProcess(), &QProcess::readyRead, this, &cxtest::TestGenericScriptFilter::processReadyRead);
		connect(this->getProcessWrapper()->getProcess(), &QProcess::readyRead, this, &cxtest::TestGenericScriptFilter::testProcessReadyRead);
	}
	bool testReadGeneratedSegmentationFile()
	{
		QStringList meshOption = {"true"};
		QStringList volumeOption = {"true"};
		return readGeneratedSegmentationFiles(meshOption, volumeOption);
	}
	QString testColorForOrganType(QString outputClass)
	{
		return colorForOrganType(outputClass);
	}
	int testCountPlannedMeshes(QStringList createOutputMeshList)
	{
		return countPlannedMeshes(createOutputMeshList);
	}
	QStringList mCapturedLines;
	void testAppendToLineBuffer(QString data)
	{
		appendToLineBuffer(data);
	}
	QStringList testExtractCompleteLines(QString& buffer)
	{
		return extractCompleteLines(buffer);
	}

	void setTestScriptFile(bool useLungsFile = false)
	{
		QString filterScriptsPath = cx::DataLocations::getFilterScriptsPath();
		QString scriptFile = filterScriptsPath + "python_test.ini";
		if(useLungsFile)
			scriptFile = filterScriptsPath + "python_LungVessels.ini";
		CX_LOG_DEBUG() << "Using script file: " << scriptFile;

		mScriptFile->setValueFromVariant(scriptFile);
	}

	void setRaidionicsScriptFile()
	{
		QString scriptFile = cx::DataLocations::getFilterScriptsPath() + "raidionics_LungAll.ini";
		mScriptFile->setValueFromVariant(scriptFile);
	}

	void testSetupOutputColors(QStringList colorList)
	{
		setupOutputColors(colorList);
	}
	QList<QColor> getOutputColors()
	{
		return mOutputColors;
	}
	void addOutputClass(QString outputClass)
	{
		mOutputClasses << outputClass;
	}
	QColor testGetDefaultColor()
	{
		return getDefaultColor();
	}

	cx::ImagePtr getOutputImage()
	{
		return mOutputImage;
	}
	cx::SelectDataStringPropertyBasePtr getOutputMeshSelectMeshPtr()
	{
		return mOutputMeshSelectMeshPtr;
	}
	cx::CommandStringVariables testCreateCommandStringVariables(cx::ImagePtr input)
	{
		return createCommandStringVariables(input);
	}
	QString testStandardCommandString(cx::CommandStringVariables variables)
	{
		return standardCommandString(variables);
	}
	bool testIsUsingTotalSegmentatorEngine(cx::CommandStringVariables variables)
	{
		return (mScriptEngine == seTotalSegmentator);
	}

	bool testEnvironmentExist(QString environmentPath)
	{
		return environmentExist(environmentPath);
	}
	bool testCreateVirtualPythonEnvironment(QString environmentPath, QString requirementsPath)
	{
		return createVirtualPythonEnvironment(environmentPath, requirementsPath);
	}

	QString getParameterFilePath()
	{
		return mScriptFile->getEmbeddedPath().getAbsoluteFilepath();
	}
	QColor testCreateColor(QStringList color)
	{
		return createColor(color);
	}
	QString testGetEnvironmentBasePath(QString environmentPath)
	{
		return getEnvironmentBasePath(environmentPath);
	}
	QString testGetEnvironmentPath(cx::CommandStringVariables variables)
	{
		return getEnvironmentPath(variables);
	}
	QString testGetFixedEnvironmentSubdir()
	{
		return getFixedEnvironmentSubdir();
	}
	cx::FilePathPropertyPtr getScriptFile()
	{
		return mScriptFile;
	}
	SCRIPT_ENGINE getScriptEngine()
	{
		return mScriptEngine;
	}
	bool isUsingRaidionicsEngine()
	{
		return cx::GenericScriptFilter::isUsingRaidionicsEngine();
	}

public slots:
	void testProcessReadyRead()
	{
		mGotOutput = true;
		QString output = QString(this->getProcessWrapper()->getProcess()->readAllStandardOutput());
		if(output.size() == 0)
			mGotOutput = false;
		CX_LOG_DEBUG() << "cxtest::ProcessReadyRead: " << output;
	}
};

// Creates a (dummy) virtual environment while building the command string, like a first run with a missing venv
class TestGenericScriptFilterCreatingVenv : public TestGenericScriptFilter
{
public:
	bool mStopDuringVenvCreation = false;
	TestGenericScriptFilterCreatingVenv(cx::VisServicesPtr services) :
		TestGenericScriptFilter(services)
	{
	}
protected:
	QString createCommandString(cx::ImagePtr) override
	{
		if (mStopDuringVenvCreation)
		{
			this->requestStop();
		}
		this->createVenv("true", "");
		return "true";
	}
};

	void checkFilterInit(cx::FilterPtr filter, bool validInput = true, bool validOutput = true, bool print = false)
	{
		REQUIRE(filter);

		std::vector < cx::SelectDataStringPropertyBasePtr > input = filter->getInputTypes();
		std::vector < cx::SelectDataStringPropertyBasePtr > output = filter->getOutputTypes();
		std::vector<cx::PropertyPtr> options = filter->getOptions();
		CHECK(input.size() > 0);
		CHECK(output.size() > 0);
		CHECK(options.size() > 0);

		//if(!print)
		//	return;

		//TODO: Check if the if(print) statements below is nessecary or can be replaced by a return
		if(print) CX_LOG_DEBUG() << "input.size: " << input.size();
		for(unsigned i = 0; i < input.size(); ++i)
		{
			cx::SelectDataStringPropertyBasePtr property = input[i];
			if(print) CX_LOG_DEBUG() << property->getDisplayName() << ", " << property->getUid() << ", " << property->getValue();
			cx::DataPtr data = property->getData();
			if(validInput)
			{
				REQUIRE(data);
				if(print) CX_LOG_DEBUG() << data->getName();
			}
			else
				CHECK_FALSE(data);
		}

		if(print) CX_LOG_DEBUG() << "output.size: " << output.size();
		for(unsigned i = 0; i < output.size(); ++i)
		{
			cx::SelectDataStringPropertyBasePtr property = output[i];
			if(print) CX_LOG_DEBUG() << property->getDisplayName() << ", " << property->getUid() << ", " << property->getValue();
			cx::DataPtr data = property->getData();
			if(validOutput)
			{
				REQUIRE(data);
				if(print) CX_LOG_DEBUG() << data->getName();
			}
			else
				CHECK_FALSE(data);
		}

		if(print) CX_LOG_DEBUG() << "options.size: " << options.size();
		for(unsigned i = 0; i < options.size(); ++i)
		{
			cx::PropertyPtr property = options[i];
			if(print) CX_LOG_DEBUG() << property->getDisplayName() << ", " << property->getUid();// << ", " << property->getValue();
		}
	}

	cx::DataPtr getImportedTestData(cx::PatientModelServicePtr patient)
	{
		QString filename = cx::DataLocations::getTestDataPath()+ "/testing/DilationFilter/helix_seg.mhd";
		QString info;
		cx::DataPtr data = patient->importData(filename, info);
		REQUIRE(data);
		return data;
	}

	cx::DataPtr getImportedThoraxCT(cx::PatientModelServicePtr patient)
	{
		QString filename = cx::DataLocations::getTestDataPath()+ "/ThoraxCT/Patient_016/pat016.mhd";
		QString info;
		cx::DataPtr data = patient->importData(filename, info);
		REQUIRE(data);
		return data;
	}



	class TestRaidionics : public cx::Raidionics
	{
	public:
		static QString getTarget(cx::ORGAN_TYPE organType)
		{
			return cx::Raidionics::getTarget(organType);
		}

		static cx::ORGAN_TYPE getOrganType(QString target)
		{
			return cx::Raidionics::getOrganType(target);
		}
	};

} //cxtest

TEST_CASE("GenericScriptFilter: Create", "[unit]")
{
	bool debugOutput = false;
	bool validInput = false;
	bool validOutput = false;

	cxtest::TestVisServicesPtr dummyservices = cxtest::TestVisServices::create();

	cx::GenericScriptFilterPtr filter(new cx::GenericScriptFilter(dummyservices));
	cxtest::checkFilterInit(filter, validInput, validOutput, debugOutput);

	//Filter should fail with no input
	CHECK_FALSE(filter->execute());
	CHECK_FALSE(filter->postProcess());
}

//Used cxtestDilationFilter as example. Maybe possible to combine some code?
TEST_CASE("GenericScriptFilter: Set input and execute", "[unit][not_win64]")
{
	cx::LogicManager::initialize();
	cx::DataLocations::setTestMode();
	cx::VisServicesPtr services = cx::VisServices::create(cx::logicManager()->getPluginContext());

	cxtest::TestGenericScriptFilterPtr filter(new cxtest::TestGenericScriptFilter(services));
	cxtest::checkFilterInit(filter, false, false);
	cx::DataPtr data = cxtest::getImportedTestData(services->patient());

	//Set input
	std::vector < cx::SelectDataStringPropertyBasePtr > input = filter->getInputTypes();
	{
		INFO("Could not set input to the filter.");
		REQUIRE(input[0]->setValue(data->getUid()));
	}
	{
		INFO("The name of the input data is not as we requested.");
		REQUIRE(input[0]->getData()->getName() == "helix_seg");
	}

	filter->setTestScriptFile();

	cxtest::checkFilterInit(filter, true, false);

	// Execute
	{
		INFO("Preprocessing GenericScriptFilter failed.");
		REQUIRE(filter->preProcess());
	}
	{
		REQUIRE(filter->execute());
	}
	{
		INFO("Post processing data from GenericScriptFilter failed.");
		REQUIRE(filter->postProcess());
		cxtest::checkFilterInit(filter, true, true);
	}

	cx::LogicManager::shutdown();
}

#ifdef CX_CUSTUS_SINTEF
TEST_CASE("GenericScriptFilter: Set input and execute for machine learning", "[hide]")
{
	cx::LogicManager::initialize();
	cx::DataLocations::setTestMode();
	cx::VisServicesPtr services = cx::VisServices::create(cx::logicManager()->getPluginContext());

	cxtest::TestGenericScriptFilterPtr filter(new cxtest::TestGenericScriptFilter(services));
	cxtest::checkFilterInit(filter, false, false);
	cx::DataPtr data = cxtest::getImportedThoraxCT(services->patient());

	//Set input
	std::vector < cx::SelectDataStringPropertyBasePtr > input = filter->getInputTypes();
	{
		INFO("Could not set input to the filter.");
		REQUIRE(input[0]->setValue(data->getUid()));
	}
	{
		INFO("The name of the input data is not as we requested.");
		REQUIRE(input[0]->getData()->getName() == "pat016");
	}

	filter->setTestScriptFile(true);

	cxtest::checkFilterInit(filter, true, false);

	// Execute
	{
		INFO("Preprocessing GenericScriptFilter failed.");
		REQUIRE(filter->preProcess());
	}
	{
		REQUIRE(filter->execute());
	}
	{
		INFO("Post processing data from GenericScriptFilter failed.");
		REQUIRE(filter->postProcess());
		cxtest::checkFilterInit(filter, true, true);
	}

	cx::LogicManager::shutdown();
}
#endif

TEST_CASE("GenericScriptFilter: Detailed test of option adapters", "[unit]")
{
	cxtest::TestGenericScriptFilterPtr filter(new cxtest::TestGenericScriptFilter());

	filter->testCreateOptions();
	std::vector<cx::PropertyPtr> options = filter->getOptionsAdapters();
	CHECK(options.size() == 2);
	options = filter->getOptions();
	REQUIRE(options.size() == 2);

	cx::PropertyPtr option = options[0];
	REQUIRE(option->getUid() == "scriptSelector");
	cx::FilePathPropertyPtr scriptSelectorOption = std::dynamic_pointer_cast<cx::FilePathProperty>(option);
	REQUIRE(scriptSelectorOption);

	option = options[1];
	cx::FilePreviewPropertyPtr filePreviewOption = std::dynamic_pointer_cast<cx::FilePreviewProperty>(option);
	REQUIRE(scriptSelectorOption);
}

TEST_CASE("GenericScriptFilter: Test running of external process", "[unit]")
{
	cxtest::TestGenericScriptFilterPtr filter(new cxtest::TestGenericScriptFilter());

	QString invalidCommand("zzz");
	REQUIRE(filter->testCreateProcess());
	REQUIRE_FALSE(filter->testRunCommandString(invalidCommand));
	REQUIRE(filter->testDeleteProcess());

#ifdef CX_WINDOWS
	QString validCommand("cmd /c date /t");
#else
	QString validCommand("date");
#endif
	REQUIRE(filter->testCreateProcess());
	REQUIRE(filter->testRunCommandString(validCommand));
	REQUIRE(filter->testDeleteProcess());
}

TEST_CASE("GenericScriptFilter: Test ProcessWrapper simple usage", "[unit][not_win64]")
{
	QString command = QString("date");
	cx::ProcessWrapperPtr exe(new cx::ProcessWrapper("ScriptFilter"));
	exe->launch(command);
	REQUIRE(exe->waitForStarted());
	REQUIRE(exe->waitForFinished());
}

TEST_CASE("GenericScriptFilter: Get output from process", "[unit]")
{
	cxtest::TestGenericScriptFilterPtr filter(new cxtest::TestGenericScriptFilter());
#ifdef CX_WINDOWS
	QString validCommand("cmd /c echo test");
#else
	QString validCommand("echo  test");
#endif
	REQUIRE(filter->testCreateProcess());
	filter->connectTestSlotsAndTurnOffOtherReporting();
	REQUIRE(filter->testRunCommandString(validCommand));
	CHECK(filter->mGotOutput);
	REQUIRE(filter->testDeleteProcess());
}

namespace
{
class FunctionThread : public QThread
{
public:
	explicit FunctionThread(std::function<void()> function) : mFunction(function) {}
protected:
	void run() override
	{
		mFunction();
	}
private:
	std::function<void()> mFunction;
};
}

TEST_CASE("GenericScriptFilter: Script output is read on the worker thread running the script", "[unit][not_win64]")
{
	cxtest::TestGenericScriptFilterPtr filter(new cxtest::TestGenericScriptFilter());

	QMutex mutex;
	QStringList lines;
	QList<QThread*> outputThreads;
	QObject::connect(filter.get(), &cx::GenericScriptFilter::scriptOutput, [&](const QString& line)
	{
		QMutexLocker lock(&mutex);
		lines << line;
		outputThreads << QThread::currentThread();
	});

	bool created = false;
	bool ran = false;
	bool deleted = false;
	std::unique_ptr<FunctionThread> worker(new FunctionThread([&]()
	{
		created = filter->testCreateProcess();
		ran = filter->testRunCommandString("echo test");
		deleted = filter->testDeleteProcess();
	}));
	worker->start();
	bool finished = worker->wait(30000);
	if (!finished)
	{
		filter->requestStop();
		worker->wait();
	}
	REQUIRE(finished);

	CHECK(created);
	CHECK(ran);
	CHECK(deleted);
	QMutexLocker lock(&mutex);
	CHECK(lines.contains("test"));
	REQUIRE_FALSE(outputThreads.isEmpty());
	for (QThread* thread : outputThreads)
	{
		CHECK(thread == worker.get());
	}
}

TEST_CASE("GenericScriptFilter: flushLineBuffer() reports a final line without a trailing newline", "[unit]")
{
	cxtest::TestGenericScriptFilterPtr filter(new cxtest::TestGenericScriptFilter());

	filter->testAppendToLineBuffer("complete\npartial");
	CHECK(filter->mCapturedLines == QStringList({"complete"}));

	filter->testFlushLineBuffer();
	CHECK(filter->mCapturedLines == QStringList({"complete", "partial"}));

	filter->testFlushLineBuffer();
	CHECK(filter->mCapturedLines.size() == 2);
}

TEST_CASE("GenericScriptFilter: Script output without a trailing newline is not lost", "[unit][not_win64]")
{
	cxtest::TestGenericScriptFilterPtr filter(new cxtest::TestGenericScriptFilter());

	REQUIRE(filter->testCreateProcess());
	REQUIRE(filter->testRunCommandString("printf partial"));
	REQUIRE(filter->testDeleteProcess());

	CHECK(filter->mCapturedLines.contains("partial"));
}

namespace
{
std::shared_ptr<cxtest::TestGenericScriptFilterCreatingVenv> createPreprocessedFilterCreatingVenv(cx::VisServicesPtr services)
{
	std::shared_ptr<cxtest::TestGenericScriptFilterCreatingVenv> filter(new cxtest::TestGenericScriptFilterCreatingVenv(services));
	cxtest::checkFilterInit(filter, false, false);
	cx::DataPtr data = cxtest::getImportedTestData(services->patient());
	REQUIRE(filter->getInputTypes()[0]->setValue(data->getUid()));
	filter->setTestScriptFile();
	REQUIRE(filter->preProcess());
	return filter;
}
} // namespace

TEST_CASE("GenericScriptFilter: execute() runs the script after creating a virtual environment", "[unit][not_win64]")
{
	cx::LogicManager::initialize();
	cx::DataLocations::setTestMode();
	cx::VisServicesPtr services = cx::VisServices::create(cx::logicManager()->getPluginContext());

	std::shared_ptr<cxtest::TestGenericScriptFilterCreatingVenv> filter = createPreprocessedFilterCreatingVenv(services);
	CHECK(filter->execute());
	CHECK_FALSE(filter->getProcessWrapper());

	cx::LogicManager::shutdown();
}

TEST_CASE("GenericScriptFilter: execute() doesn't run the script if stopped while creating a virtual environment", "[unit][not_win64]")
{
	cx::LogicManager::initialize();
	cx::DataLocations::setTestMode();
	cx::VisServicesPtr services = cx::VisServices::create(cx::logicManager()->getPluginContext());

	std::shared_ptr<cxtest::TestGenericScriptFilterCreatingVenv> filter = createPreprocessedFilterCreatingVenv(services);
	filter->mStopDuringVenvCreation = true;
	CHECK_FALSE(filter->execute());
	CHECK_FALSE(filter->getProcessWrapper());

	filter->mStopDuringVenvCreation = false;
	CHECK(filter->execute());

	cx::LogicManager::shutdown();
}

TEST_CASE("GenericScriptFilter: execute() without input doesn't leave a process behind", "[unit]")
{
	cxtest::TestGenericScriptFilterPtr filter(new cxtest::TestGenericScriptFilter());

	CHECK_FALSE(filter->execute());
	CHECK_FALSE(filter->getProcessWrapper());
}

TEST_CASE("GenericScriptFilter: requestStop() stops a script running on the worker thread", "[unit][not_win64]")
{
	cxtest::TestGenericScriptFilterPtr filter(new cxtest::TestGenericScriptFilter());

	std::unique_ptr<FunctionThread> worker(new FunctionThread([&]()
	{
		filter->testCreateProcess();
		filter->testRunCommandString("sleep 30");
		filter->testDeleteProcess();
	}));
	worker->start();

	QElapsedTimer timer;
	timer.start();
	while (filter->getProcessId() == 0 && timer.elapsed() < 10000)
	{
		QThread::msleep(10);
	}
	CHECK(filter->getProcessId() > 0);

	filter->requestStop();
	bool finished = worker->wait(10000);
	if (!finished)
	{
		worker->wait();
	}

	CHECK(finished);
	CHECK(filter->getProcessId() == 0);
	CHECK_FALSE(filter->getProcessWrapper());
}

TEST_CASE("GenericScriptFilter: Read generated file fails with no input", "[unit]")
{
	cxtest::TestGenericScriptFilterPtr filter(new cxtest::TestGenericScriptFilter());
	REQUIRE_FALSE(filter->testReadGeneratedSegmentationFile());
}

TEST_CASE("GenericScriptFilter: Read generated file", "[unit][not_win64]")
{
	cx::LogicManager::initialize();
	cx::DataLocations::setTestMode();
	cx::VisServicesPtr services = cx::VisServices::create(cx::logicManager()->getPluginContext());

	cxtest::TestGenericScriptFilterPtr filter(new cxtest::TestGenericScriptFilter(services));
	cx::DataPtr data = cxtest::getImportedTestData(services->patient());
	REQUIRE(data);

	//Set input and create input variables
	std::vector < cx::SelectDataStringPropertyBasePtr > input = filter->getInputTypes();
	REQUIRE(input[0]->setValue(data->getUid()));

	//Create output variables
	std::vector < cx::SelectDataStringPropertyBasePtr > output = filter->getOutputTypes();
	REQUIRE(output.size() > 0);

	//Create options variables
	filter->getOptions();

	filter->setTestScriptFile();//Init with test ini file

	REQUIRE(filter->preProcess());
	REQUIRE(filter->execute());

	REQUIRE(filter->testReadGeneratedSegmentationFile());
	REQUIRE(filter->getOutputImage());
	//std::cout << "Image uid: " << filter->getOutputImage()->getUid() << std::endl;
	//std::cout << "Image name: " << filter->getOutputImage()->getName() << std::endl;
	REQUIRE(filter->getOutputMeshSelectMeshPtr());
	//std::cout << "Mesh uid: " << filter->getOutputMeshSelectMeshPtr()->getValue() << std::endl;

	cx::LogicManager::shutdown();
}

TEST_CASE("GenericScriptFilter: Set output colors", "[unit]")
{
	cxtest::TestGenericScriptFilterPtr filter(new cxtest::TestGenericScriptFilter());

	QColor defaultRedColor = filter->testGetDefaultColor();

	QStringList colorListWithError("0,0,255");
	QStringList colorListWithError2("0,0,255, 0, 0");
	QStringList colorList("0,0,255,255");
	QStringList colorListWithWhitespace("0	,0 ,255 ,255");
	QStringList colorListWithTwoColors;
	colorListWithTwoColors << colorList << "0, 255, 255, 255";

	//Test without input classes
	filter->testSetupOutputColors(colorListWithError);
	REQUIRE(filter->getOutputColors().size() == 1);
	CHECK_FALSE(filter->getOutputColors()[0] != defaultRedColor);
	filter->testSetupOutputColors(colorListWithError2);
	CHECK_FALSE(filter->getOutputColors()[0] != defaultRedColor);

	filter->testSetupOutputColors(colorList);
	CHECK(filter->getOutputColors()[0] != defaultRedColor);

	filter->testSetupOutputColors(colorListWithWhitespace);
	CHECK(filter->getOutputColors()[0] != defaultRedColor);

	//Test with an input class
	filter->addOutputClass(QString("testClass"));
	filter->testSetupOutputColors(colorListWithError);
	CHECK_FALSE(filter->getOutputColors()[0] != defaultRedColor);
	filter->testSetupOutputColors(colorList);
	CHECK(filter->getOutputColors()[0] != defaultRedColor);

	filter->testSetupOutputColors(colorListWithTwoColors);
	CHECK(filter->getOutputColors().size() == 1);

	//Test with two input classes
	filter->addOutputClass(QString("testClass2"));
	filter->testSetupOutputColors(colorListWithTwoColors);
	CHECK(filter->getOutputColors().size() == 2);
}

TEST_CASE("GenericScriptFilter: Read python_LungVessels.ini file", "[unit]")
{
	cx::LogicManager::initialize();
	cx::DataLocations::setTestMode();
	cx::VisServicesPtr services = cx::VisServices::create(cx::logicManager()->getPluginContext());

	cxtest::TestGenericScriptFilterPtr filter(new cxtest::TestGenericScriptFilter(services));

	//Create options variables. Needed before setting script file
	filter->getOptions();
	filter->setTestScriptFile(true);//Init with python_LungVessels.ini file

	cx::ImagePtr dummyImage = cxtest::Utilities::create3DImage();

	cx::CommandStringVariables variables = filter->testCreateCommandStringVariables(dummyImage);
	//CX_LOG_DEBUG() << "CommandStringVariables";
	//CX_LOG_DEBUG() << variables.inputFilePath;
	//CX_LOG_DEBUG() << variables.outputFilePath;
	//CX_LOG_DEBUG() << variables.envPath;
	//CX_LOG_DEBUG() << variables.scriptFilePath;
	//CX_LOG_DEBUG() << variables.cArguments;
	//CX_LOG_DEBUG() << variables.scriptEngine;
	//CX_LOG_DEBUG() << variables.model;

	//Assuming the variables in "python_LungVessels.ini" won't change in the future
	REQUIRE_FALSE(variables.inputFilePath.isEmpty());
	REQUIRE_FALSE(variables.outputFilePath.isEmpty());
	REQUIRE_FALSE(variables.envPath.isEmpty());
	REQUIRE_FALSE(variables.scriptFilePath.isEmpty());
	REQUIRE(variables.cArguments.isEmpty());
	REQUIRE(variables.scriptEngine == "TotalSegmentator");
	REQUIRE(variables.model.isEmpty());

	//CX_LOG_DEBUG() << "ParameterFilePath: " << filter->getParameterFilePath();
	REQUIRE(QFileInfo::exists(filter->getParameterFilePath()));

	cx::OutputVariables outputVariables = cx::OutputVariables(filter->getParameterFilePath());

	//CX_LOG_DEBUG() << "OutputVariables";
	//CX_LOG_DEBUG() << (outputVariables.mCreateOutputVolume);
	//CX_LOG_DEBUG() << (outputVariables.mCreateOutputMesh);
	//CX_LOG_DEBUG() << outputVariables.mOutputColorList.join(";");
	//CX_LOG_DEBUG() << outputVariables.mOutputClasses.join(";");

	//Assuming the variables in "python_LungVessels.ini" won't change in the future
	REQUIRE(outputVariables.mValid);
	REQUIRE(outputVariables.mCreateOutputVolumeList[0] == "false");
	REQUIRE(outputVariables.mCreateOutputMeshList[0] == "true");

	REQUIRE(outputVariables.mOutputClasses.size() == 2);
	REQUIRE(outputVariables.mOutputClasses[0] == "PulmonaryArteries");
	REQUIRE(outputVariables.mOutputClasses[1] == "PulmonaryVeins");


	//CX_LOG_DEBUG() << "testStandardCommandString: " << filter->testStandardCommandString(variables);
	REQUIRE_FALSE(filter->testStandardCommandString(variables).isEmpty());

	REQUIRE(filter->testIsUsingTotalSegmentatorEngine(variables));

	cx::LogicManager::shutdown();
}

TEST_CASE("GenericScriptFilter: Test environment", "[not_win64][hide]")
{
	cx::LogicManager::initialize();
	cx::DataLocations::setTestMode();
	cx::VisServicesPtr services = cx::VisServices::create(cx::logicManager()->getPluginContext());

	cxtest::TestGenericScriptFilterPtr filter(new cxtest::TestGenericScriptFilter(services));

	//Create options variables. Needed before setting script file
	filter->getOptions();
	filter->setTestScriptFile();//Use python_test.ini
	//filter->setTestScriptFile(true);//Init with python_LungVessels.ini file

	cx::ImagePtr dummyImage = cxtest::Utilities::create3DImage();

	cx::CommandStringVariables variables = filter->testCreateCommandStringVariables(dummyImage);
	CHECK(filter->testEnvironmentExist(filter->testGetEnvironmentPath(variables)));

	//filter->setTestScriptFile(true);//Init with python_LungVessels.ini file
	//variables = filter->testCreateCommandStringVariables(dummyImage);
	//CHECK(filter->testEnvironmentExist(filter->testGetEnvironmentPath(variables)));

	cx::LogicManager::shutdown();
}

TEST_CASE("Raidionics: init", "[unit]")
{
	cx::LogicManager::initialize();
	cx::DataLocations::setTestMode();
	cx::VisServicesPtr services = cx::VisServices::create(cx::logicManager()->getPluginContext());

	cxtest::TestGenericScriptFilterPtr filter(new cxtest::TestGenericScriptFilter(services));

	filter->getOptions();
	filter->setRaidionicsScriptFile();

	cx::ImagePtr dummyImage = cxtest::Utilities::create3DImage();

	REQUIRE(filter->getScriptFile());
	cx::CommandStringVariables variables = filter->testCreateCommandStringVariables(dummyImage);

	CHECK(filter->getScriptEngine() == cx::GenericScriptFilter::seRaidionics);

	QString parameterFilePath = filter->getScriptFile()->getEmbeddedPath().getAbsoluteFilepath();
	REQUIRE_FALSE(parameterFilePath.isEmpty());

	cx::OutputVariables outputVariables = cx::OutputVariables(parameterFilePath);

	cx::RaidionicsPtr raidionicsUtilities = cx::RaidionicsPtr(new cx::Raidionics(services, variables, outputVariables.mOutputClasses));

	REQUIRE(filter->isUsingRaidionicsEngine());

	QString command =  raidionicsUtilities->raidionicsCommandString();
	CHECK_FALSE(command.isEmpty());
	CHECK_FALSE(raidionicsUtilities->getOutputFolder().isEmpty());

	QString tempFolder = raidionicsUtilities->getTempFolder();
	CHECK_FALSE(tempFolder.isEmpty());

	QString iniFilePath = tempFolder + raidionicsUtilities->getIniFileName();
	QString jsonFilePath = tempFolder + raidionicsUtilities->getJsonFileName();
	CHECK(QFileInfo::exists(iniFilePath));
	CHECK(QFileInfo::exists(jsonFilePath));

	cx::LogicManager::shutdown();
}

TEST_CASE("Raidionics: target generation", "[unit]")
{
	cx::VisServicesPtr services = cx::VisServices::getNullObjects();
	cx::CommandStringVariables variables = cx::CommandStringVariables("", cx::ImagePtr());

	for(int i = cx::lmMEDIUM_ORGANS_MEDIASTINUM; i <= cx::lmCOUNT; ++i)
	{
		QStringList classes;
		classes << enum2string(cx::LUNG_MODELS(i));

		cx::RaidionicsPtr raidionicsUtilities = cx::RaidionicsPtr(new cx::Raidionics(services, variables, classes));

		QStringList outputClasses = raidionicsUtilities->expandOutputClasses(classes);

		if(i == cx::lmCOUNT || i == cx::lmPULMSYST_HEART)
			CHECK(outputClasses.size() == 1);
		else
			CHECK(outputClasses.size() > 1);
	}
}

TEST_CASE("GenericScriptFilter: Test color generation", "[unit]")
{
	cxtest::TestGenericScriptFilterPtr filter(new cxtest::TestGenericScriptFilter());

	QString testClass;
	QString colorUnknownClass;
	colorUnknownClass = filter->testColorForOrganType(testClass);
	CHECK_FALSE(colorUnknownClass.isEmpty());
	testClass = "not a correct class name";
	CHECK(filter->testColorForOrganType(testClass) == colorUnknownClass);

	QString testColor;
	for(int target = cx::otRAIDIONICS_BEGIN; target < cx::otRAIDIONICS_END; ++target)//Assumes continious numbers in enum
	{
		testColor = filter->testColorForOrganType(enum2string(cx::ORGAN_TYPE(target)));
		CHECK_FALSE(testColor.isEmpty());
		CHECK(testColor != colorUnknownClass);
	}

}

TEST_CASE("GenericScriptFilter: countPlannedMeshes()", "[unit]")
{
	cxtest::TestGenericScriptFilterPtr filter(new cxtest::TestGenericScriptFilter());

	CHECK(filter->testCountPlannedMeshes(QStringList() << "true") == 0);
	CHECK(filter->testCountPlannedMeshes(QStringList()) == 0);

	filter->addOutputClass("Liver");
	filter->addOutputClass("Pancreas");

	CHECK(filter->testCountPlannedMeshes(QStringList() << "true") == 2);

	CHECK(filter->testCountPlannedMeshes(QStringList() << "Liver") == 1);
	CHECK(filter->testCountPlannedMeshes(QStringList() << "Liver" << "Pancreas") == 2);
	CHECK(filter->testCountPlannedMeshes(QStringList() << "SomethingElse") == 0);
	CHECK(filter->testCountPlannedMeshes(QStringList()) == 0);
}

TEST_CASE("GenericScriptFilter: appendToLineBuffer() splits on carriage return as well as newline", "[unit]")
{
	cxtest::TestGenericScriptFilterPtr filter(new cxtest::TestGenericScriptFilter());

	filter->testAppendToLineBuffer("first\rsecond\rthird\n");
	REQUIRE(filter->mCapturedLines.size() == 3);
	CHECK(filter->mCapturedLines[0] == "first");
	CHECK(filter->mCapturedLines[1] == "second");
	CHECK(filter->mCapturedLines[2] == "third");
}

TEST_CASE("GenericScriptFilter: appendToLineBuffer() handles data arriving in separate chunks", "[unit]")
{
	cxtest::TestGenericScriptFilterPtr filter(new cxtest::TestGenericScriptFilter());

	filter->testAppendToLineBuffer("partial line, no terminator yet");
	CHECK(filter->mCapturedLines.isEmpty());

	filter->testAppendToLineBuffer(" - completed\r");
	REQUIRE(filter->mCapturedLines.size() == 1);
	CHECK(filter->mCapturedLines[0] == "partial line, no terminator yet - completed");
}

TEST_CASE("GenericScriptFilter: appendToLineBuffer() does not grow unbounded across many carriage returns", "[unit]")
{
	cxtest::TestGenericScriptFilterPtr filter(new cxtest::TestGenericScriptFilter());

	for (int i = 0; i < 5000; ++i)
		filter->testAppendToLineBuffer(QString("progress update %1\r").arg(i));

	CHECK(filter->mCapturedLines.size() == 5000);
	CHECK(filter->mCapturedLines.first() == "progress update 0");
	CHECK(filter->mCapturedLines.last() == "progress update 4999");
}

TEST_CASE("GenericScriptFilter: extractCompleteLines() handles many lines arriving in a single call efficiently", "[unit]")
{
	// Regression test for a real hang: a single QProcess::readyRead() burst
	// can contain many thousands of '\r'-delimited tqdm updates at once
	// (more likely the longer anything - e.g. a slow main-thread caller -
	// delays draining the process' output). An earlier implementation
	// re-scanned and re-copied the *entire remaining buffer* per line found
	// within one call - fine for a line or two, but quadratic for a large
	// burst like this one, which took minutes rather than the milliseconds
	// asserted below.
	//
	// Times extractCompleteLines() directly rather than the full
	// appendToLineBuffer(): the latter also logs and emits a signal for
	// every line, and for 50000 lines that console I/O dwarfs the
	// splitting cost itself, making the timing assertion fail/flake
	// regardless of how efficient the actual splitting algorithm is
	// (CustusX#46) - not what this test is meant to guard against.
	//
	// The threshold below is deliberately generous: on a shared/loaded CI
	// runner, wall-clock time for an O(n) operation can legitimately vary
	// by several times run to run with zero code change (CustusX#46 - this
	// exact test observed passing and failing across otherwise-identical
	// runs). The regression this guards against (the old quadratic
	// implementation) took *minutes* for 50000 lines, not a few seconds -
	// so a threshold this high still reliably distinguishes "fast O(n)"
	// from "broken O(n^2)" while tolerating normal CI variance.
	cxtest::TestGenericScriptFilterPtr filter(new cxtest::TestGenericScriptFilter());

	QString burst;
	const int lineCount = 50000;
	for (int i = 0; i < lineCount; ++i)
		burst += QString("progress update %1\r").arg(i);

	QElapsedTimer timer;
	timer.start();
	QStringList lines = filter->testExtractCompleteLines(burst);
	qint64 elapsedMs = timer.elapsed();

	CHECK(lines.size() == lineCount);
	CHECK(lines.first() == "progress update 0");
	CHECK(lines.last() == QString("progress update %1").arg(lineCount - 1));
	CHECK(elapsedMs < 15000);
}

TEST_CASE("Raidionics: target conversion", "[unit]")
{
	for(int target = cx::otRAIDIONICS_BEGIN; target < cx::otRAIDIONICS_END; ++target)
	{
		cx::ORGAN_TYPE organType = cx::ORGAN_TYPE(target);
		QString organTypeString = enum2string(cx::ORGAN_TYPE(target));
		QString targetString = cxtest::TestRaidionics::getTarget(organType);
		if(organType != cx::otSUBCLAVIAN_ARTERY)
			CHECK(organTypeString == targetString);
		else
			CHECK("SubCarArt" == targetString);

		cx::ORGAN_TYPE organTypeRaidionics = cxtest::TestRaidionics::getOrganType(organTypeString);
		CHECK(organTypeRaidionics == organType);
	}
}

#ifdef CX_CUSTUS_SINTEF
TEST_CASE("GenericScriptFilter: Create environment", "[not_win32][not_win64][hide]")
{
	cx::LogicManager::initialize();
	cx::DataLocations::setTestMode();
	cx::VisServicesPtr services = cx::VisServices::create(cx::logicManager()->getPluginContext());

	cxtest::TestGenericScriptFilterPtr filter(new cxtest::TestGenericScriptFilter(services));

	//Create options variables. Needed before setting script file
	filter->getOptions();
	filter->setTestScriptFile(true);//Init with python_LungVessels.ini file
	cx::ImagePtr dummyImage = cxtest::Utilities::create3DImage();
	cx::CommandStringVariables variables = filter->testCreateCommandStringVariables(dummyImage);

	QString requirementsPath = filter->testGetEnvironmentPath(variables);
	// Create new venv in the temptorary test folder instead of using path from ini-file.
	QString environmentPath = cx::DataLocations::getTestDataPath() + "/" + filter->testGetFixedEnvironmentSubdir();
	QString environmentBasePath = filter->testGetEnvironmentBasePath(environmentPath);
	requirementsPath = filter->testGetEnvironmentBasePath(requirementsPath);

	CX_LOG_DEBUG() << "Test environmentPath: " << environmentPath;
	CX_LOG_DEBUG() << "requirementsPath: " << requirementsPath;
	CX_LOG_DEBUG() << "environmentBasePath: " << environmentBasePath;

	requirementsPath = QFileInfo(requirementsPath).absolutePath();
	CX_LOG_DEBUG() << "Absolute requirementsPath: " << requirementsPath;

	REQUIRE(QFileInfo::exists(environmentBasePath));
	REQUIRE(QFileInfo::exists(requirementsPath));
	CHECK_FALSE(filter->testEnvironmentExist(environmentPath));

	CHECK(filter->testCreateVirtualPythonEnvironment(environmentPath, requirementsPath));
	CHECK(filter->testEnvironmentExist(environmentPath));

	QString venvPath = environmentBasePath + "venv";
	QDir dir(venvPath);
	CX_LOG_DEBUG() << "Going to delete newly created venv: " << dir.absolutePath();
	dir.removeRecursively();

	cx::LogicManager::shutdown();
}
#endif

TEST_CASE("GenericScriptFilter: the last lines of the error output", "[unit]")
{
	CHECK(cx::GenericScriptFilter::getLastLines("a\nb\nc\nd\n", 2) == "c\nd");
	CHECK(cx::GenericScriptFilter::getLastLines("a\nb", 5) == "a\nb");
	CHECK(cx::GenericScriptFilter::getLastLines("", 3).isEmpty());
}
