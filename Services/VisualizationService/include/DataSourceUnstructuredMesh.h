// @otlicense
// File: DataSourceUnstructuredMesh.h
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

#pragma once

#include "VisualizationServiceTypes.h"
#include "DataSourceManagerItem.h"
#include "OTCore/CoreTypes.h"
#include "OTModelEntities/EntityResultUnstructuredMesh.h"

#include <vtkUnstructuredGrid.h>
#include <vtkNew.h>
#include <vtkSmartPointer.h>

#include <string>
#include <functional>
#include <memory>
#include <list>
#include <utility>

class vtkPolyData;
class EntityVis2D3D;
class EntityMeshTetTriangle;
class EntityMeshTetNodes;
void appendGetDPFace(vtkPolyData& body, EntityMeshTetTriangle& triangle, EntityMeshTetNodes& nodes, bool reverse);
vtkSmartPointer<vtkPolyData> sampleGetDPSurface(vtkUnstructuredGrid& grid, vtkPolyData& body);
namespace ot { class ApplicationBase; class EntityInformation; }
bool collectGetDPGeometryItems(const std::string& meshName, const std::list<ot::EntityInformation>& children,
	TetMeshSnapshot& snapshot);
vtkSmartPointer<vtkPolyData> buildTetrahedralContourSurface(vtkUnstructuredGrid& grid, bool cellData, vtkPolyData* body = nullptr);
vtkSmartPointer<vtkPolyData> loadGetDPBody(const TetMeshSnapshot& snapshot, ot::UID bodyID,
	const std::function<std::unique_ptr<EntityBase>(ot::UIDVersionPair)>& read,
	const std::function<void(const ot::UIDVersionPairList&)>& prefetch,
	const ot::UIDVersionPairList& otherItems = {});
class EntityResultUnstructuredMeshData;
class EntityResultUnstructuredMeshVtk;

class DataSourceUnstructuredMesh : public DataSourceManagerItem
{
public:
	DataSourceUnstructuredMesh();
	virtual ~DataSourceUnstructuredMesh();

	virtual bool loadData(EntityBase *resultEntity, EntityBase *meshEntity) override;

	vtkUnstructuredGrid* GetVtkGrid() { return vtkGrid; };

	vtkPolyData* GetContourSurface(ot::ApplicationBase* application = nullptr, ot::UID bodyID = ot::invalidUID);

	vtkPolyData* GetSurfaceField();
	vtkPolyData* GetSolverSurface(ot::ApplicationBase& application, EntityVis2D3D& result);

	double GetXMinCoordinate();
	double GetYMinCoordinate();
	double GetZMinCoordinate();
	double GetXMaxCoordinate();
	double GetYMaxCoordinate();
	double GetZMaxCoordinate();

	bool GetHasPointScalar() { return hasPointScalar; }
	bool GetHasPointVector() { return hasPointVector; }
	bool GetHasCellScalar() { return hasCellScalar; }
	bool GetHasCellVector() { return hasCellVector; }

private:
	bool loadData(EntityResultUnstructuredMeshData* resultEntity, EntityBase* meshEntity);
	bool loadData(EntityResultUnstructuredMeshVtk* resultData);

	bool loadMeshData(EntityBase* meshEntity);
	bool loadResultData(EntityBase* resultEntity);
	void FreeMemory();
	void buildScalarArray(size_t length, float* data, vtkNew<vtkDoubleArray>& dataArray);
	void buildVectorArray(size_t length, float* data, vtkNew<vtkDoubleArray>& dataArray);

	vtkUnstructuredGrid *vtkGrid;
	vtkSmartPointer<vtkPolyData> contourSurface;
	vtkSmartPointer<vtkPolyData> surfaceField;
	vtkSmartPointer<vtkPolyData> solverSurface;
	TetMeshSnapshot tetMeshSnapshot;
	std::pair<ot::UID, ot::UID> solverSelectionVersion = {ot::invalidUID, ot::invalidUID};
	std::pair<ot::UID, ot::UID> solverMeshVersion = {ot::invalidUID, ot::invalidUID};
	std::pair<ot::UID, ot::UID> contourBodyVersion = {ot::invalidUID, ot::invalidUID};

	bool hasPointScalar = false;
	bool hasCellScalar = false;
	bool hasPointVector = false;
	bool hasCellVector = false;
};
