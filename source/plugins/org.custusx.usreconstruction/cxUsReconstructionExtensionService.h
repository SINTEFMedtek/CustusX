/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#ifndef CXUSRECONSTRUCTIONEXTENSIONSERVICE_H
#define CXUSRECONSTRUCTIONEXTENSIONSERVICE_H

#include "org_custusx_usreconstruction_Export.h"
#include <vector>
#include <QColor>
#include <QObject>
#include <QStringList>
#include "cxForwardDeclarations.h"
#include "cxUSFrameFilters.h"

class QWidget;

#define UsReconstructionExtensionService_iid "cx::UsReconstructionExtensionService"

namespace cx
{
struct USReconstructInputData;

/** \brief Adds outputs and a settings tab to the US reconstruction widget.
 *
 * The outputs are reconstructed from the recording that was selected in the UsReconstructionService
 * when the run started, after the US volumes.
 *
 * \ingroup org_custusx_usreconstruction
 */
class org_custusx_usreconstruction_EXPORT UsReconstructionExtensionService : public QObject
{
	Q_OBJECT
public:
	struct Output
	{
		QString mUid;
		QString mName;
		QString mHelp;
	};

	virtual ~UsReconstructionExtensionService() {}

	virtual QString getName() const = 0; ///< The name of the settings tab
	virtual std::vector<Output> getOutputs() const = 0;
	virtual QWidget* createSettingsWidget(QWidget* parent) = 0;
	virtual QWidget* createAcquisitionWidget(QWidget* parent) { Q_UNUSED(parent); return NULL; } ///< A widget for the US Acquisition widget, or NULL

	virtual bool start(QStringList outputUids, const USReconstructInputData& recording) = 0; ///< False if nothing was started. finished() is emitted when a started run ends.
	virtual void cancel() = 0;
	virtual bool isRunning() const = 0;

	virtual USFrameSelector getFrameSelector() const { return USFrameSelector(); } ///< Called in the main thread when a US reconstruction starts. Empty uses all frames
	virtual USColorFrameFilter createColorFrameFilter() const { return USColorFrameFilter(); } ///< Called in the main thread when a US reconstruction starts: a new filter for each, as it may learn from the frames. Empty changes nothing
	virtual QColor getDataColor(DataPtr data) const { Q_UNUSED(data); return QColor(); } ///< The color of data created by the extension, or an invalid color
	virtual void setDataColor(DataPtr data, QColor color) { Q_UNUSED(data); Q_UNUSED(color); }

signals:
	void progress(int done, int total);
	void statusChanged(QString text);
	void finished();
};

} // namespace cx

Q_DECLARE_INTERFACE(cx::UsReconstructionExtensionService, UsReconstructionExtensionService_iid)

#endif // CXUSRECONSTRUCTIONEXTENSIONSERVICE_H
