// @otlicense
// File: DataSourceVtkComplex.cpp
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

#include "DataSourceVtkComplex.h"
#include "OTModelEntities/EntityBase.h"
#include "OTModelEntities/EntityResultVtkComplex.h"

#include <vtkNew.h>
#include <vtkStructuredGrid.h>
#include <vtkRectilinearGrid.h>
#include <vtkStructuredGridReader.h>
#include <vtkXMLRectilinearGridReader.h>
#include <vtkDataArray.h>
#include <vtkDoubleArray.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>
#include <vtkFloatArray.h>
#include <vtkCell.h>
#include <vtkCellData.h>
#include <vtkTriangle.h>
#include <vtkTetra.h>

#include <array>
#include <cmath>
#include <numbers>

DataSourceVtkComplex::DataSourceVtkComplex()
{
	vtkGridAbs = vtkRectilinearGrid::New();
	vtkGridArg = vtkRectilinearGrid::New();
}

DataSourceVtkComplex::~DataSourceVtkComplex()
{
	FreeMemory();

	vtkGridAbs->Delete();
	vtkGridAbs = nullptr;

	vtkGridArg->Delete();
	vtkGridArg = nullptr;
}

bool DataSourceVtkComplex::loadData(EntityBase* resultEntity, EntityBase* meshEntity)
{
	EntityResultVtkComplex* cartesianMesh = dynamic_cast<EntityResultVtkComplex *>(resultEntity);

	if (cartesianMesh != nullptr)
	{
		return loadData(cartesianMesh);
	}

	assert(0);
	return false;
}

bool DataSourceVtkComplex::loadData(EntityResultVtkComplex* resultData)
{
	FreeMemory();

	assert(resultData != nullptr);

	std::string quantityName;
	EntityResultVtkComplex::eQuantityType quantityType = EntityResultVtkComplex::VECTOR_COMPLEX_MAG_PHASE;
	std::vector<char> dataAbs;
	std::vector<char> dataArg;

	resultData->getComplexData(quantityName, quantityType, dataAbs, dataArg);
	scaleFactor = resultData->getScaleFactor();
	normalizationFactor = resultData->getNormalizationFactor();

	if (dataAbs.empty() || dataArg.empty()) return false;

	vtkXMLRectilinearGridReader* gridReaderAbs = vtkXMLRectilinearGridReader::New();

	std::string inputAbs(dataAbs.data());
	gridReaderAbs->SetInputString(inputAbs);
	gridReaderAbs->ReadFromInputStringOn();
	gridReaderAbs->Update();

	if (vtkGridAbs != nullptr)
	{
		vtkGridAbs->Delete();
	}

	vtkGridAbs = gridReaderAbs->GetOutput();
	vtkGridAbs->Register(nullptr);
	gridReaderAbs->Delete();

	vtkXMLRectilinearGridReader* gridReaderArg = vtkXMLRectilinearGridReader::New();

	std::string inputArg(dataArg.data());
	gridReaderArg->SetInputString(inputArg);
	gridReaderArg->ReadFromInputStringOn();
	gridReaderArg->Update();

	if (vtkGridArg != nullptr)
	{
		vtkGridArg->Delete();
	}

	vtkGridArg = gridReaderArg->GetOutput();
	vtkGridArg->Register(nullptr);
	gridReaderArg->Delete();

	// In the following, we assume that the structure of the abs and the arg data is identical. Therefore it is sufficient to chek the abs part only.
	for (int index = 0; index < vtkGridAbs->GetCellData()->GetNumberOfArrays(); index++)
	{
		std::string name = vtkGridAbs->GetCellData()->GetArrayName(index);

		if (name == quantityName)
		{
			if (quantityType == EntityResultVtkComplex::VECTOR_COMPLEX_MAG_PHASE)
			{
				vtkGridAbs->GetCellData()->SetActiveAttribute(index, vtkDataSetAttributes::VECTORS);
				vtkGridArg->GetCellData()->SetActiveAttribute(index, vtkDataSetAttributes::VECTORS);
				hasCellVector = true;
			}
			else
			{
				assert(0); // Unknown data type
			}
		}
	}

	for (int index = 0; index < vtkGridAbs->GetPointData()->GetNumberOfArrays(); index++)
	{
		std::string name = vtkGridAbs->GetPointData()->GetArrayName(index);

		if (name == quantityName)
		{
			if (quantityType == EntityResultVtkComplex::VECTOR_COMPLEX_MAG_PHASE)
			{
				vtkGridAbs->GetPointData()->SetActiveAttribute(index, vtkDataSetAttributes::VECTORS);
				vtkGridArg->GetPointData()->SetActiveAttribute(index, vtkDataSetAttributes::VECTORS);
				hasPointVector = true;
			}
			else
			{
				assert(0); // Unknown data type
			}
		}
	}

	// Incorporate the normalization factor

	const double normalizationMagnitude = std::abs(normalizationFactor);
	const double normalizationPhase = std::arg(normalizationFactor);  // In radian

	if (!std::isfinite(normalizationMagnitude) ||
		!std::isfinite(normalizationPhase))
	{
		return false;
	}

	auto normalizeArrays =
		[&](vtkDataSetAttributes* absData,
			vtkDataSetAttributes* argData) -> bool
		{
			vtkDataArray* absArray =
				absData->GetArray(quantityName.c_str());

			vtkDataArray* argArray =
				argData->GetArray(quantityName.c_str());

			// The quantity need not exist in both CellData and PointData.
			if (absArray == nullptr && argArray == nullptr)
			{
				return true;
			}

			if (absArray == nullptr || argArray == nullptr)
			{
				return false;
			}

			if (absArray->GetNumberOfTuples() != argArray->GetNumberOfTuples() ||
				absArray->GetNumberOfComponents() != argArray->GetNumberOfComponents())
			{
				return false;
			}

			const vtkIdType numberOfTuples = absArray->GetNumberOfTuples();
			const int numberOfComponents = absArray->GetNumberOfComponents();

			for (vtkIdType tuple = 0; tuple < numberOfTuples; ++tuple)
			{
				for (int component = 0; component < numberOfComponents; ++component)
				{
					const double magnitude =
						absArray->GetComponent(tuple, component);

					const double phase =
						argArray->GetComponent(tuple, component);

					absArray->SetComponent(
						tuple, component,
						magnitude * normalizationMagnitude);

					argArray->SetComponent(
						tuple, component,
						phase + normalizationPhase);
				}
			}

			absArray->Modified();
			argArray->Modified();

			return true;
		};

	if (!normalizeArrays(
		vtkGridAbs->GetCellData(),
		vtkGridArg->GetCellData()))
	{
		return false;
	}

	if (!normalizeArrays(
		vtkGridAbs->GetPointData(),
		vtkGridArg->GetPointData()))
	{
		return false;
	}

	vtkGridAbs->Modified();
	vtkGridArg->Modified();

	return true;
}

