// @otlicense
// File: DataSourceUnstructuredMesh.cpp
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

#include "DataSourceUnstructuredMesh.h"
#include "VtkSurfaceContourSampling.h"
#include "OTModelAPI/ModelServiceAPI.h"
#include "OTServiceFoundation/ApplicationBase.h"
#include "OTServiceFoundation/UiComponent.h"
#include "OTModelEntities/EntityBase.h"
#include "OTModelEntities/EntityResultUnstructuredMesh.h"
#include "OTModelEntities/EntityResultUnstructuredMeshData.h"
#include "OTModelEntities/EntityResultUnstructuredMeshVtk.h"

#include <vtkNew.h>
#include <vtkStructuredGrid.h>
#include <vtkRectilinearGrid.h>
#include <vtkStructuredGridReader.h>
#include <vtkDataArray.h>
#include <vtkDoubleArray.h>
#include <vtkPointData.h>
#include <vtkFloatArray.h>
#include <vtkCell.h>
#include <vtkCellData.h>
#include <vtkCellDataToPointData.h>
#include <vtkDataSetSurfaceFilter.h>
#include <vtkCleanPolyData.h>
#include <vtkExtractCells.h>
#include <vtkIdList.h>
#include <vtkSelectEnclosedPoints.h>
#include <vtkExtractCellsByType.h>
#include <vtkPolyData.h>
#include <vtkPointData.h>
#include <vtkPolyDataNormals.h>
#include <vtkTriangleFilter.h>
#include <vtkTriangle.h>
#include <vtkTetra.h>
#include <vtkXMLUnstructuredGridReader.h>

DataSourceUnstructuredMesh::DataSourceUnstructuredMesh()
{
	vtkGrid = vtkUnstructuredGrid::New();
}

DataSourceUnstructuredMesh::~DataSourceUnstructuredMesh()
{
	FreeMemory();

	vtkGrid->Delete();
	vtkGrid = nullptr;
}

bool DataSourceUnstructuredMesh::loadMeshData(EntityBase* meshEntity)
{
	FreeMemory();
	auto meshData = dynamic_cast<EntityResultUnstructuredMesh*>(meshEntity);
	assert(meshData != nullptr);
	tetMeshSnapshot = meshData->getTetMeshSnapshot();

	size_t numberPoints = 0;
	double* pointsX = nullptr, * pointsY = nullptr, * pointsZ = nullptr;
	meshData->GetPointCoordData(numberPoints, pointsX, pointsY, pointsZ);

	if (pointsX == nullptr || pointsY == nullptr || pointsZ == nullptr) return false;

	vtkPoints* points = vtkPoints::New();

	//points->SetNumberOfPoints(numberPoints);
	for (size_t index = 0; index < numberPoints; index++)
	{
		points->InsertNextPoint(pointsX[index], pointsY[index], pointsZ[index]);
	}

	delete[] pointsX; pointsX = nullptr;
	delete[] pointsY; pointsY = nullptr;
	delete[] pointsZ; pointsZ = nullptr;

	size_t numberCells = 0;
	size_t sizeCellData = 0;
	int* cellData = nullptr;
	meshData->GetCellData(numberCells, sizeCellData, cellData);

	if (cellData == nullptr) return false;

	if (cellData[0] == 3)
	{
		vtkCellArray* cellArray = vtkCellArray::New();
		size_t index = 0;

		for (size_t cell = 0; cell < numberCells; cell++)
		{
			vtkSmartPointer<vtkTriangle> triangle = vtkSmartPointer<vtkTriangle>::New();
			assert(cellData[index] == 3); // Ensure that we have three nodes
			triangle->GetPointIds()->SetId(0, cellData[index + 1]);
			triangle->GetPointIds()->SetId(1, cellData[index + 2]);
			triangle->GetPointIds()->SetId(2, cellData[index + 3]);
			assert(cellData[index + 4] == 5); // Ensure that we have a triangle type
			index += 5;
			cellArray->InsertNextCell(triangle);
		}

		vtkGrid->SetPoints(points);
		vtkGrid->SetCells(VTK_TRIANGLE, cellArray);

	}
	else if (cellData[0] == 4)
	{
		vtkCellArray* cellArray = vtkCellArray::New();
		size_t index = 0;

		for (size_t cell = 0; cell < numberCells; cell++)
		{
			vtkSmartPointer<vtkTetra> tetra = vtkSmartPointer<vtkTetra>::New();
			assert(cellData[index] == 4); // Ensure that we have four nodes
			tetra->GetPointIds()->SetId(0, cellData[index + 1]);
			tetra->GetPointIds()->SetId(1, cellData[index + 2]);
			tetra->GetPointIds()->SetId(2, cellData[index + 3]);
			tetra->GetPointIds()->SetId(3, cellData[index + 4]);
			assert(cellData[index + 5] == 10); // Ensure that we have a tetrahedron type

			index += 6;
			cellArray->InsertNextCell(tetra);
		}

		vtkGrid->SetPoints(points);
		vtkGrid->SetCells(VTK_TETRA, cellArray);
	}
	else
	{
		return false;
	}

	return true;
}


