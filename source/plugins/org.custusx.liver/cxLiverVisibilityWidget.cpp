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
#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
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
	mViewGroupLabel = new QLabel();
	mMessage = new QLabel();
	mMessage->setWordWrap(true);
	QPushButton* sideBySideButton = new QPushButton("Side by side");
	sideBySideButton->setToolTip("Show each of the selected volumes, or all volumes when none are selected, with its segmentations "
								 "in its own view group of the layout: the first in group 0, the next in group 1, and so on");
	QPushButton* showAllButton = new QPushButton("Show all");
	showAllButton->setToolTip("Show the selected volumes, or all volumes when none are selected, with their segmentations in the active view group");
	QPushButton* hideAllButton = new QPushButton("Hide all");
	hideAllButton->setToolTip("Hide all volumes and segmentations below, also the other version, in all view groups");
	mChooseLayout = new QCheckBox("Choose layout");
	mChooseLayout->setChecked(true);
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
	mTree = new QTreeWidget();
	mTree->setColumnCount(3);
	mTree->setHeaderLabels(QStringList() << "Data" << "Shown in" << "Version");
	mTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	mTree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	mTree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
	mTree->header()->setStretchLastSection(false);
	mTree->headerItem()->setToolTip(1, "The view groups showing the data");
	mTree->setSelectionMode(QAbstractItemView::ExtendedSelection);
	mTree->setToolTip("Check to show in the active view group. Select volumes for Side by side and Show all");

	connect(sideBySideButton, &QPushButton::clicked, this, &LiverVisibilityWidget::showSideBySide);
	connect(showAllButton, &QPushButton::clicked, this, [this]() { this->showAll(true); });
	connect(hideAllButton, &QPushButton::clicked, this, [this]() { this->showAll(false); });
	connect(mDeformedCheck, &QCheckBox::clicked, this, &LiverVisibilityWidget::showDeformed);
	connect(mTree, &QTreeWidget::itemChanged, this, &LiverVisibilityWidget::onItemChanged);
	connect(mServices->patient().get(), &PatientModelService::dataAddedOrRemoved, this, &LiverVisibilityWidget::rebuild);
	connect(mServices->view().get(), &ViewService::activeViewChanged, this, &LiverVisibilityWidget::connectToActiveGroup);
	connect(mServices->view().get(), &ViewService::activeLayoutChanged, this, &LiverVisibilityWidget::connectToActiveGroup);

	QGridLayout* buttons = new QGridLayout();
	buttons->addWidget(sideBySideButton, 0, 0);
	buttons->addWidget(mChooseLayout, 0, 1);
	buttons->addWidget(showAllButton, 1, 0);
	buttons->addWidget(hideAllButton, 1, 1);
	buttons->setColumnStretch(2, 1);
	QVBoxLayout* layout = new QVBoxLayout(this);
	layout->addWidget(mViewGroupLabel);
	layout->addLayout(buttons);
	layout->addWidget(mDataText);
	layout->addWidget(mDeformedCheck);
	layout->addWidget(mTree, 1);
	layout->addWidget(mMessage);
	this->connectToActiveGroup();
	this->rebuild();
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

