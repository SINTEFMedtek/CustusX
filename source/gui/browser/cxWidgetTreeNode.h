/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#ifndef CXWIDGETTREENODE_H
#define CXWIDGETTREENODE_H

#include "cxTreeNodeImpl.h"
#include <functional>
#include <QIcon>

namespace cx
{

/**
 * A top level Browser item that shows a tool widget, like the console.
 *
 * \ingroup cxGUI
 */
class WidgetTreeNode : public TreeNodeImpl
{
	Q_OBJECT
public:
	WidgetTreeNode(TreeRepositoryWeakPtr repo, QString type, QString name, QIcon icon,
				   std::function<std::shared_ptr<QWidget>()> getWidget);
	virtual ~WidgetTreeNode() {}
	virtual QString getUid() const;
	virtual QString getName() const;
	virtual QString getType() const;
	virtual TreeNodePtr getParent() const;
	virtual QIcon getIcon() const;
	virtual std::shared_ptr<QWidget> createPropertiesWidget() const;

private:
	QString mType;
	QString mName;
	QIcon mIcon;
	std::function<std::shared_ptr<QWidget>()> mGetWidget;
};

} // namespace cx

#endif // CXWIDGETTREENODE_H