bool DataSourceUnstructuredMesh::loadResultData(EntityBase* resultEntity)
{
	auto resultData = dynamic_cast<EntityResultUnstructuredMeshData*>(resultEntity);
	assert(resultData != nullptr);

	size_t lenPointScalar = 0;
	size_t lenPointVector = 0;
	size_t lenCellScalar  = 0;
	size_t lenCellVector  = 0;

	float* pointScalar = nullptr;
	float* pointVector = nullptr;
	float* cellScalar  = nullptr;
	float* cellVector  = nullptr;

	resultData->getData(lenPointScalar, pointScalar, lenPointVector, pointVector, lenCellScalar, cellScalar, lenCellVector, cellVector);

	if (pointScalar == nullptr && pointVector == nullptr && cellScalar == nullptr && cellVector == nullptr) return false;

	vtkNew<vtkDoubleArray> pointScalarData, pointVectorData, cellScalarData, cellVectorData;

	pointScalarData->SetName("PointScalar");
	pointVectorData->SetName("PointVector");
	cellScalarData->SetName("CellScalar");
	cellVectorData->SetName("CellVector");

	buildScalarArray(lenPointScalar, pointScalar, pointScalarData);
	buildScalarArray(lenCellScalar, cellScalar, cellScalarData);

	buildVectorArray(lenPointVector, pointVector, pointVectorData);
	buildVectorArray(lenCellVector, cellVector, cellVectorData);

	if (pointScalar != nullptr)
	{
		vtkGrid->GetPointData()->SetScalars(pointScalarData);
		vtkGrid->GetPointData()->Update();
		hasPointScalar = true;
	}

	if (cellScalar != nullptr)
	{
		vtkGrid->GetCellData()->SetScalars(cellScalarData);
		vtkGrid->GetCellData()->Update();
		hasCellScalar = true;
	}

	if (pointVector != nullptr)
	{
		vtkGrid->GetPointData()->AddArray(pointVectorData);
	 	vtkGrid->GetPointData()->SetActiveVectors("PointVector");
		vtkGrid->GetPointData()->Update();
		hasPointVector = true;
	}

	if (cellVector != nullptr)
	{
		vtkGrid->GetCellData()->AddArray(cellVectorData);
	 	vtkGrid->GetCellData()->SetActiveVectors("CellVector");
		vtkGrid->GetCellData()->Update();
		hasCellVector = true;
	}

	return true;
}

void DataSourceUnstructuredMesh::buildScalarArray(size_t length, float *data, vtkNew<vtkDoubleArray> &dataArray)
{
	if (length == 0) return;
	assert(data != nullptr);

	dataArray->SetNumberOfComponents(1);
	dataArray->SetNumberOfTuples(length);

	size_t index = 0;
	for (int i = 0; i < length; i++)
	{
		dataArray->SetTuple1(i, data[index]);
		index++;
	}
}

