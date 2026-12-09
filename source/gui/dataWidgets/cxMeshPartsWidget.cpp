/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "cxMeshPartsWidget.h"

#include <QLabel>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>
#include "cxLogger.h"
#include "cxMesh.h"
#include "cxMeshParts.h"
#include "cxPatientModelService.h"
#include "cxSelectDataStringProperty.h"
#include "cxSpaceProvider.h"
#include "cxTool.h"
#include "cxTrackingService.h"
#include "cxViewGroupData.h"
#include "cxViewService.h"
#include "cxVisServices.h"

namespace cx
{

namespace
{
const double kMaxDistance = 10;
}

MeshPartsWidget::MeshPartsWidget(SelectDataStringPropertyBasePtr meshSelector, VisServicesPtr services, QWidget* parent) :
	BaseWidget(parent, "mesh_parts_widget", "Parts"),
	mMeshSelector(meshSelector),
	mServices(services)
{
	this->setToolTip("Keep or remove the connected part of the mesh at a point");
	QVBoxLayout* layout = new QVBoxLayout(this);

	QLabel* help = new QLabel("Click a part of the mesh in the 3D view with the point picker, or point at it with a tool.", this);
	help->setWordWrap(true);
	layout->addWidget(help);
	layout->addLayout(this->createPointPickerLayout());
	QPushButton* keepButton = this->createButton("Keep part", "keepPart", "Create a copy of the mesh with only the part at the point.");
	connect(keepButton, &QPushButton::clicked, this, &MeshPartsWidget::keepPart);
	layout->addWidget(keepButton);
	QPushButton* removeButton = this->createButton("Remove part", "removePart", "Create a copy of the mesh without the part at the point.");
	connect(removeButton, &QPushButton::clicked, this, &MeshPartsWidget::removePart);
	layout->addWidget(removeButton);
	layout->addStretch();

	ViewGroupDataPtr group = mServices->view()->getGroup(0);
	if (group)
	{
		connect(group.get(), &ViewGroupData::optionsChanged, this, &MeshPartsWidget::updatePointPickerButton);
	}
	mPointPickerButton->setEnabled(bool(group));
	this->updatePointPickerButton();
}

QHBoxLayout* MeshPartsWidget::createPointPickerLayout()
{
	QHBoxLayout* retval = new QHBoxLayout;
	retval->addWidget(new QLabel("Point picker:", this));
	mPointPickerButton = new QToolButton(this);
	mPointPickerButton->setIcon(QIcon(":/icons/point_picker.png"));
	mPointPickerButton->setCheckable(true);
	mPointPickerButton->setToolTip("Activate the 3D Point Picker Probe");
	connect(mPointPickerButton, &QToolButton::toggled, this, &MeshPartsWidget::togglePointPicker);
	retval->addWidget(mPointPickerButton);
	retval->addStretch();
	return retval;
}

QPushButton* MeshPartsWidget::createButton(QString text, QString objectName, QString toolTip)
{
	QPushButton* retval = new QPushButton(text, this);
	retval->setObjectName(objectName);
	retval->setToolTip(toolTip + "\nThe copy is shown instead of the mesh.");
	return retval;
}

MeshPtr MeshPartsWidget::keepPart()
{
	return this->createPart(true);
}

MeshPtr MeshPartsWidget::removePart()
{
	return this->createPart(false);
}

MeshPtr MeshPartsWidget::createPart(bool keep)
{
	MeshPtr mesh = std::dynamic_pointer_cast<Mesh>(mMeshSelector->getData());
	MeshPtr retval = createMeshPart(mServices->patient(), mesh, this->getPoint(), keep, kMaxDistance);
	if (retval)
	{
		mServices->patient()->insertData(retval);
		this->showInsteadOf(mesh->getUid(), retval->getUid());
		mMeshSelector->setValue(retval->getUid());
		report("Created " + retval->getName());
	}
	else if (!mesh)
	{
		reportWarning("Mesh parts: select a mesh");
	}
	else
	{
		reportWarning(QString("Mesh parts: point at a part of the mesh, within %1 mm, that does not remove all of it").arg(kMaxDistance));
	}
	return retval;
}

Vector3D MeshPartsWidget::getPoint() const
{
	ViewGroupDataPtr group = mServices->view()->getGroup(0);
	ToolPtr manual = mServices->tracking()->getManualTool();
	Vector3D retval = mServices->spaceProvider()->getActiveToolTipPoint(CoordinateSystem(csREF), true);
	if (group && group->getOptions().mShowPointPickerProbe && manual)
	{
		Vector3D tip_pr = manual->get_prMt().coord(Vector3D(0, 0, manual->getTooltipOffset()));
		retval = mServices->patient()->get_rMpr().coord(tip_pr);
	}
	return retval;
}

void MeshPartsWidget::showInsteadOf(QString oldUid, QString newUid)
{
	bool shown = false;
	for (unsigned i = 0; i < mServices->view()->groupCount(); ++i)
	{
		ViewGroupDataPtr group = mServices->view()->getGroup(i);
		if (group && group->removeData(oldUid))
		{
			group->addData(newUid);
			shown = true;
		}
	}
	ViewGroupDataPtr active = mServices->view()->getActiveViewGroup();
	if (!shown && active)
	{
		active->addData(newUid);
	}
}

void MeshPartsWidget::togglePointPicker(bool on)
{
	ViewGroupDataPtr group = mServices->view()->getGroup(0);
	if (group && group->getOptions().mShowPointPickerProbe != on)
	{
		ViewGroupData::Options options = group->getOptions();
		options.mShowPointPickerProbe = on;
		group->setOptions(options);
	}
}

void MeshPartsWidget::updatePointPickerButton()
{
	ViewGroupDataPtr group = mServices->view()->getGroup(0);
	mPointPickerButton->setChecked(group && group->getOptions().mShowPointPickerProbe);
}

} // namespace cx
