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
#include "cxBrowserConfig.h"

class QCheckBox;
class QLabel;

namespace cx
{
class LayoutData;
class BrowserWidget;
}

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
	static std::vector<int> getVolumeGroups(const LayoutData& layout); ///< The view groups of the layout with 2D views, sorted
	static std::vector<int> getOverviewGroups(const LayoutData& layout); ///< The view groups of the layout with only 3D views
	static QString chooseLayout(int volumes); ///< A layout for this many volumes side by side, empty to keep the current
	static std::vector<int> assignViewGroups(int volumes, std::vector<int> groups); ///< The group of each volume, -1 when there are too few groups
	static bool isLiverSegment(MeshPtr mesh); ///< Couinaud segments are grouped in the list
	static bool isOverviewStructure(MeshPtr mesh); ///< Liver, pancreas and lesions, shown in 3D for side by side
	void present(std::vector<ImagePtr> volumes, bool deformed); ///< Side by side, with the deformed copies if deformed
	static std::vector<LiverExamEntry> chooseDefaultEntries(const std::vector<LiverExamEntry>& exam); ///< The CT the others are registered to, and the volumes that are not series of its exam or the CT of a PET
	static int findMainVolume(const std::vector<LiverExamEntry>& exam); ///< The CT with most volumes under it, the one the others are registered to, or -1
	static std::vector<std::vector<LiverExamEntry> > groupOverlays(const std::vector<LiverExamEntry>& exam, const std::vector<LiverExamEntry>& entries); ///< The entries of each view group, the main volume first: a PET is drawn on top of the volume it follows, last
	static std::vector<LiverExamEntry> findEntries(const std::vector<LiverExamEntry>& exam, const std::vector<DataPtr>& datas); ///< The entries the data belong to
	static bool isListed(DataPtr data); ///< CT, MR and PET volumes and the segmentations are listed
	static BrowserConfig createBrowserConfig(); ///< A simple Browser with the liver data and view group check boxes
	static DataPtr findCounterpart(DataPtr data, const LiverExamEntry& entry, bool deformed); ///< The same data in the original or deformed version, if any

private:
	std::vector<LiverExamEntry> getExam() const;
	void updateDeformedCheck();
	void setVersion(const LiverExamEntry& entry, bool deformed);
	void showAll(bool show);
	void showDeformed(bool deformed);
	void showSideBySide(std::vector<LiverExamEntry> selected);
	std::vector<LiverExamEntry> getSelectedEntries() const;
	std::vector<DataPtr> getVersionData(const LiverExamEntry& entry, bool deformed) const;
	void focusViewGroup(int index);
	std::vector<ViewGroupDataPtr> getGroupsShowing(QString uid) const;

	VisServicesPtr mServices;
	QLabel* mMessage;
	QCheckBox* mDeformedCheck;
	QCheckBox* mChooseLayout;
	QCheckBox* mDataText;
	BrowserWidget* mBrowser;
	std::map<QString, bool> mUseDeformed;
};

} /* namespace cx */

#endif /* CXLIVERVISIBILITYWIDGET_H_ */
