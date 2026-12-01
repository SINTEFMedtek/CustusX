/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#ifndef CXDATAGROUPTREENODE_H
#define CXDATAGROUPTREENODE_H

#include "cxTreeNodeImpl.h"

namespace cx
{

/**
 * A group of data under a parent, like the liver segments of a volume. The view
 * group check boxes show and hide all data in the group.
 *
 * \ingroup cx_gui
 */
class cxGui_EXPORT DataGroupTreeNode : public TreeNodeImpl
{
	Q_OBJECT
public:
	DataGroupTreeNode(TreeRepositoryWeakPtr repo, QString parentUid, QString name);
	virtual ~DataGroupTreeNode() {}
	static QString createUid(QString parentUid, QString name);
	static QVariant combineVisibility(const std::vector<QVariant>& states); ///< Unchecked, checked if all are fully checked, else partially
	virtual QString getUid() const;
	virtual QString getName() const;
	virtual QString getType() const;
	virtual TreeNodePtr getParent() const;
	virtual bool isVisibleNode() const; ///< Only if some of its data are shown
	virtual QIcon getIcon() const;
	virtual QVariant getViewGroupVisibility(int index) const;
	virtual void setViewGroupVisibility(int index, bool value);
	virtual bool isDefaultExpanded() const { return false; }
private:
	std::vector<TreeNodePtr> getGroupChildren() const; ///< The cached children in the repository
	QString mParentUid;
	QString mName;
};

} // namespace cx

#endif // CXDATAGROUPTREENODE_H
