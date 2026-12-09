/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxGenericScriptFilter.h"

#include <algorithm>
#include <memory>
#include <QTimer>
#include <QFileInfo>
#include <QDir>
#include <QDirIterator>
#include <QTextStream>
#include <QMessageBox>
#include <QApplication>
#include <QMutexLocker>
#include <QtConcurrent/QtConcurrentRun>
#include <vtkImageData.h>
#include <vtkPolyData.h>
#ifndef CX_WINDOWS
#include <csignal>
#include <sys/types.h>
#endif //CX_WINDOWS

#include "cxSelectDataStringProperty.h"
#include "cxPatientModelService.h"
#include "cxViewService.h"

#include "cxUtilHelpers.h"
#include "cxStringHelpers.h"
#include "cxRegistrationTransform.h"
#include "cxStringProperty.h"
#include "cxDoubleProperty.h"
#include "cxBoolProperty.h"
#include "cxTypeConversions.h"
#include "cxImage.h"
#include "cxContourFilter.h"
#include "cxMesh.h"

#include "cxPatientModelService.h"
#include "cxFileManagerService.h"
#include "cxVolumeHelpers.h"
#include "cxVisServices.h"
#include "cxFilePreviewProperty.h"
#include "cxFilePathProperty.h"
#include "cxProfile.h"
#include "cxLogger.h"
#include "cxRaidionics.h"
#include "cxDataLocations.h"