namespace {

using Quantity = PropertiesVisCartesianVector::VisualizationQuantity;

constexpr std::array<const char*, 4> surfaceFieldNames = {"SurfaceReal", "SurfaceImaginary", "SurfaceMagnitude", "SurfacePhase"};

vtkSmartPointer<vtkDataSet> prepareComplexSurfaceField(vtkRectilinearGrid& magnitudeGrid, vtkRectilinearGrid& phaseGrid,
	double scale, bool cellData)
{
	auto* magnitudes = cellData ? magnitudeGrid.GetCellData()->GetVectors() : magnitudeGrid.GetPointData()->GetVectors();
	auto* phases = cellData ? phaseGrid.GetCellData()->GetVectors() : phaseGrid.GetPointData()->GetVectors();
	if (magnitudes == nullptr || phases == nullptr || magnitudes->GetNumberOfTuples() != phases->GetNumberOfTuples())
	{
		return nullptr;
	}

	std::array<vtkSmartPointer<vtkDoubleArray>, surfaceFieldNames.size()> fields;
	for (size_t i = 0; i < fields.size(); ++i)
	{
		fields[i] = vtkSmartPointer<vtkDoubleArray>::New();
		fields[i]->SetName(surfaceFieldNames[i]);
		fields[i]->SetNumberOfComponents(3);
		fields[i]->SetNumberOfTuples(magnitudes->GetNumberOfTuples());
	}
	for (vtkIdType i = 0; i < magnitudes->GetNumberOfTuples(); ++i)
	{
		for (int axis = 0; axis < 3; ++axis)
		{
			const double magnitude = magnitudes->GetComponent(i, axis);
			const double phase = phases->GetComponent(i, axis);
			const double degrees = phase * 180.0 / std::numbers::pi;
			fields[0]->SetTypedComponent(i, axis, magnitude * std::cos(phase));
			fields[1]->SetTypedComponent(i, axis, magnitude * std::sin(phase));
			fields[2]->SetTypedComponent(i, axis, magnitude);
			fields[3]->SetTypedComponent(i, axis, degrees - 360.0 * std::floor((degrees + 180.0) / 360.0));
		}
	}

	vtkNew<vtkRectilinearGrid> grid;
	grid->CopyStructure(&magnitudeGrid);
	vtkDataSetAttributes* attributes = cellData ? static_cast<vtkDataSetAttributes*>(grid->GetCellData())
		: static_cast<vtkDataSetAttributes*>(grid->GetPointData());
	for (const auto& field : fields)
	{
		attributes->AddArray(field);
	}
	return prepareSurfaceContourField(*grid, scale, cellData);
}

} // namespace

