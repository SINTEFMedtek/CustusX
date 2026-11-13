/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/
#include "catch.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include "cxFileHelpers.h"

namespace
{
void writeFile(QString filename)
{
	QDir().mkpath(QFileInfo(filename).path());
	QFile file(filename);
	REQUIRE(file.open(QIODevice::WriteOnly));
	file.write("data");
}
}

TEST_CASE("copyRecursively copies the subfolders, also to a new folder that is not overwritten", "[unit][resource][core]")
{
	QTemporaryDir temp;
	REQUIRE(temp.isValid());
	QString source = temp.path() + "/source";
	writeFile(source + "/top.txt");
	writeFile(source + "/sub/deeper/file.txt");

	CHECK(cx::copyRecursively(source, temp.path() + "/copy", false));
	CHECK(QFileInfo(temp.path() + "/copy/top.txt").exists());
	CHECK(QFileInfo(temp.path() + "/copy/sub/deeper/file.txt").exists());

	CHECK_FALSE(cx::copyRecursively(source, temp.path() + "/copy", false));
	CHECK(cx::copyRecursively(source, temp.path() + "/copy", true));
	CHECK(QFileInfo(temp.path() + "/copy/sub/deeper/file.txt").exists());
}
