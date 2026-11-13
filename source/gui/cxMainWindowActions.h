#ifndef CXMAINWINDOWACTIONS_H
#define CXMAINWINDOWACTIONS_H

#include "cxGuiExport.h"

#include <QObject>
#include <map>
#include <set>
#include <memory>

class QAction;
class QMenu;
class QActionGroup;
class QDockWidget;
class QScrollArea;
class QDir;

namespace cx
{
typedef std::shared_ptr<class VisServices> VisServicesPtr;
typedef std::shared_ptr<class ProcessWrapper> ProcessWrapperPtr;
typedef std::shared_ptr<class ScreenShotImageWriter> ScreenShotImageWriterPtr;

/**
 * Contains the actions previously located inside the
 * MainWindow. Intended to be used from MainWindow.
 *
 * \ingroup cx_gui
 */
class cxGui_EXPORT MainWindowActions : public QObject
{
	Q_OBJECT
public:
	MainWindowActions(VisServicesPtr services, QWidget* parent);
	QAction* getAction(QString uid);
	bool saveSessionAsNewPatient(); ///< Saves the data of a session without a patient in a new patient folder. False if cancelled or failed
	bool newPatient(QString folder); ///< Creates the patient in the folder, with the data added without a patient. False if no patient was created
	bool hasDataWithoutPatient() const; ///< Data loaded, or US recordings stored, without a patient. It is deleted when the application closes

private slots:
	// File menu
	void newPatientSlot(bool showDialog = true, bool useSimpleDialog = false); ///< Create new patient with directory structure
	void loadPatientFileSlot(bool useSimpleFileDialog = false);///< Load all application data from XML file
	void loadPatientFileCopySlot();///< Take a copy of the patient folder, and load all application data from XML file
	void savePatientFileSlot();///< Save all application data to XML file
	void clearPatientSlot();///< clear current patient (debug)
	//data menu
	void exportDataSlot();
	void importDataSlot(QString actionText = "AddMoreFilesButtonClickedAction"); ///< loads data(images) into the datamanager

	void togglePointPickerActionSlot();
	void updatePointPickerActionSlot();

	//tool menu
	void reconfigureTrackingSlot();///< Deconfigure tools, and start tracking again. Useful when changing tool configuration. (Run: deconfigure -> configure -> initialize -> start tracking)

	// help
	void onGotoDocumentation();

	// navigation
	void centerToImageCenterSlot();
	void centerToTooltipSlot();

	void updateTrackingActionSlot();
	void toggleTrackingSlot();
	void toggleStreamingSlot();
	void updateStreamingActionSlot();

	void shootScreen();
	void shootWindow();
	void recordFullscreen();
	void updateRecordFullscreenActionSlot();

	void onStartLogConsole();

private:
	VisServicesPtr mServices;
	void createActions();

	std::map<QString, QAction*> mActions;

	QAction* mShowPointPickerAction;
	QAction* mTrackingToolsAction; ///< action for asking the navigation system to start/stop tracking
	QAction* mStartStreamingAction; ///< start streaming of the default RT source.
	QAction* mRecordFullscreenStreamingAction;

	QString mLastImportDataFolder;
	ProcessWrapperPtr mLocalVideoServerProcess;
	ScreenShotImageWriterPtr mScreenShotWriter;

	void createPatientActions();
	void createTrackingActions();
	QString getPatientNameFromUser();
	QString getExistingSessionFolder();
	QWidget* parentWidget();
	void shootOneLayout(int index);
	QString getUserToSelectExistingPatient();
	QStringList getAllPatientsInProfile();

	template <class T>
	QAction* createAction(QString uid, QString text, QIcon icon,
											 QKeySequence shortcut, QString help,
						  T triggerSlot);
	QString selectNewPatientFolder(bool showDialog = true, QString patientName = "");
	void increasePatientNumber();
};

} // namespace cx


#endif // CXMAINWINDOWACTIONS_H