vtkSmartPointer<vtkPolyData> DataSourceVtkComplex::getSurfaceContour(ot::ApplicationBase& application,
	EntityVis2D3D& visEntity, Quantity quantity, double phase)
{
	auto samples = m_surfaceContour.getSamples(application, visEntity, *vtkGridAbs, [this]()
	{
		return prepareComplexSurfaceField(*vtkGridAbs, *vtkGridArg, scaleFactor, hasCellVector);
	}, SurfaceContourSampling::InsideBodyPointVectors);
	auto result = vtkSmartPointer<vtkPolyData>::New();
	result->ShallowCopy(samples);
	if (result->GetNumberOfPoints() == 0)
	{
		return result;
	}

	auto* attributes = result->GetPointData();
	switch (quantity)
	{
	case Quantity::REAL:
		attributes->SetActiveVectors(surfaceFieldNames[0]);
		break;
	case Quantity::IMAG:
		attributes->SetActiveVectors(surfaceFieldNames[1]);
		break;
	case Quantity::MAG:
		attributes->SetActiveVectors(surfaceFieldNames[2]);
		break;
	case Quantity::PHASE:
		attributes->SetActiveVectors(surfaceFieldNames[3]);
		break;
	case Quantity::PHASE_PROJECTION:
	{
		const auto* real = vtkDoubleArray::SafeDownCast(attributes->GetArray(surfaceFieldNames[0]));
		const auto* imaginary = vtkDoubleArray::SafeDownCast(attributes->GetArray(surfaceFieldNames[1]));
		if (real == nullptr || imaginary == nullptr)
		{
			return vtkSmartPointer<vtkPolyData>::New();
		}

		// Spatial interpolation is linear. Project the cached real and
		// imaginary samples on the surface for exp(+i omega t).
		const double radians = phase * std::numbers::pi / 180.0;
		const double realFactor = std::cos(radians);
		const double imaginaryFactor = -std::sin(radians);
		vtkNew<vtkDoubleArray> projection;
		projection->SetName("DisplayField");
		projection->SetNumberOfComponents(3);
		projection->SetNumberOfTuples(result->GetNumberOfPoints());
		for (vtkIdType i = 0; i < result->GetNumberOfPoints(); ++i)
		{
			for (int axis = 0; axis < 3; ++axis)
			{
				projection->SetTypedComponent(i, axis, real->GetTypedComponent(i, axis) * realFactor
					+ imaginary->GetTypedComponent(i, axis) * imaginaryFactor);
			}
		}
		attributes->SetVectors(projection);
		break;
	}
	default:
		return vtkSmartPointer<vtkPolyData>::New();
	}
	return result;
}

void DataSourceVtkComplex::FreeMemory(void)
{
	m_surfaceContour.clear();
	vtkGridAbs->SetDimensions(0, 0, 0);

	vtkGridAbs->SetXCoordinates(nullptr);
	vtkGridAbs->SetYCoordinates(nullptr);
	vtkGridAbs->SetZCoordinates(nullptr);

	vtkGridAbs->GetPointData()->Initialize();
	vtkGridAbs->GetCellData()->Initialize();

	vtkGridArg->SetDimensions(0, 0, 0);

	vtkGridArg->SetXCoordinates(nullptr);
	vtkGridArg->SetYCoordinates(nullptr);
	vtkGridArg->SetZCoordinates(nullptr);

	vtkGridArg->GetPointData()->Initialize();
	vtkGridArg->GetCellData()->Initialize();

	hasPointScalar = false;
	hasCellScalar  = false;
	hasPointVector = false;
	hasCellVector  = false;
}

double DataSourceVtkComplex::GetXMinCoordinate()
{
	return vtkGridAbs->GetBounds()[0] * scaleFactor;
}

double DataSourceVtkComplex::GetYMinCoordinate()
{
	return vtkGridAbs->GetBounds()[2] * scaleFactor;
}

double DataSourceVtkComplex::GetZMinCoordinate()
{
	return vtkGridAbs->GetBounds()[4] * scaleFactor;
}

double DataSourceVtkComplex::GetXMaxCoordinate()
{
	return vtkGridAbs->GetBounds()[1] * scaleFactor;
}

double DataSourceVtkComplex::GetYMaxCoordinate()
{
	return vtkGridAbs->GetBounds()[3] * scaleFactor;
}

double DataSourceVtkComplex::GetZMaxCoordinate()
{
	return vtkGridAbs->GetBounds()[5] * scaleFactor;
}