namespace cx
{

CommandStringVariables::CommandStringVariables(QString parameterFilePath, ImagePtr input)
{
	// Parse .ini file
	QSettings settings(parameterFilePath, QSettings::IniFormat);
	settings.beginGroup("environment");
	envPath = settings.value("path").toString();
	settings.endGroup();
	settings.beginGroup("script");
	scriptFilePath = settings.value("path").toString();
	cArguments = settings.value("arguments").toString();
	scriptEngine = settings.value("engine").toString();
	model = settings.value("model").toString();
	settings.endGroup();
}

OutputVariables::OutputVariables()
{
}

OutputVariables::OutputVariables(QString parameterFilePath)
{
	mValid = true;
	// Parse .ini file
	QSettings settings(parameterFilePath, QSettings::IniFormat);
	settings.beginGroup("output");
	QString createOutputVolumeList = settings.value("volume").toString();
	mCreateOutputVolumeList = createOutputVolumeList.split(" ");
	QString createOutputMeshList = settings.value("mesh").toString();
	mCreateOutputMeshList = createOutputMeshList.split(" ");
	QString outputClass = settings.value("classes").toString();
	mOutputClasses = outputClass.split(" ");
	if(QFileInfo::exists(parameterFilePath)  && (mOutputClasses.isEmpty() || mOutputClasses[0].isEmpty()))
	{
		CX_LOG_DEBUG() << "OutputVariables::OutputVariables: Problem with file: " << parameterFilePath;
		CX_LOG_WARNING() << "OutputVariables::OutputVariables: Wrong formatting of class (should be separated with space): " << outputClass;
		mValid = false;
	}
	settings.endGroup();
}

GenericScriptFilter::GenericScriptFilter(VisServicesPtr services) :
	FilterImpl(services),
	mOutputChannelName("ExternalScript"),
	mCommandLine(NULL)
{
}

GenericScriptFilter::~GenericScriptFilter()
{
}

ProcessWrapperPtr GenericScriptFilter::getCommandLine()
{
	QMutexLocker lock(&mCommandLineMutex);
	return mCommandLine;
}

void GenericScriptFilter::setCommandLine(ProcessWrapperPtr commandLine)
{
	QMutexLocker lock(&mCommandLineMutex);
	mCommandLine = commandLine;
}

void GenericScriptFilter::processStateChanged()
{
	ProcessWrapperPtr commandLine = this->getCommandLine();
	if(!commandLine || !commandLine->getProcess())
	{
		//Seems like this slot may get called after mCommandLine process is deleted
		//CX_LOG_ERROR() << "GenericScriptFilter::processStateChanged: Process not existing!";
		return;
	}

	QProcess::ProcessState newState = commandLine->getProcess()->state();
	if (newState == QProcess::Running)
	{
//		CX_LOG_DEBUG() << "GenericScriptFilter process running";
		//emit started(0);
	}
	if (newState == QProcess::NotRunning)
	{
		CX_LOG_DEBUG() << "GenericScriptFilter process finished running";
		//emit finished();
	}
	if (newState == QProcess::Starting)
	{
		CX_LOG_DEBUG() << "GenericScriptFilter process starting";
	}
}

void GenericScriptFilter::processError(QProcess::ProcessError error)
{
	QString msg;
	msg += "GenericScriptFilter process reported an error: ";

	switch (error)
	{
	case QProcess::FailedToStart:
		msg += "Failed to start";
		break;
	case QProcess::Crashed:
		msg += "Crashed";
		break;
	case QProcess::Timedout:
		msg += "Timed out";
		break;
	case QProcess::WriteError:
		msg += "Write Error";
		break;
	case QProcess::ReadError:
		msg += "Read Error";
		break;
	case QProcess::UnknownError:
		msg += "Unknown Error";
		break;
	default:
		msg += "Invalid error";
	}

	reportError(msg);
}

void GenericScriptFilter::processReadyRead()
{
	ProcessWrapperPtr commandLine = this->getCommandLine();
	if(!commandLine || !commandLine->getProcess())
		return;

	this->appendToLineBuffer(QString(commandLine->getProcess()->readAllStandardOutput()));
}

QStringList GenericScriptFilter::extractCompleteLines(QString& buffer) const
{
	// Also split on '\r': tqdm-style progress output (as produced by
	// TotalSegmentator) only uses '\r', never '\n', until the whole
	// operation completes, so splitting on '\n' alone let the buffer
	// grow unbounded for the duration of such a run.
	//
	// Single pass, one trailing removal - not "re-scan the whole remaining
	// buffer for the next delimiter, then re-copy the whole remaining tail"
	// per line found. That combination is O(bufferSize * lineCount) for one
	// call: harmless for a line or two, but tqdm can flush thousands of
	// '\r' updates in one burst (worse the longer anything - e.g. a slow
	// caller of this event, or another main-thread call - delays draining
	// the process' output), at which point the old approach took minutes.
	QStringList lines;
	int lineStart = 0;
	int len = buffer.size();
	for (int pos = 0; pos < len; ++pos)
	{
		QChar c = buffer.at(pos);
		if (c != '\n' && c != '\r')
			continue;
		QString line = buffer.mid(lineStart, pos - lineStart).trimmed();
		if(!line.isEmpty())
			lines << line;
		lineStart = pos + 1;
	}
	buffer.remove(0, lineStart);
	return lines;
}

void GenericScriptFilter::appendToLineBuffer(const QString& newData)
{
	mLineBuffer += newData;
	for (const QString& line : extractCompleteLines(mLineBuffer))
	{
		this->reportLine(line);
	}
}

void GenericScriptFilter::flushLineBuffer()
{
	QString line = mLineBuffer.trimmed();
	mLineBuffer.clear();
	if (!line.isEmpty())
	{
		this->reportLine(line);
	}
}

void GenericScriptFilter::reportLine(const QString& line)
{
	if (mScriptOutputAsDebug)
	{
		CX_LOG_CHANNEL_DEBUG(mOutputChannelName) << line;
	}
	else
	{
		CX_LOG_CHANNEL_INFO(mOutputChannelName) << line;
	}
	emit scriptOutput(line);
}

void GenericScriptFilter::setScriptOutputAsDebug(bool debug)
{
	mScriptOutputAsDebug = debug;
}

QString GenericScriptFilter::getLastLines(QString text, int count)
{
	QStringList lines = text.split('\n');
	lines.removeAll(QString());
	return lines.mid(std::max(0, lines.size() - count)).join("\n");
}

void GenericScriptFilter::processReadyReadError()
{
	ProcessWrapperPtr commandLine = this->getCommandLine();
	if(!commandLine || !commandLine->getProcess())
		return;

	QProcess* process = commandLine->getProcess();
	QString errorOutput = QString(process->readAllStandardError());
	int keep = 4000;
	mErrorOutput = (mErrorOutput + errorOutput).right(keep);
	if (mScriptOutputAsDebug)
	{
		CX_LOG_CHANNEL_DEBUG(mOutputChannelName) << errorOutput;
	}
	else
	{
		CX_LOG_CHANNEL_ERROR(mOutputChannelName) << errorOutput;
	}
}

QString GenericScriptFilter::getName() const
{
	return "Script";
}

QString GenericScriptFilter::getType() const
{
	return "generic_script_filter";
}

QString GenericScriptFilter::getHelp() const
{
	return "<html>"
		   "<h3>Script.</h3>"
		   "<p>Support for calling external scripts from Custus"
		   "<p>Uses parameter file... "
		   "....</p>"
		   "</html>";
}

FilePathPropertyPtr GenericScriptFilter::getParameterFile(QDomElement root)
{
	QStringList paths;
	paths << DataLocations::getFilterScriptsPath();

	mScriptFile =  FilePathProperty::initialize("scriptSelector",
													"Select configuration file",
													"Select configuration file that specifies which script and parameters to use",
													"",//FilePath
													paths, //Catalog
													root);
	mScriptFile->setGroup("File");
	connect(mScriptFile.get(), &FilePathProperty::changed, this, &GenericScriptFilter::scriptFileChanged);
	return mScriptFile;
}

void GenericScriptFilter::setParameterFilePath(QString path)
{
	mScriptFile->setValue(path);
	this->scriptFileChanged();
}

FilePreviewPropertyPtr GenericScriptFilter::getIniFileOption(QDomElement root)
{
	QStringList paths;
	paths << DataLocations::getFilterScriptsPath();

	mScriptFilePreview = FilePreviewProperty::initialize("filename", "Filename",
											"Select a ini file for running command line script",
											mScriptFile->getValue(),
											paths,
											root);

	mScriptFilePreview->setGroup("File");
	this->scriptFileChanged();//Initialize with data from mScriptFile variable
	return mScriptFilePreview;
}

void GenericScriptFilter::createOptions()
{
	mOptionsAdapters.push_back(this->getParameterFile(mOptions));
	mOptionsAdapters.push_back(this->getIniFileOption(mOptions));

}

void GenericScriptFilter::scriptFileChanged()
{
	mScriptFilePreview->setValue(mScriptFile->getValue());

	QString parameterFilePath = mScriptFile->getEmbeddedPath().getAbsoluteFilepath();
	mOutputVariables = OutputVariables(parameterFilePath);
	mOutputClasses = mOutputVariables.mOutputClasses;
	mOutputColorList = mOutputVariables.mOutputColorList;
}

QString GenericScriptFilter::createCommandString(ImagePtr input)
{
	CommandStringVariables variables = createCommandStringVariables(input);
	QString command;
	switch (mScriptEngine)
	{
	case seStandard:
		return standardCommandString(variables);
		break;
	case seRaidionics:
		if(mRaidionicsUtilities)
			command =  mRaidionicsUtilities->raidionicsCommandString();
		else
			CX_LOG_ERROR() << "GenericScriptFilter::createCommandString: No mRaidionicsUtilities";
		createVirtualPythonEnvironment(variables.envPath, "", "cxCreateRaidionicsVenv.sh", command);
		return command;
		break;
	case seTotalSegmentator:
		command = standardCommandString(variables);
		createVirtualPythonEnvironment(variables.envPath, "TotalSegmentator", "", command);
		return command;
		break;
	default:
		CX_LOG_WARNING() << "Unknown Script engine: " << mScriptEngine << ". Using default setup";
		return standardCommandString(variables);
		break;
	}
}

CommandStringVariables GenericScriptFilter::createCommandStringVariables(ImagePtr input)
{
	if(!mScriptFile)
	{
		CX_LOG_ERROR() << "GenericScriptFilter::createCommandStringVariables: Got no mScriptFile";
		return CommandStringVariables("", input);
	}
	QString parameterFilePath = mScriptFile->getEmbeddedPath().getAbsoluteFilepath();
	CX_LOG_DEBUG() << "parameterFilePath: " << parameterFilePath;

	CommandStringVariables variables = CommandStringVariables(parameterFilePath, input);
	// Old style: relative path starting with ../..  → use as-is
	// New style: relative path to a venv (contains '/') → prepend virtualEnvironments path
	// System command (e.g. "python3 -u") or absolute path → use as-is
	QString envCommand = variables.envPath.split(" ")[0];
	bool isRelativeVenvPath = envCommand.contains("/") && !envCommand.startsWith("/") && !envCommand.startsWith("../");
	if (isRelativeVenvPath)
		variables.envPath = DataLocations::getVirtualEnvironmentsPath() + "/" + variables.envPath;

	variables.scriptFilePath = updateScriptFilePathIfWindows(variables.envPath, variables.scriptFilePath);
	if (!variables.scriptFilePath.startsWith("../.."))
		variables.scriptFilePath = findScriptFile(variables.scriptFilePath);

	variables.envPath = updateEnvPathIfWindows(variables.envPath);

	// Get paths
	variables.inputFilePath = getInputFilePath(input);
	variables.outputFilePath = getOutputFilePath(input);

	if (!mExtraCommandLineArguments.isEmpty())
		variables.cArguments = (variables.cArguments.isEmpty() ? QString() : variables.cArguments + " ") + mExtraCommandLineArguments;

	if(!setScriptEngine(variables))
	{
		CX_LOG_ERROR() << "GenericScriptFilter::createCommandStringVariables: Error setting up engine";
		return CommandStringVariables("", input);
	}
	return variables;
}

QString GenericScriptFilter::updateEnvPathIfWindows(QString envPath)
{
	QString retval = envPath;
#ifdef CX_WINDOWS
	retval = getEnvironmentBasePath(envPath);
	retval = retval + "/" + getFixedEnvironmentSubdirWindows();
#endif //CX_WINDOWS
	return retval;
}

QString GenericScriptFilter::updateScriptFilePathIfWindows(QString envPath, QString scriptFilePath)
{
	QString retval = scriptFilePath;
#ifdef CX_WINDOWS
	if (!scriptFilePath.endsWith(".py", Qt::CaseInsensitive))
	{
		QString commandFile = scriptFilePath.split("/").last();
		retval = getEnvironmentBasePath(envPath);
		retval = retval + "/Scripts/" + commandFile + ".exe";
	}

#endif //CX_WINDOWS
	return retval;
}

QString GenericScriptFilter::standardCommandString(CommandStringVariables variables)
{
	bool addInitialSpace = true;
	QString commandString = wrapStringInQuotes(variables.envPath);
	commandString.append(wrapStringInQuotes(findScriptFile(variables.scriptFilePath), addInitialSpace));
	commandString.append(wrapStringInQuotes(variables.inputFilePath, addInitialSpace));
	commandString.append(wrapStringInQuotes(variables.outputFilePath, addInitialSpace));
	commandString.append(wrapStringInQuotes(variables.cArguments, addInitialSpace));

	return commandString;
}

QString GenericScriptFilter::findScriptFile(QString path)
{
	//Look for script in virtual environments path first
	QDir venvPath(DataLocations::getVirtualEnvironmentsPath());
	if (venvPath.exists(path))
		return  venvPath.absoluteFilePath(path);

	QDir appDir(qApp->applicationDirPath());
	QDir scriptDir(getScriptPath());
	if(QFileInfo::exists(path))
		return path;
	if(appDir.exists(path))
		return path;//Don't change path if relative to application path
	if(scriptDir.exists(path))
		return  scriptDir.absoluteFilePath(path);

	CX_LOG_WARNING() << "Couldn't find script file: " << path;
	CX_LOG_WARNING() << "Looked in " << venvPath.path() << ", " << appDir.path() << " and: " << scriptDir.path();
	return path;
}

bool GenericScriptFilter::isUsingRaidionicsEngine()
{
	bool retval = mScriptEngine == seRaidionics;
	if(retval && !mRaidionicsUtilities)
		CX_LOG_ERROR() << "GenericScriptFilter::isUsingRaidionicsEngine: No mRaidionicsUtilities";
	return retval;
}

bool GenericScriptFilter::setScriptEngine(CommandStringVariables variables)
{
	if(QString::compare(variables.scriptEngine, "Raidionics", Qt::CaseInsensitive) == 0)
	{
		if(!this->initRaidionicsEngine(variables))
			return false;
		mScriptEngine = seRaidionics;
	}
	else if(QString::compare(variables.scriptEngine, "TotalSegmentator", Qt::CaseInsensitive) == 0)
		mScriptEngine = seTotalSegmentator;
	else
		mScriptEngine = seStandard;
	return true;
}

bool GenericScriptFilter::initRaidionicsEngine(CommandStringVariables variables)
{
	if(!mOutputVariables.mValid)
		return false;
	mRaidionicsUtilities = RaidionicsPtr(new Raidionics(mServices, variables, mOutputClasses));
	return true;
}

bool GenericScriptFilter::environmentExist(QString path)
{
	return QFileInfo::exists(path);
}

QString GenericScriptFilter::getEnvironmentPath(CommandStringVariables variables)
{
	QString envPath = variables.envPath;
	QString programPath = envPath.split(" ")[0];
	//CX_LOG_DEBUG() << "programPath: " << programPath;
	return programPath;
}

QString GenericScriptFilter::getEnvironmentBasePath(QString environmentPath)
{
	QString basePath = environmentPath.split(this->getFixedEnvironmentSubdir())[0];
	QDir dir(basePath);
	basePath = dir.absolutePath();
	
	if(!this->environmentExist(basePath))
		basePath = this->findRequirementsFileLocation(basePath);
	
	return basePath;
}

QString GenericScriptFilter::findRequirementsFileLocation(QString path)
{
	//CX_LOG_DEBUG() << "Search path: " << path;
	QString cdDown = "..\\";
	QStringList pathComponents = path.split(cdDown);
	if(pathComponents.size() == 1)
	{
		cdDown = "../";
		pathComponents = path.split(cdDown);
	}
	int numCdDown = 0;
	for(int i = 0; i < pathComponents.size(); ++i)
		if(pathComponents[i].isEmpty())
			++numCdDown;
	QString strippedPath;
	for(int i = 0; i < pathComponents.size(); ++i)
		if(!pathComponents[i].isEmpty())
			strippedPath = pathComponents[i] + "/";
	
	//Try both removing all "../", and adding some more
	QString tempPath = strippedPath + "requirements.txt";
	QString retval = path;
	for(int i = 0; i < 10; ++i)
	{
		//CX_LOG_DEBUG() << "check if path exists: " << tempPath;
		if(environmentExist(tempPath))
		{
			retval = tempPath;
			break;
		}
		tempPath = cdDown + tempPath;
	}
	//CX_LOG_DEBUG() << "tempPath: " << tempPath;
	//CX_LOG_DEBUG() << "retval: " << retval;
	
	return retval;
}

bool GenericScriptFilter::createVirtualPythonEnvironment(QString environmentPath, QString requirementsPath, QString createScript, QString command)
{
	if(createScript.isEmpty())
		createScript = "cxCreateVenv.sh";

	environmentPath = removeTrailingPythonVariable(environmentPath);

	//Automatically creating virtual environment is not implemented for Windows
	if(!this->environmentExist(environmentPath) || !this->isVirtualEnvironment(environmentPath))
	{
		CX_LOG_WARNING() << "Didn't find virtual environment. Trying to create: " << environmentPath;
		CX_LOG_WARNING() << "Admin password may be required for the command run below";
		QString basePath = this->getEnvironmentBasePath(environmentPath);
		if(!QDir(basePath).exists())
		{
			CX_LOG_DEBUG() << "Couldn't find: " << basePath << " - Creating";
			if(!QDir().mkpath(basePath))
			{
				CX_LOG_DEBUG() << "Can't create missing directory: " << basePath;
				return false;
			}
		}
		QString scriptPath = getScriptPath();
		QString createCommand = scriptPath+"/"+createScript+" " + basePath + " " + requirementsPath;
		bool retval = false;
		emit launchDialog(basePath, createCommand, command);

		return this->createVenv(createCommand, command);
	}
	else
	{
		//CX_LOG_DEBUG() << "Virtual environment existing: " << environmentPath;
	}
	return true;
}

void GenericScriptFilter::launchDialogSlot(QString venvPath, QString createCommand, QString command)
{
	showVenvInfoDialog(venvPath, createCommand);
}

bool GenericScriptFilter::createVenv(QString createCommand, QString command)
{
	if(!this->createProcess())
		return false;
	runCommandStringAndWait(createCommand);
	this->deleteProcess();
	return true;
}

bool GenericScriptFilter::showVenvInfoDialog(QString venvPath, QString createCommand)
{
//	CX_LOG_DEBUG() << "showVenvInfoDialog";
	QString messageText;
	messageText += "There is no virtual environment at: <br><code>" + venvPath + "</code><br><br>";
	messageText += "CustusX may try to create one, and this will probably require that an administrator password is entered in the command line";
//	messageText += "Running:<br>";
//	messageText += "<code>" + createCommand + "</code>";

	QMessageBox messageBox;
	messageBox.setWindowModality(Qt::WindowModal);
	messageBox.setTextFormat(Qt::RichText);
	messageBox.setText("Virtual environment missing");
	messageBox.setInformativeText(messageText);
//	messageBox.setStandardButtons(QMessageBox::Cancel| QMessageBox::Ok);
//	messageBox.setDefaultButton(QMessageBox::Ok);

	messageBox.exec();
	int result = messageBox.result();
	if (result == QMessageBox::Ok)
		return true;
	return false;
}

QString GenericScriptFilter::removeTrailingPythonVariable(QString environmentPath)
{
	//Only remove the possible trailing " -u" for now
	return environmentPath.split(" -u")[0];
}

bool GenericScriptFilter::isVirtualEnvironment(QString path)
{
	QString subdir = getFixedEnvironmentSubdir();
#ifdef CX_WINDOWS
	subdir = getFixedEnvironmentSubdirWindows();
#endif

	if(path.contains(subdir))
		return true;
	return false;
}

QString GenericScriptFilter::getFixedEnvironmentSubdir()
{
	QString retval("bin/python");
	return retval;
}

QString GenericScriptFilter::getFixedEnvironmentSubdirWindows()
{
	return "Scripts/python.exe";
}

QString GenericScriptFilter::getScriptPath()
{
	QString retval;

	QString parameterFilePath = mScriptFile->getEmbeddedPath().getAbsoluteFilepath();

	QSettings settings(parameterFilePath, QSettings::IniFormat);
	settings.beginGroup("script");
	QString scriptFilePath = settings.value("path").toString();//input instead?
	settings.endGroup();

	scriptFilePath.replace("./","/");

	retval = QFileInfo(parameterFilePath).absoluteDir().absolutePath()+QFileInfo(scriptFilePath).dir().path();
//	CX_LOG_DEBUG() << "Pyton script file path: " << retval;

	retval = QFileInfo(parameterFilePath).absoluteDir().absolutePath();
//	CX_LOG_DEBUG() << "Using ini file path as script path: " << retval;

	return retval;
}

QString GenericScriptFilter::getInputFilePath(ImagePtr input)
{
	QString inputFileName = input->getFilename();
	QString inputFilePath = mServices->patient()->getActivePatientFolder();
	inputFilePath.append("/" + inputFileName);
	return inputFilePath;
}

QString GenericScriptFilter::getOutputFilePath(ImagePtr input)
{
	QFileInfo fi(input->getFilename());
	QString outputFileName = fi.baseName();
	QString outputFilePath = mServices->patient()->getActivePatientFolder();
	CX_LOG_DEBUG() << "ActivePatientFolder (output): " << outputFilePath;
	QString parameterFilePath = mScriptFile->getEmbeddedPath().getAbsoluteFilepath();

	// Parse .ini file, get file_append
	QSettings settings(parameterFilePath, QSettings::IniFormat);
	settings.beginGroup("output");
	mResultFileEnding = settings.value("file_append","_copy.mhd").toString();
	//mOutoutOrgans = settings.value("organs").toString().split(",");
	settings.endGroup();

	outputFileName.append(mResultFileEnding);
	outputFilePath.append("/" + fi.path());
	outputFilePath.append("/" + outputFileName);
	//CX_LOG_DEBUG() << "outputFilePath: " << outputFilePath;

	return outputFilePath;
}

bool GenericScriptFilter::runCommandStringAndWait(QString command)
{
	CX_LOG_INFO() << "Command to run: " << command;

	ProcessWrapperPtr commandLine = this->getCommandLine();
	CX_ASSERT(commandLine)
	if(!commandLine)
		return false;

	bool success = commandLine->launch(command);
	if(success)
	{
		mProcessId.storeRelease(commandLine->getProcess()->processId());
		if (mStopRequested.loadAcquire())
		{
			this->requestStop();
		}
		bool finished = commandLine->waitForFinished(1000*60*30);//Wait at least 30 min
		mProcessId.storeRelease(0);
		return finished;
	}
	else
	{
		CX_LOG_WARNING() << "GenericScriptFilter::runCommandStringAndWait: Cannot start command!";
		return false;
	}
}

void GenericScriptFilter::setExtraCommandLineArguments(QString args)
{
	mExtraCommandLineArguments = args;
}

void GenericScriptFilter::setExtraEnvironmentVariable(QString name, QString value)
{
	mExtraEnvironmentVariables[name] = value;
}

void GenericScriptFilter::requestStop()
{
	// Recorded unconditionally (even if there turns out to be no process to
	// signal below) so execute() can tell a stopped run apart from a script
	// that happens to exit 0 on its own - see the exitCode() check there.
	mStopRequested.storeRelease(1);

	// Uses the PID rather than mCommandLine: holding a reference here could make
	// the main thread destroy the ProcessWrapper. QProcess::terminate() isn't
	// safe cross-thread either, so signal the process directly. POSIX only.
#ifndef CX_WINDOWS
	qint64 pid = mProcessId.loadAcquire();
	if (pid > 0)
		::kill(pid, SIGTERM);
#endif //CX_WINDOWS
}

void GenericScriptFilter::createInputTypes()
{
	SelectDataStringPropertyBasePtr temp;

	temp = StringPropertySelectImage::New(mServices->patient());
	temp->setValueName("Input");
	temp->setHelp("Select image input");
	mInputTypes.push_back(temp);
}

void GenericScriptFilter::createOutputTypes()
{
	mOutputImageSelectDataPtr = StringPropertySelectData::New(mServices->patient());
	mOutputImageSelectDataPtr->setValueName("Output");
	mOutputImageSelectDataPtr->setHelp("Output smoothed image");
	mOutputTypes.push_back(mOutputImageSelectDataPtr);

	mOutputMeshSelectMeshPtr = StringPropertySelectMesh::New(mServices->patient());
	mOutputMeshSelectMeshPtr->setValueName("Output Mesh");
	mOutputMeshSelectMeshPtr->setHelp("Output surface model");
	mOutputTypes.push_back(mOutputMeshSelectMeshPtr);

}

bool GenericScriptFilter::execute()
{
	ImagePtr input = this->getCopiedInputImage();
	// get output also?
	if (!input)
		return false;

	// A fresh run: any stop requested against a previous run no longer applies.
	mStopRequested.storeRelease(0);
	mErrorOutput.clear();

	// Parse .ini file, create command string to run. Done before createProcess(),
	// as creating a missing virtual environment runs (and deletes) its own process.
	QString command = this->createCommandString(input);
	if (mStopRequested.loadAcquire())
	{
		CX_LOG_INFO() << "GenericScriptFilter::execute: Script was stopped by the user.";
		return false;
	}

	if (!createProcess())
		return false;

	// Run command string on console
	bool retval = this->runCommandStringAndWait(command);
	ProcessWrapperPtr commandLine = this->getCommandLine();
	if(!commandLine)
	{
		reportError("GenericScriptFilter::execute: No process");
		return false;
	}
	if(!retval)
	{
		processError(commandLine->getProcess()->error());
	}
	else if (mStopRequested.loadAcquire())
	{
		// The script's own SIGTERM handler (see _process_utils.py) may exit
		// 0 on a requested stop, which would otherwise be indistinguishable
		// from a real, completed run - report it as neither success nor
		// error, just not-done.
		CX_LOG_INFO() << "GenericScriptFilter::execute: Script was stopped by the user.";
		retval = false;
	}
	else if (commandLine->getProcess()->exitCode() != 0)
	{
		// waitForFinished() only reports whether the process exited at all,
		// not whether it succeeded - a non-zero exit here (e.g. killed for
		// exceeding the memory limit, see _process_utils.py) otherwise
		// passes through silently, with no output files for
		// readGeneratedSegmentationFiles() to find.
		QString lastErrors = mScriptOutputAsDebug ? getLastLines(mErrorOutput, 10) : QString();
		reportError(QString("Script exited with an error (code %1) - see the log for the script's own output. "
		                     "This can happen if it was killed for exceeding the memory limit; try Fast mode, "
		                     "raising the memory limit in advanced options, or closing other applications.%2")
		            .arg(commandLine->getProcess()->exitCode())
		            .arg(lastErrors.isEmpty() ? QString() : "\nThe end of the script's error output:\n" + lastErrors));
		retval = false;
	}
	retval = retval & deleteProcess();

	return retval;
}

bool GenericScriptFilter::createProcess()
{
	mLineBuffer.clear();

	// Built up locally and only published via setCommandLine() once fully
	// configured, so requestStop() (main thread) never observes a
	// half-configured ProcessWrapper through mCommandLine.
	ProcessWrapperPtr commandLine = ProcessWrapperPtr(new cx::ProcessWrapper("ScriptFilter"));
	commandLine->turnOffReporting();//Handle output in this class instead

	// Merge channels to get all output in same channel in CustusX console
	commandLine->getProcess()->setProcessChannelMode(QProcess::MergedChannels);

	// Disable Python stdout buffering so output arrives in real time
	QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
	env.insert("PYTHONUNBUFFERED", "1");
	QMapIterator<QString, QString> extraEnv(mExtraEnvironmentVariables);
	while (extraEnv.hasNext())
	{
		extraEnv.next();
		env.insert(extraEnv.key(), extraEnv.value());
	}
	commandLine->getProcess()->setProcessEnvironment(env);

	// Direct connections: the process is owned and waited on by the worker thread running
	// execute(), and QProcess isn't thread-safe, so its output must be read on that thread too.
	connect(commandLine.get(), &ProcessWrapper::stateChanged, this, &GenericScriptFilter::processStateChanged, Qt::DirectConnection);
	/**************************************************************************
	* NB: For Python output to be written Python buffering must be turned off:
	* E.g. Use python -u
	**************************************************************************/
	//Show output from process
	connect(commandLine->getProcess(), &QProcess::readyRead, this, &GenericScriptFilter::processReadyRead, Qt::DirectConnection);

	this->setCommandLine(commandLine);
	return true;
}

bool GenericScriptFilter::deleteProcess()
{
	this->flushLineBuffer();
	disconnectProcess();
	CX_LOG_DEBUG() << "deleteProcess";
	if(this->getCommandLine())
	{
		CX_LOG_DEBUG() << "deleting";
		this->setCommandLine(ProcessWrapperPtr());
		return true;
	}
	return false;
}

bool GenericScriptFilter::disconnectProcess()
{
	CX_LOG_DEBUG() << "disconnectProcess";
	ProcessWrapperPtr commandLine = this->getCommandLine();
	if(commandLine)
	{
		CX_LOG_DEBUG() << "disconnecting";
		disconnect(commandLine.get(), &ProcessWrapper::stateChanged, this, &GenericScriptFilter::processStateChanged);
		disconnect(commandLine->getProcess(), &QProcess::readyRead, this, &GenericScriptFilter::processReadyRead);
		return true;
	}
	return false;
}

bool GenericScriptFilter::postProcess()
{
//	CX_LOG_DEBUG() << "postProcess";

	//TODO: Run postProcess in separate thread as well?
	//Need to put all postProcess code in a separate (worker) class and use moveToThread()
//	QThread* mPostprosessingThread = new QThread;

	this->setOutputClasses(mOutputClasses);
	this->setOutputColorsFromClasses();
	this->setContourFilteringFromClasses();

	return readGeneratedSegmentationFiles(mOutputVariables.mCreateOutputVolumeList, mOutputVariables.mCreateOutputMeshList);
}

void GenericScriptFilter::setOutputClasses(QStringList outputClasses)
{
	mOutputClasses = outputClasses;
	if(isUsingRaidionicsEngine())
		mOutputClasses = mRaidionicsUtilities->setOutputClasses(outputClasses);
}

void GenericScriptFilter::setOutputColorsFromClasses()
{
	mOutputColorList.clear();
	for(int i = 0; i < mOutputClasses.size(); ++i)
		mOutputColorList << this->colorForOrganType(mOutputClasses[i]);
	this->setupOutputColors(mOutputColorList);
}

void GenericScriptFilter::setContourFilteringFromClasses()
{
	mSmoothingSettings.clear();
	for(int i = 0; i < mOutputClasses.size(); ++i)
		mSmoothingSettings << this->contourFilterSettingForOrganType(mOutputClasses[i]);
}

QString GenericScriptFilter::colorForOrganType(QString outputClass)
{
	QString color = "255,0,0";

	ORGAN_TYPE target = Raidionics::getOrganType(outputClass);
	switch (target)
	{
	case otAIRWAYS:
		color = "254,175,180,43";break;
	case otLUNGS:
		color = "254,175,180,43";break;
	case otLYMPH_NODES:
		color = "0,255,0,255";break;
	case otTUMOR:
	case otNODULES:
		color = "255,255,0,255";break;
	case otVENA_CAVA:
		color = "153,153,255,255";break;
	case otAORTIC_ARCH:
		color = "255,127,127,255";break;
	case otASCENDING_AORTA:
		color = "255,127,127,255";break;
	case otDESCENDING_AORTA:
		color = "255,127,127,255";break;
	case otSPINE:
		color = "255,255,255,255";break;
	case otHEART:
		color = "254,128,204,128";break;
	case otBRACHIO_CEPHALIC_VEINS:
		color = "153,153,255,255";break;
	case otSUBCLAVIAN_ARTERY:
		color = "255,127,127,255";break;
	case otAZYGOS:
		color = "153,153,255,255";break;
	case otESOPHAGUS:
		color = "170,85,0,255";break;
	case otPULMONARY_ARTERIES:
		color = "255,127,127,255";break;
	case otPULMONARY_VEINS:
		color = "153,153,255,255";break;
	case otLOBE_LUL:
	case otLOBE_RUL:
		color = "255,117,117,100";break;
	case otLOBE_RML:
		color = "181,255,117,100";break;
	case otLOBE_LLL:
	case otLOBE_RLL:
		color = "117,186,255,100";break;
	case otLIVER:
		color = "165,42,42,100";break;
	case otPANCREAS:
		color = "230,200,130,100";break;
	case otLIVER_VESSELS:
		color = "220,20,60,100";break;
	case otLIVER_LESIONS:
		color = "255,140,0,100";break;
	case otLIVER_SEGMENT_1:
		color = "230,25,75,100";break;
	case otLIVER_SEGMENT_2:
		color = "60,180,75,100";break;
	case otLIVER_SEGMENT_3:
		color = "255,225,25,100";break;
	case otLIVER_SEGMENT_4:
		color = "0,130,200,100";break;
	case otLIVER_SEGMENT_5:
		color = "245,130,48,100";break;
	case otLIVER_SEGMENT_6:
		color = "145,30,180,100";break;
	case otLIVER_SEGMENT_7:
		color = "70,240,240,100";break;
	case otLIVER_SEGMENT_8:
		color = "240,50,230,100";break;

	default:
		CX_LOG_WARNING() << "GenericScriptFilter::colorForOrganType(): No color found for " << enum2string(target) << " (Converted from string: " << outputClass << "). Setting color to red";
		break;
	}
	return color;
}

int GenericScriptFilter::contourFilterSettingForOrganType(QString outputClass)
{
	int filtering = 1;

	ORGAN_TYPE target = Raidionics::getOrganType(outputClass);
	switch (target)
	{
	case otPULMONARY_ARTERIES:
	case otPULMONARY_VEINS:
	case otLIVER_VESSELS:
		filtering = 1;break;

	case otLYMPH_NODES:
	case otVENA_CAVA:
	case otAORTIC_ARCH:
	case otASCENDING_AORTA:
	case otDESCENDING_AORTA:
	case otSPINE:
	case otBRACHIO_CEPHALIC_VEINS:
	case otSUBCLAVIAN_ARTERY:
	case otAZYGOS:
	case otESOPHAGUS:
	case otLIVER_LESIONS:
		filtering = 2;break;

	case otLUNGS:
	case otHEART:
	case otLOBE_LUL:
	case otLOBE_RUL:
	case otLOBE_RML:
	case otLOBE_LLL:
	case otLOBE_RLL:
	case otLIVER:
	case otPANCREAS:
	case otLIVER_SEGMENT_1:
	case otLIVER_SEGMENT_2:
	case otLIVER_SEGMENT_3:
	case otLIVER_SEGMENT_4:
	case otLIVER_SEGMENT_5:
	case otLIVER_SEGMENT_6:
	case otLIVER_SEGMENT_7:
	case otLIVER_SEGMENT_8:
		filtering = 3;break;

	default:
		filtering = 1;break;
	}
	return filtering;
}

void GenericScriptFilter::setupOutputColors(QStringList colorList)
{
	mOutputColors.clear();
	int i=0;
	do
	{
		if (colorList.size() > i)
		{
			QStringList color = colorList[i].split(",");
			QColor addColor = createColor(color);
			mOutputColors.append(addColor);
		}
		else
		{
			QString outputClass("");
			if(mOutputClasses.size() >= i)
				outputClass = mOutputClasses[i];
			CX_LOG_WARNING() << "In GenericScriptFilter::setupOutputColors(): No color set in ini for " << outputClass << " file. Setting mesh color to red.";
			mOutputColors.append(getDefaultColor());
		}
	}
	while (++i < mOutputClasses.size());
}

QColor GenericScriptFilter::createColor(QStringList color)
{
	QColor retval;
	if (color.size() == 4)
		retval.setRgb(color[0].toDouble(), color[1].toDouble(), color[2].toDouble(), color[3].toDouble());
	if (!retval.isValid())
	{
		CX_LOG_WARNING() << "In GenericScriptFilter::createColor(): Invalid color set in ini file. Setting color to red.";
		retval = getDefaultColor();
	}
	return retval;
}

QColor GenericScriptFilter::getDefaultColor()
{
	QColor retval;
	retval.setNamedColor("red");
	return retval;
}

void GenericScriptFilter::createOutputMesh(QColor color, int smoothing)
{
	// Make contour of segmented volume
	vtkPolyDataPtr rawContour = contourFilter(smoothing);
	if (!rawContour || rawContour->GetNumberOfPolys() == 0)
	{
		CX_LOG_WARNING() << "GenericScriptFilter::createOutputMesh: " << mOutputImage->getName()
		                  << " segmented to an empty mesh (structure not present in this volume) - skipping.";
		return;
	}

	QString uidOutputMesh = mOutputImage->getUid() + "_mesh";
	QString nameOutputMesh = mOutputImage->getName();
	MeshPtr outputMesh = patientService()->createSpecificData<Mesh>(uidOutputMesh, nameOutputMesh);
	outputMesh->setVtkPolyData(rawContour);
	outputMesh->setColor(color);
	outputMesh->setOrganType(mOutputImage->getOrganType());
	patientService()->insertData(outputMesh);

	// Must parent to the actual input image, not mOutputImage: when volume
	// output is disabled (.ini "volume = false"), mOutputImage is never
	// inserted into the patient model, leaving a mesh parented to it with a
	// dangling, unresolvable parent frame.
	ImagePtr inputImage = this->getCopiedInputImage();
	outputMesh->get_rMd_History()->setRegistration(inputImage->get_rMd());
	outputMesh->get_rMd_History()->setParentSpace(inputImage->getUid());
	mServices->view()->autoShowData(outputMesh);

	mOutputMeshSelectMeshPtr->setValue(outputMesh->getUid());
}

vtkPolyDataPtr GenericScriptFilter::contourFilter(int smoothing)
{
	double threshold = 1; /// because the segmented image is 0..1
	bool reduceResoluion, applySmoothing, keepTopology;
	double decimation, numberOfIterations, passBand;

	switch(smoothing)
	{
		case 0:
			reduceResoluion = false;
			applySmoothing = false;
			keepTopology = true;
			decimation = 0;
			numberOfIterations = 0;
			passBand = 1;
			break;
		case 2:
			reduceResoluion = false;
			applySmoothing = true;
			keepTopology = false;
			decimation = 0.6;
			numberOfIterations = 30;
			passBand = 0.1;
			break;
		case 3:
			reduceResoluion = false;
			applySmoothing = true;
			keepTopology = false;
			decimation = 0.8;
			numberOfIterations = 30;
			passBand = 0.05;
			break;
		case 1:
		default:
			reduceResoluion = false;
			applySmoothing = true;
			keepTopology = true;
			decimation = 0.2;
			numberOfIterations = 15;
			passBand = 0.3;
			break;
	}
	// Runs on a worker thread: pure VTK/CPU work with no patient-model or
	// other main-thread-only state involved, unlike the surrounding code
	// (which creates Mesh/Image objects and inserts them into the patient
	// model, and must stay on the main thread).
	vtkImageDataPtr input = mOutputImage->getBaseVtkImageData();
	QFuture<vtkPolyDataPtr> future = QtConcurrent::run([=]() {
		return ContourFilter::execute(input, threshold, reduceResoluion, applySmoothing, keepTopology, decimation, numberOfIterations, passBand);
	});
	// A plain blocking wait, not a processEvents() polling loop: this runs
	// synchronously from postProcess() (main thread), and pumping the event
	// loop here would let other GUI actions (e.g. starting another filter
	// run) re-enter this filter's still-mid-postProcess() state.
	future.waitForFinished();
	vtkPolyDataPtr rawContour = future.result();

	return rawContour;
}

bool GenericScriptFilter::readGeneratedSegmentationFiles(QStringList createOutputVolumeList, QStringList createOutputMeshList)
{
	ImagePtr parentImage = this->getCopiedInputImage();
	if(!parentImage)
	{
		CX_LOG_WARNING() << "GenericScriptFilter::readGeneratedSegmentationFiles: No input image";
		return false;
	}

	QFileInfo fileInfoInput(parentImage->getFilename());
	QString inputFileName = fileInfoInput.baseName();
	QFileInfo outputFileInfo(inputFileName + mResultFileEnding);
	QString outputFilePath = mServices->patient()->getActivePatientFolder();
	QString outputDir(outputFilePath.append("/" + fileInfoInput.path()));
	QString outputFileNamesNoExtention = outputFileInfo.baseName();

	if(isUsingRaidionicsEngine())
	{
		inputFileName = mRaidionicsUtilities->getRadionicsInputFileName(inputFileName);
		outputDir = mRaidionicsUtilities->getOutputFolder();
	}
//	CX_LOG_DEBUG() << "readGeneratedSegmentationFiles outputDir: " << outputDir;
//	CX_LOG_DEBUG() << "readGeneratedSegmentationFiles outputFileNamesNoExtention: " << outputFileNamesNoExtention;

	int totalMeshCount = this->countPlannedMeshes(createOutputMeshList);
	int meshesCreated = 0;

	QDirIterator fileIterator(outputDir, QDir::Files);
	while (fileIterator.hasNext())
	{
		QString filePath = fileIterator.next();

		if(filePath.contains(outputFileNamesNoExtention) &&
				(filePath.contains(".mhd")) || (isUsingRaidionicsEngine() && filePath.contains(".nii")))
		{
			QFileInfo fileInfoOutput(filePath);
			QString uid = changeExtension(fileInfoOutput.fileName(), "");
			ImagePtr newImage = std::dynamic_pointer_cast<Image>(mServices->file()->load(uid, filePath));
			if(!newImage)
			{
				CX_LOG_WARNING() << "GenericScriptFilter::readGeneratedSegmentationFiles: No new image file created";
				continue;
			}

			mOutputImage = createDerivedImage(mServices->patient(),
												uid, createImageName(parentImage->getName(), filePath),
												newImage->getBaseVtkImageData(), parentImage);
			int classNumber = getClassNumber(filePath);
			ORGAN_TYPE organType = this->getOrganType(classNumber);
			mOutputImage->setOrganType(organType);

			if(inputFileName == fileInfoOutput.baseName() || inputFileName == QFileInfo(fileInfoOutput.baseName()).baseName())
			{
				CX_LOG_INFO() << "Skipping copy of input image: " << filePath;
				CX_LOG_INFO() << "Input image was: " << parentImage->getFilename();
				continue;//Skip input volume. The mesh creation of this takes a very long time
			}
			else
				CX_LOG_INFO() << "Importing: " << filePath << " (as organ type: " << enum2string(organType) << ")";

			if(!mOutputImage)
			{
				CX_LOG_WARNING() << "GenericScriptFilter::readGeneratedSegmentationFiles: Problem creating derived image";
				continue;
			}

			bool createOutputVolumeBool = false;
			if(createOutputVolumeList.size() > 0)
				createOutputVolumeBool = (createOutputVolumeList.at(0) == "true"); //if set to true in parameters file -> do it for all classes
			if(!createOutputVolumeBool)
				createOutputVolumeBool = createOutputVolumeList.contains(mOutputClasses.at(classNumber)); //only for the classes listed in the parameters file

			if(createOutputVolumeBool || (organType==otAIRWAYS))//Always create volume for Airways
				this->createOutputVolume();

			bool createOutputMesh = false;
			if(createOutputMeshList.size() > 0)
				createOutputMesh = (createOutputMeshList.at(0) == "true"); //if set to true in parameters file -> do it for all classes
			if(!createOutputMesh)
				createOutputMesh = createOutputMeshList.contains(mOutputClasses.at(classNumber)); //only for the classes listed in the parameters file

			int smoothing = 1;
			if(mSmoothingSettings.size() > classNumber)
				smoothing = mSmoothingSettings.at(classNumber);

			if(createOutputMesh && mOutputImage)
			{
				QColor outputColor = getDefaultColor();
				if(mOutputColors.size() > classNumber)
					outputColor = mOutputColors.at(classNumber);
				this->createOutputMesh(outputColor, smoothing);

				++meshesCreated;
				if (totalMeshCount > 0)
				{
					emit meshGenerationProgress(90 + 9 * meshesCreated / totalMeshCount);
					// This method runs synchronously on the main thread, so without
					// this the progress update above would not repaint until the
					// whole mesh-generation step has completed.
					qApp->processEvents();
				}
			}
			if(!isUsingRaidionicsEngine())
				this->deleteNotUsedFiles(filePath, createOutputVolumeBool);
		}
		else if(filePath.contains(outputFileNamesNoExtention) && filePath.contains(".vtk"))
		{
				QColor outputColor;
				if(mOutputColors.size() > 0)
					outputColor = mOutputColors[0];
				else
					outputColor = getDefaultColor();

				QString info;
				MeshPtr outputMesh = std::dynamic_pointer_cast<Mesh>(patientService()->importData(filePath, info));
				outputMesh->setColor(outputColor);
				mServices->view()->autoShowData(outputMesh);
				ImagePtr inputImage = this->getCopiedInputImage();
				if(inputImage)
					outputMesh->get_rMd_History()->setRegistration(inputImage->get_rMd());
		}
	}

	return true;
}

ORGAN_TYPE GenericScriptFilter::getOrganType(int classNumber)
{
	QString organTypeString = mOutputClasses[classNumber];
	ORGAN_TYPE organType = string2enum<ORGAN_TYPE>(organTypeString);
	if(organTypeString == "SubCarArt")
		organType = otSUBCLAVIAN_ARTERY;
	if(organType == otUNKNOWN || organType == organtypeCOUNT)
		CX_LOG_WARNING() << "GenericScriptFilter::getOrganType: Cannot find organ type: " << organTypeString;
	return organType;
}


int GenericScriptFilter::getClassNumber(QString filePath)
{
	int classNumber = 0;
	for(int i=0; i<mOutputClasses.size(); i++)
	{
		if(filePath.contains(mOutputClasses[i], Qt::CaseSensitive))
		{
			classNumber = i;
			break;
		}
	}
	return classNumber;
}

int GenericScriptFilter::countPlannedMeshes(QStringList createOutputMeshList) const
{
	// Mirrors the createOutputMesh boolean logic in readGeneratedSegmentationFiles():
	// either every class produces a mesh, or only the explicitly listed ones do.
	if (createOutputMeshList.size() > 0 && createOutputMeshList.at(0) == "true")
		return mOutputClasses.size();

	int count = 0;
	for (int i = 0; i < mOutputClasses.size(); ++i)
		if (createOutputMeshList.contains(mOutputClasses.at(i)))
			++count;
	return count;
}

QString GenericScriptFilter::createImageName(QString parentName, QString filePath)
{
	// mResultFileEnding still disambiguates output files on disk between
	// filters, but is not appended here since it would be redundant with
	// the output class name and leak into every derived mesh's name.
	QString retval = parentName;
	int classNumber = getClassNumber(filePath);
	if(mOutputClasses.size() > classNumber)
		retval = retval + QString("_") + mOutputClasses[classNumber];
	return retval;
}

void GenericScriptFilter::createOutputVolume()
{
	if(!mOutputImage)
		return;

	mOutputImage->setImageType(istSEGMENTATION);//Mark with correct type
	mOutputImage->resetTransferFunctions();//Reset transfer functions to get some useful values for visualization

	mServices->patient()->insertData(mOutputImage);
	mServices->view()->autoShowData(mOutputImage);

	mOutputImageSelectDataPtr->setValue(mOutputImage->getUid());
}

void GenericScriptFilter::deleteNotUsedFiles(QString fileNameMhd, bool createOutputVolume)
{
	//delete files not used anymore
	if (QFileInfo::exists(fileNameMhd) && !createOutputVolume)
		QFile(fileNameMhd).remove();

	QString fileNameRaw = fileNameMhd.left(fileNameMhd.lastIndexOf("."))+".raw";
	if (QFileInfo::exists(fileNameRaw) && !createOutputVolume)
		QFile(fileNameRaw).remove();

	QString fileNameNii = fileNameMhd.left(fileNameMhd.lastIndexOf("."))+".nii";
	if (QFileInfo::exists(fileNameNii))
		QFile(fileNameNii).remove();
}

} // namespace cx