void DataSourceUnstructuredMesh::buildVectorArray(size_t length, float* data, vtkNew<vtkDoubleArray>& dataArray)
{
	if (length == 0) return;
	assert(data != nullptr);

	dataArray->SetNumberOfComponents(3);
	dataArray->SetNumberOfTuples(length / 3);

	size_t index = 0;
	for (int i = 0; i < length / 3; i++)
	{
		dataArray->SetTuple3(i, data[index], data[index + 1], data[index + 2]);
		index += 3;
	}
}

bool DataSourceUnstructuredMesh::loadData(EntityBase* resultEntity, EntityBase* meshEntity)
{
	if (dynamic_cast<EntityResultUnstructuredMeshData*>(resultEntity) != nullptr)
	{
		return loadData(dynamic_cast<EntityResultUnstructuredMeshData*>(resultEntity), meshEntity);
	}
	else if (dynamic_cast<EntityResultUnstructuredMeshVtk*>(resultEntity) != nullptr)
	{
		return loadData(dynamic_cast<EntityResultUnstructuredMeshVtk*>(resultEntity));
	}

	assert(0); // Unknown result type
	return false;
}
		
bool DataSourceUnstructuredMesh::loadData(EntityResultUnstructuredMeshData* resultData, EntityBase* meshEntity)
{
	// First, load the mesh data
	EntityResultUnstructuredMesh* meshData = dynamic_cast<EntityResultUnstructuredMesh*>(meshEntity);

	if (meshData == nullptr)
	{
		assert(0); // Unable to read the mesh data
		return false;
	}

	// Now build the vtk grid from the mesh data
	bool success = loadMeshData(meshEntity);

	delete meshData;
	meshData = nullptr;

	if (!success) return false;

	// Now, load the result data from the data base
	if (resultData == nullptr)
	{
		assert(0); // Wrong data type
		return false;
	}

	success = loadResultData(resultData);

	delete resultData;
	resultData = nullptr;

	return success;
}

bool DataSourceUnstructuredMesh::loadData(EntityResultUnstructuredMeshVtk* resultData)
{
	FreeMemory();

	assert(resultData != nullptr);

	std::string quantityName;
	EntityResultUnstructuredMeshVtk::eQuantityType quantityType = EntityResultUnstructuredMeshVtk::SCALAR;
	std::vector<char> data;

	resultData->getData(quantityName, quantityType, data);

	if (data.empty()) return false;

	vtkXMLUnstructuredGridReader *unstructuredGridReader = vtkXMLUnstructuredGridReader::New();

	std::string input(data.data());
	unstructuredGridReader->SetInputString(input);
	unstructuredGridReader->ReadFromInputStringOn();
	unstructuredGridReader->Update();

	vtkGrid->Delete();
	vtkGrid = unstructuredGridReader->GetOutput();

	for (int index = 0; index < vtkGrid->GetCellData()->GetNumberOfArrays(); index++)
	{
		std::string name = vtkGrid->GetCellData()->GetArrayName(index);

		if (name == quantityName)
		{
			if (quantityType == EntityResultUnstructuredMeshVtk::SCALAR)
			{
				vtkGrid->GetCellData()->SetActiveAttribute(index, vtkDataSetAttributes::SCALARS);
				hasCellScalar = true;
			}
			else if (quantityType == EntityResultUnstructuredMeshVtk::VECTOR)
			{
				vtkGrid->GetCellData()->SetActiveAttribute(index, vtkDataSetAttributes::VECTORS);
				hasCellVector = true;
			}
			else
			{
				assert(0); // Unknown data type
			}
		}
	}

	for (int index = 0; index < vtkGrid->GetPointData()->GetNumberOfArrays(); index++)
	{
		std::string name = vtkGrid->GetPointData()->GetArrayName(index);

		if (name == quantityName)
		{
			if (quantityType == EntityResultUnstructuredMeshVtk::SCALAR)
			{
				vtkGrid->GetPointData()->SetActiveAttribute(index, vtkDataSetAttributes::SCALARS);
				hasPointScalar = true;
			}
			else if (quantityType == EntityResultUnstructuredMeshVtk::VECTOR)
			{
				vtkGrid->GetPointData()->SetActiveAttribute(index, vtkDataSetAttributes::VECTORS);
				hasPointVector = true;
			}
			else
			{
				assert(0); // Unknown data type
			}
		}
	}

	return true;
}

