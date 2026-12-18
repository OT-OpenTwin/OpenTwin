// @otlicense
// File: DataSourceVtkScalar.cpp
// 
// License:
// Copyright 2025 by OpenTwin
//  
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//  
//     http://www.apache.org/licenses/LICENSE-2.0
//  
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
// @otlicense-end

#include "DataSourceVtkScalar.h"
#include "OTCore/Logging/Logger.h"
#include "OTModelEntities/EntityResultVtkScalar.h"

#include <vtkCellData.h>
#include <vtkDoubleArray.h>
#include <vtkErrorCode.h>
#include <vtkNew.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>
#include <vtkRectilinearGrid.h>
#include <vtkXMLRectilinearGridReader.h>

#include <cmath>
#include <memory>

namespace
{
	bool activateScalar(vtkDataSetAttributes* attributes, const std::string& name, vtkIdType tuples)
	{
		auto* array = attributes->GetArray(name.c_str());
		if (array == nullptr || array->GetNumberOfComponents() != 1 || array->GetNumberOfTuples() != tuples)
		{
			attributes->SetActiveAttribute(-1, vtkDataSetAttributes::SCALARS);
			return false;
		}

		attributes->SetActiveScalars(name.c_str());
		return true;
	}

	vtkSmartPointer<vtkDoubleArray> scaleCoordinates(vtkDataArray* coordinates, double factor)
	{
		auto scaled = vtkSmartPointer<vtkDoubleArray>::New();
		scaled->SetNumberOfValues(coordinates->GetNumberOfTuples());
		for (vtkIdType i = 0; i < coordinates->GetNumberOfTuples(); ++i)
		{
			scaled->SetValue(i, coordinates->GetTuple1(i) * factor);
		}
		return scaled;
	}
}

bool DataSourceVtkScalar::loadData(EntityBase* resultEntity, EntityBase*)
{
	surfaceContour.clear();
	vtkGrid = nullptr;
	hasCellScalar = false;
	sampleInsideBody = false;

	std::unique_ptr<EntityResultVtkScalar> result(dynamic_cast<EntityResultVtkScalar*>(resultEntity));
	if (!result || result->getData().empty())
	{
		return false;
	}

	const double scaleFactor = result->getScaleFactor();
	if (!std::isfinite(scaleFactor) || scaleFactor <= 0.0)
	{
		OT_LOG_E("Invalid coordinate scale for scalar VTK result");
		return false;
	}

	const auto& bytes = result->getData();
	vtkNew<vtkXMLRectilinearGridReader> reader;
	reader->ReadFromInputStringOn();
	reader->SetInputString(std::string(bytes.data(), bytes.size()));
	reader->Update();

	auto* grid = reader->GetOutput();
	if (reader->GetErrorCode() != vtkErrorCode::NoError || grid == nullptr || grid->GetNumberOfPoints() == 0)
	{
		OT_LOG_E("Unable to read scalar VTK rectilinear grid");
		return false;
	}

	const auto& name = result->getQuantityName();
	sampleInsideBody = name.starts_with("SAR");
	const bool hasPointScalar = activateScalar(grid->GetPointData(), name, grid->GetNumberOfPoints());
	hasCellScalar = activateScalar(grid->GetCellData(), name, grid->GetNumberOfCells());

	if (!hasPointScalar && !hasCellScalar)
	{
		OT_LOG_E("Scalar VTK result has no valid array named " + name);
		return false;
	}

	if (scaleFactor != 1.0)
	{
		grid->SetXCoordinates(scaleCoordinates(grid->GetXCoordinates(), scaleFactor));
		grid->SetYCoordinates(scaleCoordinates(grid->GetYCoordinates(), scaleFactor));
		grid->SetZCoordinates(scaleCoordinates(grid->GetZCoordinates(), scaleFactor));
	}

	vtkGrid = grid;
	return true;
}

vtkRectilinearGrid* DataSourceVtkScalar::GetVtkGrid() const
{
	return vtkGrid;
}

vtkSmartPointer<vtkPolyData> DataSourceVtkScalar::getSurfaceContour(ot::ApplicationBase& application, EntityVis2D3D& visEntity)
{
	if (vtkGrid == nullptr)
	{
		return vtkSmartPointer<vtkPolyData>::New();
	}

	// The scalar reader has already converted the coordinates to model units.
	const auto sampling = !sampleInsideBody ? SurfaceContourSampling::Interpolated
		: hasCellScalar ? SurfaceContourSampling::InsideBodyCellScalars : SurfaceContourSampling::InsideBodyPointScalars;
	return surfaceContour.getSamples(application, visEntity, *vtkGrid, [this]()
	{
		return prepareSurfaceContourField(*vtkGrid, 1.0, hasCellScalar && !sampleInsideBody);
	}, sampling);
}
