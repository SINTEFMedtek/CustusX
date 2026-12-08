/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#ifndef CXMESHPARTSWIDGET_H
#define CXMESHPARTSWIDGET_H

#include "cxGuiExport.h"

#include "cxBaseWidget.h"
#include "cxForwardDeclarations.h"
#include "cxVector3D.h"

class QHBoxLayout;
class QPushButton;
class QToolButton;

namespace cx
{
typedef std::shared_ptr<class SelectDataStringPropertyBase> SelectDataStringPropertyBasePtr;

/** \brief Keeps or removes the connected part of a mesh at a point, in a copy of the mesh.
 *
 * With the point picker on, the point clicked on the mesh in the 3D view is used, else the tip of the active tool.
 * The copy becomes the selected mesh.
 *
 * \ingroup cx_gui
 */
class cxGui_EXPORT MeshPartsWidget : public BaseWidget
{
	Q_OBJECT
public:
	MeshPartsWidget(SelectDataStringPropertyBasePtr meshSelector, VisServicesPtr services, QWidget* parent);
	MeshPtr keepPart(); ///< A copy of the mesh with only the part at the point, shown instead of the mesh. Null if no part is there
	MeshPtr removePart(); ///< A copy of the mesh without the part at the point, shown instead of the mesh. Null if no part is there

private:
	QHBoxLayout* createPointPickerLayout();
	QPushButton* createButton(QString text, QString objectName, QString toolTip);
	MeshPtr createPart(bool keep);
	Vector3D getPoint() const;
	void showInsteadOf(QString oldUid, QString newUid);
	void togglePointPicker(bool on);
	void updatePointPickerButton();

	SelectDataStringPropertyBasePtr mMeshSelector;
	VisServicesPtr mServices;
	QToolButton* mPointPickerButton;
};

} // namespace cx

#endif // CXMESHPARTSWIDGET_H