namespace {

bool isTetrahedron(int type)
{
	return type == VTK_TETRA || type == VTK_QUADRATIC_TETRA;
}

vtkSmartPointer<vtkIdList> findBodyTetrahedra(vtkUnstructuredGrid& grid, vtkPolyData& body)
{
	vtkNew<vtkCleanPolyData> clean;
	clean->SetInputData(&body);
	clean->Update();

	auto cells = vtkSmartPointer<vtkIdList>::New();
	auto* closedSurface = clean->GetOutput();
	if (closedSurface->GetNumberOfPolys() == 0 || !vtkSelectEnclosedPoints::IsSurfaceClosed(closedSurface))
	{
		return nullptr;
	}

	double bounds[6];
	closedSurface->GetBounds(bounds);
	vtkNew<vtkPoints> centres;
	centres->SetDataTypeToDouble();
	vtkNew<vtkIdList> candidates;
	vtkNew<vtkIdList> pointIDs;
	for (vtkIdType cell = 0; cell < grid.GetNumberOfCells(); ++cell)
	{
		if (!isTetrahedron(grid.GetCellType(cell)))
		{
			continue;
		}

		grid.GetCellPoints(cell, pointIDs);
		double centre[3] = {};
		for (int corner = 0; corner < 4; ++corner)
		{
			double point[3];
			grid.GetPoint(pointIDs->GetId(corner), point);
			for (int axis = 0; axis < 3; ++axis)
			{
				centre[axis] += 0.25 * point[axis];
			}
		}

		if (centre[0] >= bounds[0] && centre[0] <= bounds[1] &&
			centre[1] >= bounds[2] && centre[1] <= bounds[3] &&
			centre[2] >= bounds[4] && centre[2] <= bounds[5])
		{
			centres->InsertNextPoint(centre);
			candidates->InsertNextId(cell);
		}
	}

	if (candidates->GetNumberOfIds() == 0)
	{
		return cells;
	}

	// Classify in one VTK operation so it can share its locator and
	// use the configured SMP backend across the candidate points.
	vtkNew<vtkPolyData> queryPoints;
	queryPoints->SetPoints(centres);
	vtkNew<vtkSelectEnclosedPoints> inside;
	inside->SetInputData(queryPoints);
	inside->SetSurfaceData(closedSurface);
	inside->Update();

	for (vtkIdType i = 0; i < candidates->GetNumberOfIds(); ++i)
	{
		if (inside->IsInside(i))
		{
			cells->InsertNextId(candidates->GetId(i));
		}
	}
	return cells;
}

} // namespace

