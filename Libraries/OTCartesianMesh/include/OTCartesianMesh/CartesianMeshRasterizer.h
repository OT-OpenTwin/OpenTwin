// @otlicense
// File: CartesianMeshRasterizer.h
//
// License:
// Copyright 2026 by OpenTwin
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
#pragma warning(disable : 4251)

#include "OTModelEntities/Geometry.h"
#include <set>

class EntityFacetData;
class EntityGeometry;
class EntityMeshCartesianData;

//! Shared surface rasterization for the volume mesher and port masks.
class __declspec(dllexport) CartesianMeshRasterizer
{
public:
	using TriangleCells = std::vector<std::map<EntityGeometry*, std::list<Geometry::Triangle*>>>;
	struct Bounds
	{
		float low[3];
		float high[3];
	};

	static Bounds renderSurface(EntityMeshCartesianData& mesh, EntityFacetData& facets,
		std::vector<char>& fill, EntityGeometry* shape, TriangleCells* triangles);

private:
	friend class CartesianPortMask;
	static Bounds render(EntityFacetData& facets, double step, std::vector<double>* grid[3], size_t my, size_t mz,
		std::vector<char>& fill, EntityGeometry* shape, TriangleCells* triangles,
		const std::set<ot::UID>* selected = nullptr, int normal = 2, double shift = 0., bool invert = false);
};
