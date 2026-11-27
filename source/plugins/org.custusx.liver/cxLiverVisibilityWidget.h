/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#ifndef CXLIVERVISIBILITYWIDGET_H_
#define CXLIVERVISIBILITYWIDGET_H_

#include "org_custusx_liver_Export.h"
#include <map>
#include <vector>
#include <QPointer>
#include "cxBaseWidget.h"
#include "cxForwardDeclarations.h"

class QCheckBox;
class QLabel;
class QTreeWidget;
class QTreeWidgetItem;

namespace cx
{

/**
 * The volumes of a liver exam with their segmentations, and their deformed copies.
 *
 * \ingroup org_custusx_liver
 */
struct org_custusx_liver_EXPORT LiverExamEntry
{
	ImagePtr volume;
	std::vector<MeshPtr> meshes;
	ImagePtr deformed; ///< The deformed copy, if any
	std::vector<MeshPtr> deformedMeshes;
};

/**
 * Shows and hides the volumes of a liver exam and their segmentations in the
 * active view group, and switches between the original and deformed versions.
 *
 * \ingroup org_custusx_liver
 */
class org_custusx_liver_EXPORT LiverVisibilityWidget : public BaseWidget
{
	Q_OBJECT
public:
	explicit LiverVisibilityWidget(VisServicesPtr services, QWidget* parent = 0);
	virtual ~LiverVisibilityWidget();
	static QString getWidgetName();

	static std::vector<LiverExamEntry> buildExam(const std::map<QString, DataPtr>& datas); ///< CT first, then MR and the rest, each by name
	static QString getShortName(QString name, QString prefix); ///< The name without the volume name in front
	static DataPtr findCounterpart(DataPtr data, const LiverExamEntry& entry, bool deformed); ///< The same data in the original or deformed version, if any

private:
	void rebuild();
	void updateChecks();
	void connectToActiveGroup();
	void onItemChanged(QTreeWidgetItem* item);
	void setVersion(const LiverExamEntry& entry, bool deformed);
	void showAll(bool show);
	void showDeformed(bool deformed);
	QTreeWidgetItem* createItem(DataPtr data, QTreeWidgetItem* parent, QString prefix);
	ViewGroupDataPtr getActiveGroup() const;
	bool isShown(QString uid) const;

	VisServicesPtr mServices;
	QLabel* mViewGroupLabel;
	QCheckBox* mDeformedCheck;
	QTreeWidget* mTree;
	std::vector<LiverExamEntry> mExam;
	std::map<QString, bool> mUseDeformed;
	QPointer<QObject> mConnectedGroup;
	bool mUpdating = false;
};

} /* namespace cx */

#endif /* CXLIVERVISIBILITYWIDGET_H_ */