ViewGroupDataPtr LiverVisibilityWidget::getActiveGroup() const
{
	int index = mServices->view()->getActiveGroupId();
	return mServices->view()->getGroup(index >= 0 ? index : 0);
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

bool LiverVisibilityWidget::isShown(QString uid) const
{
	return !this->getGroupsShowing(uid).empty();
}

void LiverVisibilityWidget::setItemShown(QTreeWidgetItem* item, bool show)
{
	QString uid = item->data(0, Qt::UserRole).toString();
	QTreeWidgetItem* top = item;
	while (top->parent())
	{
		top = top->parent();
	}
	std::vector<ViewGroupDataPtr> groups = (top != item) ? this->getGroupsShowing(top->data(0, Qt::UserRole).toString()) : std::vector<ViewGroupDataPtr>();
	if (groups.empty() && this->getActiveGroup())
	{
		groups.push_back(this->getActiveGroup());
	}
	for (const ViewGroupDataPtr& group : (show ? groups : this->getGroupsShowing(uid)))
	{
		if (show)
		{
			group->addData(uid);
		}
		else
		{
			group->removeData(uid);
		}
	}
}

void LiverVisibilityWidget::connectToActiveGroup()
{
	for (unsigned i = 0; i < mServices->view()->groupCount(); ++i)
	{
		ViewGroupDataPtr group = mServices->view()->getGroup(i);
		if (group)
		{
			connect(group.get(), &ViewGroupData::dataViewPropertiesChanged, this, &LiverVisibilityWidget::updateChecks, Qt::UniqueConnection);
		}
	}
	int index = mServices->view()->getActiveGroupId();
	mViewGroupLabel->setText(QString("Active view group: %1").arg(index >= 0 ? index : 0));
	this->updateChecks();
}

QString LiverVisibilityWidget::getShortName(QString name, QString prefix)
{
	QString retval = name;
	if (!prefix.isEmpty() && name.startsWith(prefix) && (name.size() > prefix.size()))
	{
		retval = name.mid(prefix.size());
		while (retval.startsWith("_") || retval.startsWith(" "))
		{
			retval = retval.mid(1);
		}
	}
	return retval.isEmpty() ? name : retval;
}

QTreeWidgetItem* LiverVisibilityWidget::createItem(DataPtr data, QTreeWidgetItem* parent, QString prefix)
{
	QTreeWidgetItem* item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(mTree);
	item->setText(0, getShortName(data->getName(), prefix));
	item->setToolTip(0, data->getName());
	item->setData(0, Qt::UserRole, data->getUid());
	item->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
	item->setCheckState(0, Qt::Unchecked);
	return item;
}

void LiverVisibilityWidget::rebuild()
{
	mUpdating = true;
	std::map<QString, bool> expanded;
	for (int i = 0; i < mTree->topLevelItemCount(); ++i)
	{
		expanded[mTree->topLevelItem(i)->data(0, Qt::UserRole + 1).toString()] = mTree->topLevelItem(i)->isExpanded();
	}
	mTree->clear();
	mExam = buildExam(mServices->patient()->getDatas());
	bool anyDeformed = false;
	bool allDeformed = true;
	for (const LiverExamEntry& entry : mExam)
	{
		bool deformed = entry.deformed && mUseDeformed[entry.volume->getUid()];
		anyDeformed = anyDeformed || entry.deformed;
		allDeformed = allDeformed && (!entry.deformed || deformed);
		QTreeWidgetItem* item = this->createItem(deformed ? DataPtr(entry.deformed) : DataPtr(entry.volume), nullptr, QString());
		item->setData(0, Qt::UserRole + 1, entry.volume->getUid());
		QTreeWidgetItem* segments = nullptr;
		for (const MeshPtr& mesh : (deformed ? entry.deformedMeshes : entry.meshes))
		{
			if (isLiverSegment(mesh) && !segments)
			{
				segments = new QTreeWidgetItem(item);
				segments->setText(0, "Liver segments");
				segments->setData(0, Qt::UserRole + 2, true);
				segments->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
				segments->setCheckState(0, Qt::Unchecked);
				segments->setToolTip(0, "Show or hide all the liver segments");
			}
			this->createItem(mesh, isLiverSegment(mesh) ? segments : item, entry.volume->getName());
		}
		item->setExpanded(expanded.count(entry.volume->getUid()) ? expanded[entry.volume->getUid()] : true);
		if (entry.deformed)
		{
			QComboBox* version = new QComboBox();
			version->addItems(QStringList() << "Original" << "Deformed");
			version->setCurrentIndex(deformed ? 1 : 0);
			version->setToolTip("Show the original volume and segmentations, or the deformed copies from the deformable registration");
			LiverExamEntry copy = entry;
			connect(version, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, copy](int index)
			{
				QMetaObject::invokeMethod(this, [this, copy, index]() { this->setVersion(copy, index == 1); }, Qt::QueuedConnection);
			});
			mTree->setItemWidget(item, 2, version);
		}
	}
	mDeformedCheck->setEnabled(anyDeformed);
	mDeformedCheck->setChecked(anyDeformed && allDeformed);
	mUpdating = false;
	this->updateChecks();
}

void LiverVisibilityWidget::updateChecks()
{
	mUpdating = true;
	QTreeWidgetItemIterator iter(mTree);
	while (*iter)
	{
		QString uid = (*iter)->data(0, Qt::UserRole).toString();
		if (!(*iter)->data(0, Qt::UserRole + 2).toBool())
		{
			(*iter)->setCheckState(0, this->isShown(uid) ? Qt::Checked : Qt::Unchecked);
			(*iter)->setText(1, this->getShownGroups(uid));
		}
		++iter;
	}
	this->updateGroupChecks();
	mUpdating = false;
}