vtkSmartPointer<vtkPolyData> buildTetrahedralContourSurface(vtkUnstructuredGrid& grid, bool cellData, vtkPolyData* body)
{
	if (grid.GetNumberOfCells() == 0)
	{
		return vtkSmartPointer<vtkPolyData>::New();
	}

	vtkNew<vtkExtractCells> selectedCells;
	vtkNew<vtkExtractCellsByType> tetrahedra;
	vtkAlgorithmOutput* volume = nullptr;
	if (body != nullptr)
	{
		auto cells = findBodyTetrahedra(grid, *body);
		if (cells == nullptr)
		{
			return nullptr;
		}
		selectedCells->SetInputData(&grid);
		selectedCells->SetCellList(cells);
		volume = selectedCells->GetOutputPort();
	}
	else if (grid.IsHomogeneous())
	{
		// Avoid VTK 9.0's cell-type filter fast path, which drops the points.
		if (!isTetrahedron(grid.GetCellType(0)))
		{
			return vtkSmartPointer<vtkPolyData>::New();
		}
	}
	else
	{
		// Ignore explicit boundary cells that would duplicate the tetrahedral faces.
		tetrahedra->SetInputData(&grid);
		tetrahedra->AddCellType(VTK_TETRA);
		tetrahedra->AddCellType(VTK_QUADRATIC_TETRA);
		volume = tetrahedra->GetOutputPort();
	}

	vtkNew<vtkCellDataToPointData> cellToPoint;
	vtkNew<vtkDataSetSurfaceFilter> surface;
	if (cellData)
	{
		if (volume != nullptr) cellToPoint->SetInputConnection(volume);
		else cellToPoint->SetInputData(&grid);
		surface->SetInputConnection(cellToPoint->GetOutputPort());
	}
	else if (volume != nullptr)
	{
		surface->SetInputConnection(volume);
	}
	else
	{
		surface->SetInputData(&grid);
	}

	vtkNew<vtkTriangleFilter> triangles;
	triangles->SetInputConnection(surface->GetOutputPort());
	triangles->PassVertsOff();
	triangles->PassLinesOff();
	vtkNew<vtkPolyDataNormals> normals;
	normals->SetInputConnection(triangles->GetOutputPort());
	normals->ComputePointNormalsOn();
	normals->SplittingOn();
	normals->SetFeatureAngle(30.0);
	normals->ConsistencyOff();
	normals->Update();
	return normals->GetOutput();
}

vtkPolyData* DataSourceUnstructuredMesh::GetContourSurface(ot::ApplicationBase* application, ot::UID bodyID)
{
	ot::EntityInformation bodyInfo;
	if (bodyID != ot::invalidUID &&
		(application == nullptr || !ot::ModelServiceAPI::getEntityInformation(bodyID, bodyInfo)))
	{
		return nullptr;
	}

	const auto version = std::make_pair(bodyID, bodyInfo.getEntityVersion());
	if (contourSurface != nullptr && contourBodyVersion == version)
	{
		return contourSurface;
	}

	vtkSmartPointer<vtkPolyData> body;
	if (bodyID != ot::invalidUID)
	{
		body = loadContourBodyFacets(*application, bodyInfo);
	}
	contourSurface = buildTetrahedralContourSurface(*vtkGrid, hasCellScalar || hasCellVector, body);
	contourBodyVersion = version;
	if (contourSurface == nullptr && application != nullptr && application->getUiComponent() != nullptr)
	{
		application->getUiComponent()->displayMessage("3D Contour: the selected body has no closed surface.\n");
	}
	return contourSurface;
}

vtkPolyData* DataSourceUnstructuredMesh::GetSurfaceField()
{
	if (surfaceField == nullptr)
	{
		vtkNew<vtkCellDataToPointData> cellToPoint;
		cellToPoint->SetInputData(vtkGrid);
		vtkNew<vtkDataSetSurfaceFilter> surface;
		surface->SetInputConnection(cellToPoint->GetOutputPort());
		surface->Update();
		surfaceField = surface->GetOutput();
	}
	return surfaceField;
}

void DataSourceUnstructuredMesh::FreeMemory(void)
{
	contourSurface = nullptr;
	electrostaticSurface = nullptr;
	tetMeshSnapshot = {};
	surfaceField = nullptr;
	vtkGrid->Reset();

	hasPointScalar = false;
	hasCellScalar  = false;
	hasPointVector = false;
	hasCellVector  = false;
}

double DataSourceUnstructuredMesh::GetXMinCoordinate()
{
	return vtkGrid->GetBounds()[0];
}

double DataSourceUnstructuredMesh::GetYMinCoordinate()
{
	return vtkGrid->GetBounds()[2];
}

double DataSourceUnstructuredMesh::GetZMinCoordinate()
{
	return vtkGrid->GetBounds()[4];
}

double DataSourceUnstructuredMesh::GetXMaxCoordinate()
{
	return vtkGrid->GetBounds()[1];
}

double DataSourceUnstructuredMesh::GetYMaxCoordinate()
{
	return vtkGrid->GetBounds()[3];
}

double DataSourceUnstructuredMesh::GetZMaxCoordinate()
{
	return vtkGrid->GetBounds()[5];
}
