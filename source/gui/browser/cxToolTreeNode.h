/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#ifndef CXTOOLTREENODE_H
#define CXTOOLTREENODE_H

#include "cxTreeNodeImpl.h"
#include <memory>
class QLabel;

namespace cx
{

class TreeNode;
typedef std::weak_ptr<TreeNode> TreeNodeWeakPtr;
typedef std::shared_ptr<TreeNode> TreeNodePtr;


class ToolTreeNode : public TreeNodeImpl
{
  Q_OBJECT
public:
	ToolTreeNode(TreeRepositoryWeakPtr repo, ToolPtr tool);
	virtual ~ToolTreeNode();
	virtual QString getUid() const;
	virtual QString getName() const;
	virtual QString getType() const;
	virtual TreeNodePtr getParent() const;
	virtual void activate();
	virtual QIcon getIcon() const;
	virtual std::shared_ptr<QWidget> createPropertiesWidget() const;
	virtual QVariant getColor() const;
	virtual bool useColoredName() const { return true; }
	virtual QVariant getFont() const;

private:
	QLabel* createStatusLabel(QWidget* parent) const;
	ToolPtr mTool;
};

} // namespace cx

#endif // CXTOOLTREENODE_H