void LiverVisibilityWidget::updateGroupChecks()
{
	QTreeWidgetItemIterator iter(mTree);
	while (*iter)
	{
		if ((*iter)->data(0, Qt::UserRole + 2).toBool())
		{
			int checked = 0;
			for (int i = 0; i < (*iter)->childCount(); ++i)
			{
				checked += ((*iter)->child(i)->checkState(0) == Qt::Checked) ? 1 : 0;
			}
			Qt::CheckState state = (checked == 0) ? Qt::Unchecked : ((checked == (*iter)->childCount()) ? Qt::Checked : Qt::PartiallyChecked);
			(*iter)->setCheckState(0, state);
		}
		++iter;
	}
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

void LiverVisibilityWidget::onItemChanged(QTreeWidgetItem* item)
{
	QString uid = item->data(0, Qt::UserRole).toString();
	bool show = item->checkState(0) == Qt::Checked;
	bool isGroup = item->data(0, Qt::UserRole + 2).toBool();
	if (!mUpdating && isGroup)
	{
		mUpdating = true;
		for (int i = 0; i < item->childCount(); ++i)
		{
			bool childShown = this->isShown(item->child(i)->data(0, Qt::UserRole).toString());
			if (childShown != (item->checkState(0) != Qt::Unchecked))
			{
				this->setItemShown(item->child(i), item->checkState(0) != Qt::Unchecked);
			}
		}
		mUpdating = false;
		this->updateChecks();
	}
	else if (!mUpdating && (show != this->isShown(uid)))
	{
		this->setItemShown(item, show);
	}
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
	this->rebuild();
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

std::vector<LiverExamEntry> LiverVisibilityWidget::getSelectedEntries() const
{
	std::set<QString> selected;
	for (QTreeWidgetItem* item : mTree->selectedItems())
	{
		QTreeWidgetItem* top = item->parent() ? item->parent() : item;
		selected.insert(top->data(0, Qt::UserRole + 1).toString());
	}
	std::vector<LiverExamEntry> retval;
	for (const LiverExamEntry& entry : mExam)
	{
		if (selected.count(entry.volume->getUid()))
		{
			retval.push_back(entry);
		}
	}
	return selected.empty() ? chooseDefaultEntries(mExam) : retval;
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

QString LiverVisibilityWidget::getShownGroups(QString uid) const
{
	QStringList retval;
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
			retval << QString::number(i);
		}
	}
	return retval.join(", ");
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

void LiverVisibilityWidget::showSideBySide()
{
	std::vector<std::vector<LiverExamEntry> > entries = groupOverlays(mExam, this->getSelectedEntries());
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
		for (const LiverExamEntry& other : mExam)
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
		for (const LiverExamEntry& other : mExam)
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
	this->updateChecks();
}

void LiverVisibilityWidget::showAll(bool show)
{
	std::vector<LiverExamEntry> entries = show ? this->getSelectedEntries() : mExam;
	for (const LiverExamEntry& entry : entries)
	{
		bool deformed = entry.deformed && mUseDeformed[entry.volume->getUid()];
		std::vector<DataPtr> current = this->getVersionData(entry, deformed);
		std::vector<DataPtr> other = this->getVersionData(entry, !deformed);
		if (show)
		{
			setShown(this->getActiveGroup(), current, true);
		}
		for (unsigned i = 0; !show && (i < mServices->view()->groupCount()); ++i)
		{
			setShown(mServices->view()->getGroup(i), current, false);
			setShown(mServices->view()->getGroup(i), other, false);
		}
	}
	mMessage->clear();
	this->updateChecks();
}

void LiverVisibilityWidget::present(std::vector<ImagePtr> volumes, bool deformed)
{
	this->rebuild();
	mTree->clearSelection();
	for (const ImagePtr& volume : volumes)
	{
		mUseDeformed[volume->getUid()] = deformed;
	}
	this->rebuild();
	for (int i = 0; i < mTree->topLevelItemCount(); ++i)
	{
		QString uid = mTree->topLevelItem(i)->data(0, Qt::UserRole + 1).toString();
		bool selected = std::find_if(volumes.begin(), volumes.end(), [uid](const ImagePtr& volume) { return volume->getUid() == uid; }) != volumes.end();
		mTree->topLevelItem(i)->setSelected(selected);
	}
	this->showSideBySide();
}

void LiverVisibilityWidget::showDeformed(bool deformed)
{
	std::vector<LiverExamEntry> exam = mExam;
	for (const LiverExamEntry& entry : exam)
	{
		if (entry.deformed)
		{
			this->setVersion(entry, deformed);
		}
	}
}

} /* namespace cx */
