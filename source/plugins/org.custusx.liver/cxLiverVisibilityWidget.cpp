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
	QPushButton* showAllButton = new QPushButton("Show all");
	showAllButton->setToolTip("Show all volumes and segmentations below, in the active view group");
	QPushButton* hideAllButton = new QPushButton("Hide all");
	hideAllButton->setToolTip("Hide all volumes and segmentations below, also the other version, in the active view group");
	mDeformedCheck = new QCheckBox("Show deformed copies");
	mDeformedCheck->setToolTip("Show the deformed copy of each registered volume, with its segmentations, instead of the original");
	mTree = new QTreeWidget();
	mTree->setColumnCount(2);
	mTree->setHeaderLabels(QStringList() << "Data" << "Version");
	mTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	mTree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	mTree->header()->setStretchLastSection(false);
	mTree->setToolTip("Check to show in the active view group");

	connect(showAllButton, &QPushButton::clicked, this, [this]() { this->showAll(true); });
	connect(hideAllButton, &QPushButton::clicked, this, [this]() { this->showAll(false); });
	connect(mDeformedCheck, &QCheckBox::clicked, this, &LiverVisibilityWidget::showDeformed);
	connect(mTree, &QTreeWidget::itemChanged, this, &LiverVisibilityWidget::onItemChanged);
	connect(mServices->patient().get(), &PatientModelService::dataAddedOrRemoved, this, &LiverVisibilityWidget::rebuild);
	connect(mServices->view().get(), &ViewService::activeViewChanged, this, &LiverVisibilityWidget::connectToActiveGroup);
	connect(mServices->view().get(), &ViewService::activeLayoutChanged, this, &LiverVisibilityWidget::connectToActiveGroup);

	QHBoxLayout* buttons = new QHBoxLayout();
	buttons->addWidget(showAllButton);
	buttons->addWidget(hideAllButton);
	buttons->addStretch();
	QVBoxLayout* layout = new QVBoxLayout(this);
	layout->addWidget(mViewGroupLabel);
	layout->addLayout(buttons);
	layout->addWidget(mDeformedCheck);
	layout->addWidget(mTree, 1);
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

bool LiverVisibilityWidget::isShown(QString uid) const
{
	ViewGroupDataPtr group = this->getActiveGroup();
	std::vector<DataPtr> shown = group ? group->getData() : std::vector<DataPtr>();
	bool retval = false;
	for (const DataPtr& data : shown)
	{
		retval = retval || (data && (data->getUid() == uid));
	}
	return retval;
}

void LiverVisibilityWidget::connectToActiveGroup()
{
	if (mConnectedGroup)
	{
		disconnect(mConnectedGroup, nullptr, this, nullptr);
	}
	ViewGroupDataPtr group = this->getActiveGroup();
	mConnectedGroup = group.get();
	if (group)
	{
		connect(group.get(), &ViewGroupData::dataViewPropertiesChanged, this, &LiverVisibilityWidget::updateChecks);
	}
	int index = mServices->view()->getActiveGroupId();
	mViewGroupLabel->setText(QString("Shown in the active view group (%1)").arg(index >= 0 ? index : 0));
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
		expanded[mTree->topLevelItem(i)->data(1, Qt::UserRole).toString()] = mTree->topLevelItem(i)->isExpanded();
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
		item->setData(1, Qt::UserRole, entry.volume->getUid());
		for (const MeshPtr& mesh : (deformed ? entry.deformedMeshes : entry.meshes))
		{
			this->createItem(mesh, item, entry.volume->getName());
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
			mTree->setItemWidget(item, 1, version);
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
		bool shown = this->isShown((*iter)->data(0, Qt::UserRole).toString());
		(*iter)->setCheckState(0, shown ? Qt::Checked : Qt::Unchecked);
		++iter;
	}
	mUpdating = false;
}

void LiverVisibilityWidget::onItemChanged(QTreeWidgetItem* item)
{
	ViewGroupDataPtr group = this->getActiveGroup();
	QString uid = item->data(0, Qt::UserRole).toString();
	bool show = item->checkState(0) == Qt::Checked;
	if (!mUpdating && group && (show != this->isShown(uid)))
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

void LiverVisibilityWidget::setVersion(const LiverExamEntry& entry, bool deformed)
{
	ViewGroupDataPtr group = this->getActiveGroup();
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
		bool swap = group && counterpart && (counterpart != data) && this->isShown(data->getUid());
		if (swap)
		{
			group->removeData(data->getUid());
			group->addData(counterpart->getUid());
		}
	}
	mUseDeformed[entry.volume->getUid()] = deformed;
	this->rebuild();
}

void LiverVisibilityWidget::showAll(bool show)
{
	ViewGroupDataPtr group = this->getActiveGroup();
	for (const LiverExamEntry& entry : mExam)
	{
		bool deformed = entry.deformed && mUseDeformed[entry.volume->getUid()];
		std::vector<DataPtr> datas;
		datas.push_back(deformed ? DataPtr(entry.deformed) : DataPtr(entry.volume));
		const std::vector<MeshPtr>& meshes = deformed ? entry.deformedMeshes : entry.meshes;
		datas.insert(datas.end(), meshes.begin(), meshes.end());
		if (!show && entry.deformed)
		{
			datas.push_back(deformed ? DataPtr(entry.volume) : DataPtr(entry.deformed));
			const std::vector<MeshPtr>& others = deformed ? entry.meshes : entry.deformedMeshes;
			datas.insert(datas.end(), others.begin(), others.end());
		}
		for (const DataPtr& data : datas)
		{
			if (group && show && !this->isShown(data->getUid()))
			{
				group->addData(data->getUid());
			}
			else if (group && !show && this->isShown(data->getUid()))
			{
				group->removeData(data->getUid());
			}
		}
	}
	this->updateChecks();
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
