/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#ifndef CXVIEWSERVICETREENODE_H
#define CXVIEWSERVICETREENODE_H

#include "cxTreeNodeImpl.h"
#include <memory>
#include "cxGroupTreeNode.h"

namespace cx
{

class TreeNode;
typedef std::weak_ptr<TreeNode> TreeNodeWeakPtr;
typedef std::shared_ptr<TreeNode> TreeNodePtr;


class ViewServiceTreeNode : public GroupTreeNode
{
  Q_OBJECT
public:
	ViewServiceTreeNode(TreeRepositoryWeakPtr repo);
	virtual ~ViewServiceTreeNode() {}
	virtual QString getType() const;
	virtual std::shared_ptr<QWidget> createPropertiesWidget() const;
};

} // namespace cx

#endif // CXVIEWSERVICETREENODE_H
