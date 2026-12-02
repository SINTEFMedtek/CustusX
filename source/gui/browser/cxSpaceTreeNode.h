/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#ifndef CXSPACETREENODE_H
#define CXSPACETREENODE_H

#include "cxTreeNodeImpl.h"
#include <memory>

namespace cx
{

class TreeNode;
typedef std::weak_ptr<TreeNode> TreeNodeWeakPtr;
typedef std::shared_ptr<TreeNode> TreeNodePtr;


class SpaceTreeNode : public TreeNodeImpl
{
  Q_OBJECT
public:
	SpaceTreeNode(TreeRepositoryWeakPtr repo, CoordinateSystem space);
	virtual ~SpaceTreeNode() {}
	virtual QString getUid() const;
	virtual QString getName() const;
	virtual QString getType() const;
	virtual TreeNodePtr getParent() const;
	virtual bool isVisibleNode() const;
	virtual QIcon getIcon() const;
	virtual std::shared_ptr<QWidget> createPropertiesWidget() const;

private:
	QString getDescription() const;
	bool isRegistrationFrame() const; ///< A space a registration made for data registered together, like frame_3
	QString getDataInSpace() const;
	CoordinateSystem mSpace;
};

} // namespace cx

#endif // CXSPACETREENODE_H
