// @otlicense
// File: CartesianMeshRasterizer.cpp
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

#include "OTCartesianMesh/CartesianMeshRasterizer.h"
#include "OTModelEntities/EntityFacetData.h"
#include "OTModelEntities/EntityMeshCartesianData.h"
#include "OTCartesianMesh/Vector3.h"
#include "CartesianMeshTree.h"
#include "WeldedMesh.h"

#include <algorithm>
#include <cfloat>

using Lines = std::vector<double>;

CartesianMeshRasterizer::Bounds CartesianMeshRasterizer::render(EntityFacetData& facets, double step, Lines* grid[3], size_t my, size_t mz,
	std::vector<char>& fill, EntityGeometry* shape, CartesianMeshRasterizer::TriangleCells* triangles,
	const std::set<ot::UID>* selected, int normal, double shift, bool invert)
{
	const double inward = 0.2 * step;
	const float delta = static_cast<float>(0.01 * inward);
	WeldedMesh surface(&facets, static_cast<float>(1.e-4 * step));
	// Side faces contribute to the normals at the rim, even for a single selected end face.
	surface.computeVertexNormals();
	surface.movePointsInward(static_cast<float>(inward));

	CartesianMeshTree tree;
	Bounds bounds = { { FLT_MAX, FLT_MAX, FLT_MAX }, { -FLT_MAX, -FLT_MAX, -FLT_MAX } };
	for (const auto& triangle : surface.getTriangles())
	{
		if (selected && !selected->count(triangle.triangle->getFaceId())) continue;

		float nodes[3][3];
		for (int i = 0; i < 3; ++i)
		{
			const auto& p = surface.getPoints()[triangle.node[i]];
			nodes[i][0] = p.getX();
			nodes[i][1] = p.getY();
			nodes[i][2] = p.getZ();
			nodes[i][normal] = static_cast<float>(shift + (invert ? -nodes[i][normal] : nodes[i][normal]));
		}

		float low[3], high[3];
		for (int d = 0; d < 3; ++d)
		{
			low[d] = std::min({ nodes[0][d], nodes[1][d], nodes[2][d] });
			high[d] = std::max({ nodes[0][d], nodes[1][d], nodes[2][d] });
			bounds.low[d] = std::min(bounds.low[d], low[d]);
			bounds.high[d] = std::max(bounds.high[d], high[d]);
		}

		tree.renderTriangle(nodes, low[0], high[0], low[1], high[1], low[2], high[2],
			fill, my, mz, *grid[0], *grid[1], *grid[2],
			0, static_cast<unsigned>(grid[0]->size() - 1), 0, static_cast<unsigned>(grid[1]->size() - 1),
			0, static_cast<unsigned>(grid[2]->size() - 1), delta, triangles, *triangle.triangle, shape);
	}
	return bounds;
}

CartesianMeshRasterizer::Bounds CartesianMeshRasterizer::renderSurface(EntityMeshCartesianData& mesh,
	EntityFacetData& facets, std::vector<char>& fill, EntityGeometry* shape, TriangleCells* triangles)
{
	Lines* grid[] = { &mesh.getMeshLinesX(), &mesh.getMeshLinesY(), &mesh.getMeshLinesZ() };
	fill.assign(mesh.getNumberCells(), 0);
	return render(facets, mesh.getSmallestStepWidth(), grid, grid[0]->size(),
		grid[0]->size() * grid[1]->size(), fill, shape, triangles);
}
