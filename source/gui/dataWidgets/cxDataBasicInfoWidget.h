/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#ifndef CXDATABASICINFOWIDGET_H
#define CXDATABASICINFOWIDGET_H

#include "cxGuiExport.h"
#include "cxInfoWidget.h"
#include "cxForwardDeclarations.h"
#include "cxDataInterface.h"

namespace cx
{

/**
 * Name, uid and parent frame of any data, like a tracked stream.
 *
 * \ingroup cxGUI
 */
class cxGui_EXPORT DataBasicInfoWidget : public InfoWidget
{
	Q_OBJECT

public:
	DataBasicInfoWidget(PatientModelServicePtr patientModelService, QWidget* parent);
	void setData(DataPtr data);

private:
	StringPropertyParentFramePtr mParentFrameAdapter;
	StringPropertyDataNameEditablePtr mNameAdapter;
	StringPropertyDataUidEditablePtr mUidAdapter;
};

} // namespace cx

#endif // CXDATABASICINFOWIDGET_H
