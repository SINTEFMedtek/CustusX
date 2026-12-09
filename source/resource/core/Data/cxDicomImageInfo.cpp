/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxDicomImageInfo.h"

#include <QDomDocument>
#include <QDomElement>
#include <QRegularExpression>

namespace cx
{

bool DicomImageInfo::isEmpty() const
{
	return imageType.isEmpty() && bodyPart.isEmpty() && contrastAgent.isEmpty() && kernel.isEmpty()
			&& (sliceThickness <= 0) && (repetitionTime <= 0) && (echoTime <= 0) && (inversionTime <= 0)
			&& scanningSequence.isEmpty() && radiopharmaceutical.isEmpty();
}

bool DicomImageInfo::isDerived() const
{
	QStringList derivedValues = QStringList() << "DERIVED" << "SECONDARY" << "MIP" << "MINIP" << "PROJECTION IMAGE" << "REFORMATTED" << "MPR" << "VOLUME RENDERING";
	bool retval = false;
	for (const QString& value : imageType)
	{
		retval = retval || derivedValues.contains(value.trimmed().toUpper());
	}
	return retval;
}

bool DicomImageInfo::isLocalizer() const
{
	bool retval = false;
	for (const QString& value : imageType)
	{
		retval = retval || (value.trimmed().toUpper() == "LOCALIZER");
	}
	return retval;
}

bool DicomImageInfo::hasContrast() const
{
	QString agent = contrastAgent.trimmed().toUpper();
	return !agent.isEmpty() && (agent != "NONE") && (agent != "NO") && (agent != "N/A");
}

bool DicomImageInfo::hasSharpKernel() const
{
	QString value = kernel.trimmed().toUpper();
	QRegularExpressionMatch number = QRegularExpression("^[A-Z]{1,2}(\\d{2})").match(value);
	bool namedSharp = value.contains("LUNG") || value.contains("BONE") || value.contains("SHARP") || value.contains("DETAIL");
	bool numberedSharp = number.hasMatch() && (number.captured(1).toInt() >= 50);
	return namedSharp || numberedSharp;
}

bool DicomImageInfo::isChest() const
{
	QString value = bodyPart.toUpper();
	return value.contains("CHEST") || value.contains("THORAX") || value.contains("LUNG");
}

bool DicomImageInfo::isAbdomen() const
{
	QString value = bodyPart.toUpper();
	return value.contains("ABDOMEN") || value.contains("LIVER") || value.contains("ABD");
}

IMAGE_SUBTYPE DicomImageInfo::guessMRSubtype() const
{
	IMAGE_SUBTYPE retval = istEMPTY;
	bool hasTiming = (repetitionTime > 0) && (echoTime > 0);
	if (hasTiming && (inversionTime > 1500) && (repetitionTime > 4000))
	{
		retval = istMRFLAIR;
	}
	else if (hasTiming && (repetitionTime > 1500) && (echoTime > 60))
	{
		retval = istMRT2;
	}
	else if (hasTiming && (repetitionTime < 1000) && (echoTime < 30))
	{
		retval = istMRT1;
	}
	else if (hasTiming && (inversionTime > 500) && (inversionTime < 1300) && (echoTime < 10))
	{
		retval = istMRT1;
	}
	return retval;
}

QString DicomImageInfo::getSummary() const
{
	QStringList parts;
	if (this->isDerived())
	{
		parts << "derived";
	}
	if (!bodyPart.isEmpty())
	{
		parts << bodyPart.toLower();
	}
	if (this->hasContrast())
	{
		parts << "contrast";
	}
	if (!kernel.isEmpty())
	{
		parts << QString("kernel %1%2").arg(kernel, this->hasSharpKernel() ? " (sharp)" : "");
	}
	if (sliceThickness > 0)
	{
		parts << QString("%1 mm slices").arg(sliceThickness);
	}
	if (!radiopharmaceutical.isEmpty())
	{
		parts << radiopharmaceutical;
	}
	return parts.join(", ");
}

void DicomImageInfo::addXml(QDomNode& parentNode) const
{
	QDomDocument doc = parentNode.ownerDocument();
	QDomElement node = doc.createElement("dicomInfo");
	node.setAttribute("imageType", imageType.join("\\"));
	node.setAttribute("bodyPart", bodyPart);
	node.setAttribute("contrastAgent", contrastAgent);
	node.setAttribute("kernel", kernel);
	node.setAttribute("sliceThickness", sliceThickness);
	node.setAttribute("repetitionTime", repetitionTime);
	node.setAttribute("echoTime", echoTime);
	node.setAttribute("inversionTime", inversionTime);
	node.setAttribute("scanningSequence", scanningSequence);
	node.setAttribute("radiopharmaceutical", radiopharmaceutical);
	parentNode.appendChild(node);
}

void DicomImageInfo::parseXml(QDomNode& parentNode)
{
	QDomElement node = parentNode.namedItem("dicomInfo").toElement();
	if (!node.isNull())
	{
		QString types = node.attribute("imageType");
		imageType = types.isEmpty() ? QStringList() : types.split("\\");
		bodyPart = node.attribute("bodyPart");
		contrastAgent = node.attribute("contrastAgent");
		kernel = node.attribute("kernel");
		sliceThickness = node.attribute("sliceThickness").toDouble();
		repetitionTime = node.attribute("repetitionTime").toDouble();
		echoTime = node.attribute("echoTime").toDouble();
		inversionTime = node.attribute("inversionTime").toDouble();
		scanningSequence = node.attribute("scanningSequence");
		radiopharmaceutical = node.attribute("radiopharmaceutical");
	}
}

} // namespace cx
