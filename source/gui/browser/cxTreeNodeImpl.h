/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#ifndef CXTREENODEIMPL_H
#define CXTREENODEIMPL_H

#include "cxTreeNode.h"
#include <memory>
#include "cxCoordinateSystemHelpers.h"
#include <QVariant>

namespace cx
{

class TreeNode;
typedef std::weak_ptr<TreeNode> TreeNodeWeakPtr;
typedef std::shared_ptr<TreeNode> TreeNodePtr;


class cxGui_EXPORT TreeNodeImpl : public TreeNode
{
  Q_OBJECT
public:
	TreeNodeImpl(TreeRepositoryWeakPtr repo);
	virtual ~TreeNodeImpl() {}
	virtual std::vector<TreeNodePtr> getChildren() const;
	virtual bool isVisibleNode() const;

	virtual void activate() {}
	virtual QVariant getViewGroupVisibility(int index) const { return QVariant(); }
	virtual void setViewGroupVisibility(int index, bool value) {}
	virtual QVariant getColor() const { return QVariant(); }
	virtual bool isColorEditable() const { return false; }
	virtual void setColor(QColor) {}
	virtual bool  useColoredName() const { return false; }
	virtual QVariant getFont() const { return QVariant(); }
	virtual std::shared_ptr<QWidget> createPropertiesWidget() const { return std::shared_ptr<QWidget>(); }
	virtual bool isDefaultExpanded() const { return true; }

	virtual bool isRemovable() const { return false; }
	virtual void remove() { }

	virtual std::vector<TreeNodePtr> getVisibleChildren() const;
	virtual TreeNodePtr getVisibleParent() const;

protected:
	TreeRepositoryWeakPtr mRepository;
	VisServicesPtr getServices() const;

	TreeRepositoryPtr repo();
	const TreeRepositoryPtr repo() const;

	QIcon addBackgroundColorToIcon(QIcon input, QColor color) const;
	std::shared_ptr<QWidget> createInfoLabel(QString html) const;
};

} // namespace cx

#endif // CXTREENODEIMPL_H
