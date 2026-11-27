/*=========================================================================
This file is part of CustusX, an Image Guided Therapy Application.

Copyright (c) SINTEF Department of Medical Technology.
All rights reserved.

CustusX is released under a BSD 3-Clause license.

See Lisence.txt (https://github.com/SINTEFMedtek/CustusX/blob/master/License.txt) for details.
=========================================================================*/

#include "cxLiverMeshDeformer.h"

#include <algorithm>
#include <cmath>
#include <QFile>
#include <QStringList>
#include <QTextStream>
#include <vtkImageData.h>
#include <vtkMetaImageReader.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include "cxCustomMetaImage.h"

namespace cx
{

namespace
{
QStringList readValues(QString line)
{
	QString inside = line.trimmed().mid(1);
	inside.chop(1);
	QTextStream stream(&inside);
	QStringList retval;
	QString value;
	stream >> value;
	while (!value.isEmpty())
	{
		retval << value;
		value.clear();
		stream >> value;
	}
	return retval;
}
}

bool LiverMeshDeformer::writeFieldParameters(QString transformParameters, QString output, double spacing)
{
	QFile input(transformParameters);
	bool ok = input.open(QIODevice::ReadOnly | QIODevice::Text);
	QStringList lines;
	QStringList size;
	QStringList oldSpacing;
	while (ok && !input.atEnd())
	{
		QString line = QString::fromUtf8(input.readLine()).trimmed();
		QStringList values = readValues(line);
		QString key = values.isEmpty() ? QString() : values.takeFirst();
		size = (key == "Size") ? values : size;
		oldSpacing = (key == "Spacing") ? values : oldSpacing;
		if ((key != "Size") && (key != "Spacing") && (key != "ResultImageFormat"))
		{
			lines << line;
		}
	}
	ok = ok && (size.size() == 3) && (oldSpacing.size() == 3);
	QStringList newSize;
	QStringList newSpacing;
	for (int i = 0; ok && (i < 3); ++i)
	{
		double extent = (size[i].toDouble() - 1) * oldSpacing[i].toDouble();
		double step = std::max(spacing, oldSpacing[i].toDouble());
		newSize << QString::number(int(std::ceil(extent / step)) + 1);
		newSpacing << QString::number(step, 'g', 12);
	}
	lines << QString("(Size %1)").arg(newSize.join(" "));
	lines << QString("(Spacing %1)").arg(newSpacing.join(" "));
	lines << "(ResultImageFormat \"mhd\")";
	QFile file(output);
	ok = ok && file.open(QIODevice::WriteOnly | QIODevice::Text);
	if (ok)
	{
		QTextStream stream(&file);
		stream << lines.join("\n") << "\n";
	}
	return ok;
}

LiverMeshDeformer::Field LiverMeshDeformer::readField(QString mhdFile)
{
	Field retval;
	vtkSmartPointer<vtkMetaImageReader> reader = vtkSmartPointer<vtkMetaImageReader>::New();
	reader->SetFileName(mhdFile.toLocal8Bit().constData());
	reader->Update();
	bool ok = QFile::exists(mhdFile) && reader->GetOutput() && (reader->GetOutput()->GetNumberOfScalarComponents() == 3);
	if (ok)
	{
		retval.displacement = vtkImageDataPtr::New();
		retval.displacement->DeepCopy(reader->GetOutput());
		retval.displacement->SetOrigin(0, 0, 0);
		retval.physical_M_local = CustomMetaImage::create(mhdFile)->readTransform();
	}
	return retval;
}

Vector3D LiverMeshDeformer::getDisplacement(const Field& field, Vector3D point)
{
	Vector3D local = field.physical_M_local.inv().coord(point);
	int* dims = field.displacement->GetDimensions();
	double* spacing = field.displacement->GetSpacing();
	int i0[3];
	double t[3];
	for (int i = 0; i < 3; ++i)
	{
		double index = std::min(std::max(local[i] / spacing[i], 0.0), double(dims[i] - 1));
		i0[i] = std::min(int(std::floor(index)), std::max(dims[i] - 2, 0));
		t[i] = index - i0[i];
	}
	Vector3D retval = Vector3D::Zero();
	for (int corner = 0; corner < 8; ++corner)
	{
		int offset[3] = {corner & 1, (corner >> 1) & 1, (corner >> 2) & 1};
		double weight = 1;
		int index[3];
		for (int i = 0; i < 3; ++i)
		{
			weight *= offset[i] ? t[i] : (1 - t[i]);
			index[i] = std::min(i0[i] + offset[i], dims[i] - 1);
		}
		for (int c = 0; (c < 3) && (weight > 0); ++c)
		{
			retval[c] += weight * field.displacement->GetScalarComponentAsDouble(index[0], index[1], index[2], c);
		}
	}
	return retval;
}

Vector3D LiverMeshDeformer::invert(const Field& field, Vector3D target)
{
	Vector3D retval = target - getDisplacement(field, target);
	double change = 1;
	for (int i = 0; (i < 30) && (change > 0.01); ++i)
	{
		Vector3D next = target - getDisplacement(field, retval);
		change = (next - retval).norm();
		retval = next;
	}
	return retval;
}

vtkPolyDataPtr LiverMeshDeformer::deform(const Field& field, vtkPolyDataPtr input, Transform3D field_M_input, Transform3D output_M_field)
{
	vtkPolyDataPtr retval = vtkPolyDataPtr::New();
	retval->DeepCopy(input);
	vtkPoints* points = retval->GetPoints();
	vtkIdType count = points ? points->GetNumberOfPoints() : 0;
	for (vtkIdType i = 0; i < count; ++i)
	{
		Vector3D target = field_M_input.coord(Vector3D(points->GetPoint(i)));
		Vector3D moved = output_M_field.coord(invert(field, target));
		points->SetPoint(i, moved.data());
	}
	retval->Modified();
	return retval;
}

} /* namespace cx */
