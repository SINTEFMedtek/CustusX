/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxLiverVisibilityWidget.h"

#include <algorithm>
#include <QCheckBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include "cxVisServices.h"
#include "cxPatientModelService.h"
#include "cxViewService.h"
#include "cxViewGroupData.h"
#include "cxImage.h"
#include "cxMesh.h"
#include "cxLayoutData.h"
#include "cxLiverSegmentationWidget.h"
#include "cxSettings.h"
#include "cxLayoutRepository.h"
#include "cxBrowserWidget.h"
#include "cxNavigation.h"
#include "cxView.h"
#include <set>
#include <QTimer>
#include <vtkRenderer.h>

namespace cx
{

namespace
{
int modalityOrder(ImagePtr image)
{
	int retval = 2;
	if (image->getModality() == imCT)
	{
		retval = 0;
	}
	else if (image->getModality() == imMR)
	{
		retval = 1;
	}
	return retval;
}

std::vector<MeshPtr> findChildMeshes(const std::map<QString, DataPtr>& datas, ImagePtr image)
{
	std::vector<MeshPtr> retval;
	for (std::map<QString, DataPtr>::const_iterator iter = datas.begin(); iter != datas.end(); ++iter)
	{
		MeshPtr mesh = std::dynamic_pointer_cast<Mesh>(iter->second);
		if (mesh && image && (mesh->getParentSpace() == image->getUid()))
		{
			retval.push_back(mesh);
		}
	}
	std::sort(retval.begin(), retval.end(), [](const MeshPtr& a, const MeshPtr& b)
	{
		return QString::localeAwareCompare(a->getName(), b->getName()) < 0;
	});
	return retval;
}

void setShown(ViewGroupDataPtr group, const std::vector<DataPtr>& datas, bool show)
{
	for (const DataPtr& data : datas)
	{
		bool shown = false;
		for (const DataPtr& existing : (group ? group->getData() : std::vector<DataPtr>()))
		{
			shown = shown || (existing == data);
		}
		if (group && show && !shown)
		{
			group->addData(data->getUid());
		}
		else if (group && !show && shown)
		{
			group->removeData(data->getUid());
		}
	}
}

bool isCopyOf(QString copyUid, QString originalUid)
{
	return copyUid.startsWith(originalUid + "_nl");
}
}

LiverVisibilityWidget::LiverVisibilityWidget(VisServicesPtr services, QWidget* parent) :
	BaseWidget(parent, this->getWidgetName(), "Liver Visibility"),
	mServices(services)
{
	mMessage = new QLabel();
	mMessage->setWordWrap(true);
	QPushButton* sideBySideButton = new QPushButton("Side by side");
	sideBySideButton->setToolTip("Show each of the selected volumes, or the main volumes when none are selected, with its segmentations "
								 "in its own view group of the layout, the main CT first. A PET is shown on top of its CT");
	QPushButton* showAllButton = new QPushButton("Show all");
	showAllButton->setToolTip("Show the selected volumes, or the main volumes when none are selected, with their segmentations in the active view group");
	QPushButton* hideAllButton = new QPushButton("Hide all");
	hideAllButton->setToolTip("Hide all volumes and segmentations, also the other version, in all view groups");
	mChooseLayout = new QCheckBox("Choose layout");
	mChooseLayout->setToolTip("Side by side switches to 3D ACS x2 for two volumes, with the liver, pancreas and lesions of the first in 3D, "
							  "to ACS x3 for three volumes, and to ACS x4 for four or more");
	mChooseLayout->setChecked(settings()->value("Liver/chooseLayout", true).toBool());
	connect(mChooseLayout, &QCheckBox::toggled, this, [](bool on) { settings()->setValue("Liver/chooseLayout", on); });
	mDataText = new QCheckBox("Data names");
	mDataText->setToolTip("Show the names of the data in the views. The same as Show Data Text in the preferences");
	mDataText->setChecked(settings()->value("View/showDataText").toBool());
	connect(mDataText, &QCheckBox::toggled, this, [](bool on) { settings()->setValue("View/showDataText", on); });
	connect(settings(), &Settings::valueChangedFor, this, [this](QString key)
	{
		if (key == "View/showDataText")
		{
			mDataText->blockSignals(true);
			mDataText->setChecked(settings()->value("View/showDataText").toBool());
			mDataText->blockSignals(false);
		}
	});
	mDeformedCheck = new QCheckBox("Show deformed copies");
	mDeformedCheck->setToolTip("Show the deformed copy of each registered volume, with its segmentations, instead of the original");
	mBrowser = new BrowserWidget(this, mServices, createBrowserConfig());
	mBrowser->setToolTip("Check to show in a view group. Select volumes for Side by side and Show all");

	connect(sideBySideButton, &QPushButton::clicked, this, [this]() { this->showSideBySide(this->getSelectedEntries()); });
	connect(showAllButton, &QPushButton::clicked, this, [this]() { this->showAll(true); });
	connect(hideAllButton, &QPushButton::clicked, this, [this]() { this->showAll(false); });
	connect(mDeformedCheck, &QCheckBox::clicked, this, &LiverVisibilityWidget::showDeformed);
	connect(mServices->patient().get(), &PatientModelService::dataAddedOrRemoved, this, &LiverVisibilityWidget::updateDeformedCheck);

	QGridLayout* buttons = new QGridLayout();
	buttons->addWidget(sideBySideButton, 0, 0);
	buttons->addWidget(mChooseLayout, 0, 1);
	buttons->addWidget(showAllButton, 1, 0);
	buttons->addWidget(hideAllButton, 1, 1);
	buttons->setColumnStretch(2, 1);
	QVBoxLayout* layout = new QVBoxLayout(this);
	layout->addLayout(buttons);
	layout->addWidget(mDataText);
	layout->addWidget(mDeformedCheck);
	layout->addWidget(mBrowser, 1);
	layout->addWidget(mMessage);
	this->updateDeformedCheck();
}

BrowserConfig LiverVisibilityWidget::createBrowserConfig()
{
	BrowserConfig retval;
	retval.name = "liver_visibility_browser";
	retval.title = "Liver data";
	retval.dataOnly = true;
	retval.showProperties = false;
	retval.showSettings = false;
	retval.focusShortcut = false;
	retval.columns = QStringList() << "color" << "vg0" << "vg1" << "vg2" << "vg3" << "vg4";
	retval.dataFilter = [](DataPtr data) { return isListed(data); };
	retval.dataGroup = [](DataPtr data) { return isLiverSegment(std::dynamic_pointer_cast<Mesh>(data)) ? QString("Liver segments") : QString(); };
	return retval;
}

bool LiverVisibilityWidget::isListed(DataPtr data)
{
	ImagePtr image = std::dynamic_pointer_cast<Image>(data);
	bool isVolume = image && ((image->getModality() == imCT) || (image->getModality() == imMR) || (image->getModality() == imPET));
	return isVolume || bool(std::dynamic_pointer_cast<Mesh>(data));
}

std::vector<LiverExamEntry> LiverVisibilityWidget::getExam() const
{
	return buildExam(mServices->patient()->getDatas());
}

void LiverVisibilityWidget::updateDeformedCheck()
{
	bool anyDeformed = false;
	bool allDeformed = true;
	for (const LiverExamEntry& entry : this->getExam())
	{
		anyDeformed = anyDeformed || entry.deformed;
		allDeformed = allDeformed && (!entry.deformed || mUseDeformed[entry.volume->getUid()]);
	}
	mDeformedCheck->setEnabled(anyDeformed);
	mDeformedCheck->setChecked(anyDeformed && allDeformed);
}

LiverVisibilityWidget::~LiverVisibilityWidget()
{
}

QString LiverVisibilityWidget::getWidgetName()
{
	return "liver_visibility_widget";
}

std::vector<LiverExamEntry> LiverVisibilityWidget::buildExam(const std::map<QString, DataPtr>& datas)
{
	std::vector<ImagePtr> images;
	for (std::map<QString, DataPtr>::const_iterator iter = datas.begin(); iter != datas.end(); ++iter)
	{
		ImagePtr image = std::dynamic_pointer_cast<Image>(iter->second);
		bool copy = false;
		for (std::map<QString, DataPtr>::const_iterator other = datas.begin(); image && (other != datas.end()); ++other)
		{
			copy = copy || ((other->first != iter->first) && isCopyOf(iter->first, other->first));
		}
		if (image && !copy)
		{
			images.push_back(image);
		}
	}
	std::sort(images.begin(), images.end(), [](const ImagePtr& a, const ImagePtr& b)
	{
		return (modalityOrder(a) != modalityOrder(b)) ? (modalityOrder(a) < modalityOrder(b)) : (QString::localeAwareCompare(a->getName(), b->getName()) < 0);
	});
	std::vector<LiverExamEntry> retval;
	for (const ImagePtr& image : images)
	{
		LiverExamEntry entry;
		entry.volume = image;
		entry.meshes = findChildMeshes(datas, image);
		for (std::map<QString, DataPtr>::const_iterator iter = datas.begin(); iter != datas.end(); ++iter)
		{
			ImagePtr copy = std::dynamic_pointer_cast<Image>(iter->second);
			bool newer = copy && (!entry.deformed || (iter->first > entry.deformed->getUid()));
			entry.deformed = (newer && isCopyOf(iter->first, image->getUid())) ? copy : entry.deformed;
		}
		entry.deformedMeshes = findChildMeshes(datas, entry.deformed);
		retval.push_back(entry);
	}
	return retval;
}

DataPtr LiverVisibilityWidget::findCounterpart(DataPtr data, const LiverExamEntry& entry, bool deformed)
{
	DataPtr retval;
	bool isVolume = data && ((data == entry.volume) || (data == entry.deformed));
	if (isVolume)
	{
		retval = deformed ? DataPtr(entry.deformed) : DataPtr(entry.volume);
	}
	const std::vector<MeshPtr>& candidates = deformed ? entry.deformedMeshes : entry.meshes;
	for (const MeshPtr& mesh : candidates)
	{
		bool same = data && ((mesh == data) || isCopyOf(mesh->getUid(), data->getUid()) || isCopyOf(data->getUid(), mesh->getUid()));
		retval = (!isVolume && same) ? DataPtr(mesh) : retval;
	}
	return retval;
}

std::vector<ViewGroupDataPtr> LiverVisibilityWidget::getGroupsShowing(QString uid) const
{
	std::vector<ViewGroupDataPtr> retval;
	for (unsigned i = 0; i < mServices->view()->groupCount(); ++i)
	{
		ViewGroupDataPtr group = mServices->view()->getGroup(i);
		std::vector<DataPtr> shown = group ? group->getData() : std::vector<DataPtr>();
		bool found = false;
		for (const DataPtr& data : shown)
		{
			found = found || (data && (data->getUid() == uid));
		}
		if (found)
		{
			retval.push_back(group);
		}
	}
	return retval;
}

bool LiverVisibilityWidget::isLiverSegment(MeshPtr mesh)
{
	return mesh && LiverSegmentationWidget::organTypesFor(LiverSegmentationWidget::fkLiverSegments).contains(mesh->getOrganType());
}

bool LiverVisibilityWidget::isOverviewStructure(MeshPtr mesh)
{
	ORGAN_TYPE type = mesh ? mesh->getOrganType() : otUNKNOWN;
	return (type == otLIVER) || (type == otPANCREAS) || (type == otLIVER_LESIONS);
}

void LiverVisibilityWidget::setVersion(const LiverExamEntry& entry, bool deformed)
{
	std::vector<DataPtr> current;
	current.push_back(entry.volume);
	current.insert(current.end(), entry.meshes.begin(), entry.meshes.end());
	if (entry.deformed)
	{
		current.push_back(entry.deformed);
		current.insert(current.end(), entry.deformedMeshes.begin(), entry.deformedMeshes.end());
	}
	for (const DataPtr& data : current)
	{
		DataPtr counterpart = findCounterpart(data, entry, deformed);
		std::vector<ViewGroupDataPtr> groups = (counterpart && (counterpart != data)) ? this->getGroupsShowing(data->getUid()) : std::vector<ViewGroupDataPtr>();
		for (const ViewGroupDataPtr& group : groups)
		{
			group->removeData(data->getUid());
			group->addData(counterpart->getUid());
		}
	}
	mUseDeformed[entry.volume->getUid()] = deformed;
}

std::vector<DataPtr> LiverVisibilityWidget::getVersionData(const LiverExamEntry& entry, bool deformed) const
{
	std::vector<DataPtr> retval;
	if (deformed && entry.deformed)
	{
		retval.push_back(entry.deformed);
		retval.insert(retval.end(), entry.deformedMeshes.begin(), entry.deformedMeshes.end());
	}
	else if (!deformed)
	{
		retval.push_back(entry.volume);
		retval.insert(retval.end(), entry.meshes.begin(), entry.meshes.end());
	}
	return retval;
}

std::vector<LiverExamEntry> LiverVisibilityWidget::findEntries(const std::vector<LiverExamEntry>& exam, const std::vector<DataPtr>& datas)
{
	std::vector<LiverExamEntry> retval;
	for (const LiverExamEntry& entry : exam)
	{
		std::vector<DataPtr> members = {entry.volume, entry.deformed};
		members.insert(members.end(), entry.meshes.begin(), entry.meshes.end());
		members.insert(members.end(), entry.deformedMeshes.begin(), entry.deformedMeshes.end());
		bool found = false;
		for (const DataPtr& data : datas)
		{
			found = found || (data && (std::find(members.begin(), members.end(), data) != members.end()));
		}
		if (found)
		{
			retval.push_back(entry);
		}
	}
	return retval;
}

std::vector<LiverExamEntry> LiverVisibilityWidget::getSelectedEntries() const
{
	std::vector<LiverExamEntry> exam = this->getExam();
	std::vector<LiverExamEntry> retval = findEntries(exam, mBrowser->getSelectedData());
	return retval.empty() ? chooseDefaultEntries(exam) : retval;
}

int LiverVisibilityWidget::findMainVolume(const std::vector<LiverExamEntry>& exam)
{
	std::map<QString, int> children;
	for (const LiverExamEntry& entry : exam)
	{
		children[entry.volume->getParentSpace()] += 1;
	}
	int retval = -1;
	for (unsigned i = 0; i < exam.size(); ++i)
	{
		bool isCt = exam[i].volume->getModality() == imCT;
		bool more = (retval < 0) || (children[exam[i].volume->getUid()] > children[exam[retval].volume->getUid()]);
		retval = (isCt && more) ? int(i) : retval;
	}
	return retval;
}

std::vector<LiverExamEntry> LiverVisibilityWidget::chooseDefaultEntries(const std::vector<LiverExamEntry>& exam)
{
	int main = findMainVolume(exam);
	std::vector<LiverExamEntry> retval;
	if (main >= 0)
	{
		retval.push_back(exam[main]);
	}
	QString mainFrame = (main >= 0) ? exam[main].volume->getDicomFrameOfReferenceUid() : QString();
	for (unsigned i = 0; i < exam.size(); ++i)
	{
		bool sameExam = (exam[i].volume->getModality() == imCT) && !mainFrame.isEmpty() && (exam[i].volume->getDicomFrameOfReferenceUid() == mainFrame);
		bool petCt = exam[i].volume->getImageType() == istPET_CT;
		if ((int(i) != main) && !sameExam && !petCt)
		{
			retval.push_back(exam[i]);
		}
	}
	return retval;
}

std::vector<int> LiverVisibilityWidget::getVolumeGroups(const LayoutData& layout)
{
	std::set<int> groups;
	for (LayoutData::const_iterator iter = layout.begin(); iter != layout.end(); ++iter)
	{
		if ((iter->mGroup >= 0) && (iter->mType != View::VIEW_3D))
		{
			groups.insert(iter->mGroup);
		}
	}
	return std::vector<int>(groups.begin(), groups.end());
}

std::vector<int> LiverVisibilityWidget::getOverviewGroups(const LayoutData& layout)
{
	std::vector<int> volumeGroups = getVolumeGroups(layout);
	std::set<int> groups;
	for (LayoutData::const_iterator iter = layout.begin(); iter != layout.end(); ++iter)
	{
		bool onlyThreeD = std::find(volumeGroups.begin(), volumeGroups.end(), iter->mGroup) == volumeGroups.end();
		if ((iter->mGroup >= 0) && onlyThreeD)
		{
			groups.insert(iter->mGroup);
		}
	}
	return std::vector<int>(groups.begin(), groups.end());
}

QString LiverVisibilityWidget::chooseLayout(int volumes)
{
	QString retval;
	if (volumes == 2)
	{
		retval = "LAYOUT_ORTHOGONAL_3DACS_x2";
	}
	else if (volumes == 3)
	{
		retval = "LAYOUT_ORTHOGONAL_3DACS_x3";
	}
	else if (volumes > 3)
	{
		retval = "LAYOUT_ORTHOGONAL_ACS_x4";
	}
	return retval;
}

std::vector<int> LiverVisibilityWidget::assignViewGroups(int volumes, std::vector<int> groups)
{
	std::vector<int> retval;
	for (int i = 0; i < volumes; ++i)
	{
		retval.push_back((i < int(groups.size())) ? groups[i] : -1);
	}
	return retval;
}

void LiverVisibilityWidget::focusViewGroup(int index)
{
	ViewServicePtr view = mServices->view();
	NavigationPtr navigation = view->getNavigation(index);
	if (navigation)
	{
		navigation->centerToDataInViewGroup(view->getGroup(index));
	}
	QTimer::singleShot(0, this, [view, index]()
	{
		ViewPtr view3D = view->get3DView(index, 0);
		if (view3D && view3D->getRenderer())
		{
			view3D->getRenderer()->ResetCamera();
			view3D->setModified();
		}
	});
}

std::vector<std::vector<LiverExamEntry> > LiverVisibilityWidget::groupOverlays(const std::vector<LiverExamEntry>& exam, const std::vector<LiverExamEntry>& entries)
{
	std::vector<std::vector<LiverExamEntry> > retval;
	for (const LiverExamEntry& entry : entries)
	{
		bool isPet = (entry.volume->getModality() == imPET);
		std::vector<LiverExamEntry>::const_iterator base = std::find_if(exam.begin(), exam.end(), [&entry, isPet](const LiverExamEntry& other)
		{
			return isPet && (other.volume->getModality() != imPET) && (other.volume->getUid() == entry.volume->getParentSpace());
		});
		ImagePtr baseVolume = (base != exam.end()) ? base->volume : entry.volume;
		std::vector<std::vector<LiverExamEntry> >::iterator group = std::find_if(retval.begin(), retval.end(), [baseVolume](const std::vector<LiverExamEntry>& existing)
		{
			return existing.front().volume == baseVolume;
		});
		if (group == retval.end())
		{
			retval.push_back(std::vector<LiverExamEntry>(1, (base != exam.end()) ? *base : entry));
			group = retval.end() - 1;
		}
		if (base != exam.end())
		{
			group->push_back(entry);
		}
	}
	int main = findMainVolume(exam);
	std::stable_partition(retval.begin(), retval.end(), [&exam, main](const std::vector<LiverExamEntry>& group)
	{
		return (main >= 0) && (group.front().volume == exam[main].volume);
	});
	return retval;
}

void LiverVisibilityWidget::showSideBySide(std::vector<LiverExamEntry> selected)
{
	std::vector<LiverExamEntry> exam = this->getExam();
	std::vector<std::vector<LiverExamEntry> > entries = groupOverlays(exam, selected);
	QString layoutUid = chooseLayout(int(entries.size()));
	if (mChooseLayout->isChecked() && !layoutUid.isEmpty() && (layoutUid != mServices->view()->getActiveLayout()))
	{
		mServices->view()->setActiveLayout(layoutUid);
	}
	LayoutRepositoryPtr layouts = mServices->view()->getLayoutRepository();
	LayoutData layout = layouts ? layouts->get(mServices->view()->getActiveLayout()) : LayoutData();
	std::vector<int> groups = getVolumeGroups(layout);
	std::vector<int> assigned = assignViewGroups(int(entries.size()), groups);
	std::vector<DataPtr> overview;
	QStringList notShown;
	for (unsigned i = 0; i < entries.size(); ++i)
	{
		ViewGroupDataPtr group = (assigned[i] >= 0) ? mServices->view()->getGroup(assigned[i]) : ViewGroupDataPtr();
		for (const LiverExamEntry& other : exam)
		{
			setShown(group, this->getVersionData(other, false), false);
			setShown(group, this->getVersionData(other, true), false);
		}
		std::vector<DataPtr> datas;
		for (const LiverExamEntry& entry : entries[i])
		{
			bool deformed = entry.deformed && mUseDeformed[entry.volume->getUid()];
			std::vector<DataPtr> version = this->getVersionData(entry, deformed);
			datas.insert(datas.end(), version.begin(), version.end());
		}
		setShown(group, datas, true);
		if (group)
		{
			this->focusViewGroup(assigned[i]);
		}
		else
		{
			notShown << entries[i].front().volume->getName();
		}
		for (const DataPtr& data : datas)
		{
			if ((i == 0) && isOverviewStructure(std::dynamic_pointer_cast<Mesh>(data)))
			{
				overview.push_back(data);
			}
		}
	}
	for (int index : getOverviewGroups(layout))
	{
		ViewGroupDataPtr group = mServices->view()->getGroup(index);
		for (const LiverExamEntry& other : exam)
		{
			setShown(group, this->getVersionData(other, false), false);
			setShown(group, this->getVersionData(other, true), false);
		}
		setShown(group, overview, true);
		this->focusViewGroup(index);
	}
	mMessage->setText(notShown.isEmpty() ? QString() : QString("The layout has %1 view groups, so these are not shown: %2. "
															   "Select the volumes to show, or choose a layout with more view groups.")
										   .arg(groups.size()).arg(notShown.join(", ")));
}

void LiverVisibilityWidget::showAll(bool show)
{
	std::vector<LiverExamEntry> entries = show ? this->getSelectedEntries() : this->getExam();
	int active = mServices->view()->getActiveGroupId();
	ViewGroupDataPtr activeGroup = mServices->view()->getGroup((active >= 0) ? active : 0);
	for (const LiverExamEntry& entry : entries)
	{
		bool deformed = entry.deformed && mUseDeformed[entry.volume->getUid()];
		std::vector<DataPtr> current = this->getVersionData(entry, deformed);
		std::vector<DataPtr> other = this->getVersionData(entry, !deformed);
		if (show)
		{
			setShown(activeGroup, current, true);
		}
		for (unsigned i = 0; !show && (i < mServices->view()->groupCount()); ++i)
		{
			setShown(mServices->view()->getGroup(i), current, false);
			setShown(mServices->view()->getGroup(i), other, false);
		}
	}
	mMessage->clear();
}

void LiverVisibilityWidget::present(std::vector<ImagePtr> volumes, bool deformed)
{
	for (const ImagePtr& volume : volumes)
	{
		mUseDeformed[volume->getUid()] = deformed;
	}
	this->updateDeformedCheck();
	this->showSideBySide(findEntries(this->getExam(), std::vector<DataPtr>(volumes.begin(), volumes.end())));
}

void LiverVisibilityWidget::showDeformed(bool deformed)
{
	for (const LiverExamEntry& entry : this->getExam())
	{
		if (entry.deformed)
		{
			this->setVersion(entry, deformed);
		}
	}
	this->updateDeformedCheck();
}

} /* namespace cx */
