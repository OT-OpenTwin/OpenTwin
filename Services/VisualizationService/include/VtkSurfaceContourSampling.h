// @otlicense
// File: VtkSurfaceContourSampling.h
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

#include "OTCore/CoreTypes.h"

#include <vtkSmartPointer.h>

#include <functional>
#include <string>
#include <utility>
#include <vector>

class EntityVis2D3D;
class EntityMeshCartesianData;
class vtkAlgorithmOutput;
class vtkPolyData;
class vtkDataSet;
class vtkRectilinearGrid;

namespace ot { class ApplicationBase; class EntityInformation; }

enum class SurfaceContourSampling
{
	Interpolated,
	InsideBodyPointVectors,
	InsideBodyPointScalars,
	InsideBodyCellScalars
};

class SurfaceContourCache
{
public:
	vtkSmartPointer<vtkPolyData> getSamples(ot::ApplicationBase& application, EntityVis2D3D& visEntity,
		vtkRectilinearGrid& grid, const std::function<vtkSmartPointer<vtkDataSet>()>& prepareField,
			SurfaceContourSampling sampling = SurfaceContourSampling::Interpolated);
	void clear();
	void invalidateSamples();

private:
	std::vector<std::pair<ot::UID, ot::UID>> m_geometryVersions;
	ot::UIDList m_facetIDs;
	std::vector<std::pair<ot::UID, ot::UID>> m_facetVersions;
	std::pair<ot::UID, ot::UID> m_meshVersion = {ot::invalidUID, ot::invalidUID};
	vtkSmartPointer<vtkPolyData> m_surface;
	bool m_sampledPerBody = false;
	vtkSmartPointer<vtkPolyData> m_samples;
};

ot::UID getSurfaceContourBody(EntityVis2D3D& visEntity);
std::string getPotentialSurfaceName(EntityVis2D3D& visEntity);
vtkSmartPointer<vtkPolyData> loadContourBodyFacets(ot::ApplicationBase& application, const ot::EntityInformation& body);

double getSurfaceContourSmoothingRadius(EntityVis2D3D& entity);

// The input has per-body connectivity and split normals at sharp features.
vtkSmartPointer<vtkPolyData> smoothSurfaceContour(vtkPolyData& surface, vtkRectilinearGrid& grid,
	double scale, EntityVis2D3D& visEntity);

vtkSmartPointer<vtkDataSet> prepareSurfaceContourField(vtkRectilinearGrid& grid, double scale, bool cellData);
vtkSmartPointer<vtkPolyData> sampleSurfaceContour(vtkPolyData& surface, vtkAlgorithmOutput* field,
	vtkRectilinearGrid& grid, EntityMeshCartesianData* mesh = nullptr,
	SurfaceContourSampling sampling = SurfaceContourSampling::Interpolated);
