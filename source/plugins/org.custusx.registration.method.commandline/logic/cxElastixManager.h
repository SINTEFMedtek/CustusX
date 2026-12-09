/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.
                 
Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.
                 
CustusX is released under a BSD 3-Clause license.
                 
See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#ifndef CXELASTIXMANAGER_H_
#define CXELASTIXMANAGER_H_

#include <QObject>
#include <memory>
#include <map>
#include "cxForwardDeclarations.h"
#include "cxXmlOptionItem.h"
#include "cxBoolProperty.h"
#include "cxStringProperty.h"
#include "cxElastixParameters.h"
#include "cxRegServices.h"
#include "cxTransform3D.h"
#include "org_custusx_registration_method_commandline_Export.h"

namespace cx
{
/**
 * \file
 * \addtogroup org_custusx_registration_method_commandline
 * @{
 */

typedef std::shared_ptr<class ElastixExecuter> ElastixExecuterPtr;

/**
 * \brief Manager for interfacing to the ElastiX registration package.
 *
 * \date Feb 4, 2012
 * \author Christian Askeland, SINTEF
 */
class org_custusx_registration_method_commandline_EXPORT ElastixManager : public QObject
{
	Q_OBJECT
public:
	ElastixManager(RegServicesPtr services); ///< With the Elastix settings of the profile
	ElastixManager(RegServicesPtr services, XmlOptionFile options); ///< With other settings, e.g. a private run that doesn't change the profile
	virtual ~ElastixManager();

	BoolPropertyPtr getDisplayProcessMessages() { return mDisplayProcessMessages; }
	BoolPropertyPtr getDisableRendering() { return mDisableRendering; }
	ElastixExecuterPtr getExecuter() { return mExecuter; }
	ElastixParametersPtr getParameters() { return mParameters; }

	void execute();
	static bool isDescendant(const std::map<QString, QString>& parents, QString uid, QString ancestor); ///< uid is ancestor or below it. parents: uid to parent
	ImagePtr getLastNonlinearImage() const { return mLastNonLonearImage; }
signals:
	void elastixChanged();

private slots:
	void executionFinishedSlot();
	void preprocessExecuter();
	void postponedRegistration();

private:
	void addNonlinearData();
	void deformAdditionalImage();
	ImagePtr getNonLinearBaseImage();
	QString removeParent(ImagePtr image);
	bool isDescendant(DataPtr data, DataPtr ancestor); ///< True if data is ancestor or below it
	void setParent(ImagePtr image, QString parentSpace);
	void doRegistration(Transform3D delta_pre_rMd, QString desc);

	ElastixParametersPtr mParameters;
	XmlOptionFile mOptions;
	BoolPropertyPtr mDisplayProcessMessages;
	BoolPropertyPtr mDisableRendering;
	ElastixExecuterPtr mExecuter;
	RegServicesPtr mServices;
	bool mRunningTransformix = false;

	Transform3D mDelta_pre_rMd;
	QString mDesc;
	ImagePtr mLastNonLonearImage;
};
typedef std::shared_ptr<ElastixManager> ElastixManagerPtr;

/**
 * @}
 */
} /* namespace cx */
#endif /* CXELASTIXMANAGER_H_ */
