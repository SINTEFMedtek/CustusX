/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "cxDataBasicInfoWidget.h"

#include "cxLabeledLineEditWidget.h"
#include "cxLabeledComboBoxWidget.h"
#include <QTableWidget>

namespace cx
{

DataBasicInfoWidget::DataBasicInfoWidget(PatientModelServicePtr patientModelService, QWidget* parent) :
	InfoWidget(parent, "data_basic_info_widget", "Info")
{
	mParentFrameAdapter = StringPropertyParentFrame::New(patientModelService);
	mNameAdapter = StringPropertyDataNameEditable::New();
	mUidAdapter = StringPropertyDataUidEditable::New();

	int i = 0;
	new LabeledLineEditWidget(this, mUidAdapter, gridLayout, i++);
	new LabeledLineEditWidget(this, mNameAdapter, gridLayout, i++);
	new LabeledComboBoxWidget(this, mParentFrameAdapter, gridLayout, i++);
	mTableWidget->hide();
	this->addStretch();
}

void DataBasicInfoWidget::setData(DataPtr data)
{
	mParentFrameAdapter->setData(data);
	mNameAdapter->setData(data);
	mUidAdapter->setData(data);
}

} // namespace cx
