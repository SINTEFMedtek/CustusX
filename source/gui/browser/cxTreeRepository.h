/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#ifndef CXTREEREPOSITORY_H
#define CXTREEREPOSITORY_H

#include "cxGuiExport.h"
#include <vector>
#include <functional>
#include <map>
#include <memory>
#include <QString>
#include <QObject>
#include <QWidget>
#include "cxForwardDeclarations.h"
#include "cxCoordinateSystemHelpers.h"
#include "cxXmlOptionItem.h"
#include "cxMetricUtilities.h"
#include "cxBrowserConfig.h"
#include "cxLogger.h"

namespace cx
{

class TreeNode;
class TreeRepository;
typedef std::shared_ptr<TreeNode> TreeNodePtr;
typedef std::shared_ptr<TreeRepository> TreeRepositoryPtr;
typedef std::shared_ptr<class StringListProperty> StringListPropertyPtr;
typedef std::weak_ptr<class TreeRepository> TreeRepositoryWeakPtr;
typedef std::shared_ptr<class WidgetTypeRepository> WidgetTypeRepositoryPtr;

class WidgetTypeRepository
{
public:
	~WidgetTypeRepository()
	{
	}

	template<class WIDGET>
	std::shared_ptr<WIDGET> find()
	{
		for (unsigned i=0; i<mWidgets.size(); ++i)
		{
			std::shared_ptr<WIDGET> w = std::dynamic_pointer_cast<WIDGET>(mWidgets[i]);
			if (w)
				return w;
		}
		return std::shared_ptr<WIDGET>();
	}

	std::shared_ptr<QWidget> findMetricWidget(DataPtr data);

	void add(std::shared_ptr<QWidget> widget);

	template<class WIDGET>
	std::shared_ptr<QWidget> findOrCreate(std::function<WIDGET*()> create)
	{
		std::shared_ptr<WIDGET> retval = this->find<WIDGET>();
		if (!retval)
		{
			retval.reset(create());
			this->add(retval);
		}
		return retval;
	}

private:
	typedef QPointer<QWidget> QWidgetPtr;
	std::vector<std::shared_ptr<QWidget> > mWidgets;
};

class cxGui_EXPORT TreeRepository : public QObject
{
	Q_OBJECT
public:
	static TreeRepositoryPtr create(XmlOptionFile options, VisServicesPtr services, BrowserConfig config = BrowserConfig());
	~TreeRepository();

	std::vector<TreeNodePtr> getNodes();
	TreeNodePtr getNode(QString uid);

	// utility methods for accessing the nodes:
	TreeNodePtr getTopNode();
	TreeNodePtr getNodeForGroup(QString groupname);
	VisServicesPtr getServices();

	WidgetTypeRepositoryPtr getWidgetTypeRepository();

	QStringList getVisibleNodeTypes() const;
	StringListPropertyPtr getVisibilityProperty() { return mVisibilityProperty; }
	QStringList getAllNodeTypes() const;
	const BrowserConfig& getConfig() const { return mConfig; }
	bool isListed(DataPtr data) const; ///< Passes the data filter of the config
	TreeNodePtr getDataGroupNode(DataPtr data); ///< The group node the data is listed in, if any

public slots:
	void update();
	void invalidate();

signals:
	void changed(TreeNode* node=NULL);
	void invalidated();
	void loaded();

private:
	void createVisibilityProperty();
	void onChanged();

	std::vector<TreeNodePtr> mNodes;
	TreeRepositoryWeakPtr mSelf;
	bool mInvalid;
	VisServicesPtr mServices;

	StringListPropertyPtr mVisibilityProperty;

	XmlOptionFile mOptions;
	WidgetTypeRepositoryPtr mWidgetTypeRepository;
	BrowserConfig mConfig;

	explicit TreeRepository(XmlOptionFile options, VisServicesPtr services, BrowserConfig config);
	void rebuild();
	void insertTopNode();
	void insertDataNode(DataPtr data);
	void insertSpaceNode(CoordinateSystem space);
	void insertToolNode(ToolPtr tool);
	void insertGroupNode(QString groupname);
	void insertWidgetNodes();
	void insertDataGroupNode(DataPtr data);
	void insertNonDataNodes();
	std::vector<DataPtr> getSortedData(const std::map<QString, DataPtr>& source) const;
	void appendNode(TreeNode* rawNode);
	void startListen();
	void stopListen();
};

} // namespace cx

#endif // CXTREEREPOSITORY_H
