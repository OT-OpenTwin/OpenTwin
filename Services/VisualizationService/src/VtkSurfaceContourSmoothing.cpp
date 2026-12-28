// @otlicense
// File: VtkSurfaceContourSmoothing.cpp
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

#include "VtkSurfaceContourSampling.h"

#include "OTModelEntities/EntityVis2D3D.h"
#include "OTModelEntities/Properties/Items/EntityPropertiesSelection.h"
#include "OTModelEntities/Properties/PropertiesVisCartesianVector.h"

#include <vtkCellArray.h>
#include <vtkDoubleArray.h>
#include <vtkNew.h>
#include <vtkPointData.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkRectilinearGrid.h>
#include <vtkVectorOperators.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

namespace {

using Triangle = std::array<int, 3>;

struct Vertex
{
	vtkVector3d point;
	vtkVector3d gridPoint;
	double value;
};

// Fractional grid indices measure distances in local cells, including on
// graded meshes. Extend the end intervals to the CAD faces of dual grids.
double gridCoordinate(const std::vector<double>& axis, double x)
{
	auto upper = std::upper_bound(axis.begin() + 1, axis.end() - 1, x);
	const auto lower = upper - 1;
	return (lower - axis.begin()) + (x - *lower) / (*upper - *lower);
}

void smoothValues(std::vector<Vertex>& vertices, const std::vector<Triangle>& triangles, double radius, double span)
{
	// Gaussian variances add. Use half-cell steps along connected edges
	// to approximate the selected radius without crossing a split crease.
	const int passes = static_cast<int>(4 * radius * radius);
	std::vector<double> delta(vertices.size());
	std::vector<double> weightSum(vertices.size(), 4.);
	std::vector<std::array<float, 3>> weights(triangles.size());
	// Fix the bilateral weights from the original field. Otherwise a peak
	// that starts to flatten loses its protection on subsequent passes.
	for (size_t t = 0; t < triangles.size(); ++t)
	{
		for (int i = 0; i < 3; ++i)
		{
			const int a = triangles[t][i], b = triangles[t][(i + 1) % 3];
			const double distance2 = (vertices[a].gridPoint - vertices[b].gridPoint).SquaredNorm();
			// Treat an 8% change in the field range as one standard deviation.
			const double contrast = (vertices[b].value - vertices[a].value) / span / 0.08;
			const float weight = static_cast<float>(std::exp(-2. * distance2 - 0.5 * contrast * contrast));
			weights[t][i] = weight;
			weightSum[a] += weight;
			weightSum[b] += weight;
		}
	}
	for (int pass = 0; pass < passes; ++pass)
	{
		std::fill(delta.begin(), delta.end(), 0.);
		for (size_t t = 0; t < triangles.size(); ++t)
		{
			for (int i = 0; i < 3; ++i)
			{
				const int a = triangles[t][i], b = triangles[t][(i + 1) % 3];
				const double change = weights[t][i] * (vertices[b].value - vertices[a].value);
				delta[a] += change;
				delta[b] -= change;
			}
		}
		for (size_t i = 0; i < vertices.size(); ++i)
		{
			vertices[i].value += delta[i] / weightSum[i];
		}
	}
}

// A removable vertex must have a single closed fan. Open boundaries,
// sharp creases split by vtkPolyDataNormals and non-manifold fans stay fixed.
bool getRing(int center, const std::vector<int>& faces, const std::vector<Triangle>& triangles,
	std::vector<int>& ring)
{
	if (faces.size() < 4 || faces.size() > 32) return false;
	ring.clear();
	std::array<std::pair<int, int>, 32> edges;
	size_t count = 0;
	for (int face : faces)
	{
		const auto& t = triangles[face];
		const int i = t[0] == center ? 0 : t[1] == center ? 1 : 2;
		edges[count++] = {t[(i + 1) % 3], t[(i + 2) % 3]};
	}
	int next = edges[0].first;
	while (count)
	{
		size_t i = 0;
		while (i < count && edges[i].first != next) ++i;
		if (i == count || std::find(ring.begin(), ring.end(), next) != ring.end()) return false;
		ring.push_back(next);
		next = edges[i].second;
		edges[i] = edges[--count];
	}
	return next == ring.front();
}

bool canCollapse(int center, int target, const std::vector<int>& ring, const std::vector<Vertex>& vertices,
	const std::vector<int>& targetFaces, const std::vector<Triangle>& triangles, double maxLength)
{
	// A new diagonal must not already exist on the other side of the fan.
	for (int face : targetFaces)
	{
		for (int id : triangles[face])
		{
			if (id == target || id == center) continue;
			auto it = std::find(ring.begin(), ring.end(), id);
			if (it == ring.end()) continue;
			const size_t i = it - ring.begin();
			if (ring[(i + 1) % ring.size()] != target && ring[(i + ring.size() - 1) % ring.size()] != target) return false;
		}
	}

	const auto& destination = vertices[target];
	for (size_t i = 0; i < ring.size(); ++i)
	{
		const int a = ring[i], b = ring[(i + 1) % ring.size()];
		if ((vertices[a].gridPoint - destination.gridPoint).SquaredNorm() > maxLength * maxLength) return false;
		if (a == target || b == target) continue;
		const auto& origin = vertices[a].point;
		const auto edge = vertices[b].point - origin;
		const auto before = edge.Cross(vertices[center].point - origin);
		const auto after = edge.Cross(destination.point - origin);
		const double dot = before.Dot(after);
		// Reject flipped or flattened triangles and changes of normal over 15 degrees.
		constexpr double cosSquared15 = 0.9330127018922193;
		if (dot <= 0. || dot * dot < cosSquared15 * before.SquaredNorm() * after.SquaredNorm()) return false;
	}
	return true;
}

void reduceSurface(const std::vector<Vertex>& vertices, std::vector<Triangle>& triangles, double radius, double span)
{
	std::vector<std::vector<int>> incident(vertices.size());
	for (int i = 0; i < static_cast<int>(triangles.size()); ++i)
	{
		for (int id : triangles[i]) incident[id].push_back(i);
	}

	// Prefer short edges in regions with little field variation. Bound the
	// resulting diagonals in grid units even on perfectly flat CAD faces.
	std::vector<int> ring;
	ring.reserve(32);
	for (double length : {0.5, 1., 1.5})
	{
		for (int id = 0; id < static_cast<int>(vertices.size()); ++id)
		{
			if (!getRing(id, incident[id], triangles, ring)) continue;
			const auto& v = vertices[id];
			int target = -1, alternative = -1;
			double best = length * length, second = best;
			for (int other : ring)
			{
				const double delta = (vertices[other].value - v.value) / span;
				// A change of 5% of the field span costs as much as one grid interval.
				const double cost = (vertices[other].gridPoint - v.gridPoint).SquaredNorm() + 400. * delta * delta;
				if (cost < best)
				{
					second = best;
					alternative = target;
					best = cost;
					target = other;
				}
				else if (cost < second)
				{
					second = cost;
					alternative = other;
				}
			}
			if (target < 0) continue;
			if (!canCollapse(id, target, ring, vertices, incident[target], triangles, 2. + radius))
			{
				target = alternative;
				if (target < 0 || !canCollapse(id, target, ring, vertices, incident[target], triangles, 2. + radius)) continue;
			}
			for (int face : incident[id])
			{
				auto& t = triangles[face];
				if (std::find(t.begin(), t.end(), target) != t.end())
				{
					for (int other : t)
					{
						if (other != id) std::erase(incident[other], face);
					}
					t[0] = -1;
				}
				else
				{
					std::replace(t.begin(), t.end(), id, target);
					incident[target].push_back(face);
				}
			}
			incident[id].clear();
		}
	}
	std::erase_if(triangles, [](const Triangle& t) { return t[0] < 0; });
}

} // namespace

double getSurfaceContourSmoothingRadius(EntityVis2D3D& entity)
{
	PropertiesVisCartesianVector names;
	auto* property = dynamic_cast<EntityPropertiesSelection*>(entity.getProperties().getProperty(names.GetNameSmoothing(), "Contour"));
	if (!property || !property->getVisible()) return 0.;
	const auto& value = property->getValue();
	if (value == names.GetValueSmoothingLow()) return 0.5;
	if (value == names.GetValueSmoothingMedium()) return 1.;
	if (value == names.GetValueSmoothingHigh()) return 2.;
	return 0.;
}

vtkSmartPointer<vtkPolyData> smoothSurfaceContour(vtkPolyData& surface, vtkRectilinearGrid& grid,
	double scale, EntityVis2D3D& visEntity)
{
	const double radius = getSurfaceContourSmoothingRadius(visEntity);
	auto* scalars = surface.GetPointData()->GetScalars();
	auto* normals = surface.GetPointData()->GetNormals();
	const auto size = surface.GetNumberOfPoints();
	if (radius == 0. || !scalars || !normals || normals->GetNumberOfComponents() != 3 ||
		normals->GetNumberOfTuples() != size || scalars->GetNumberOfTuples() != size ||
		size == 0 || size > std::numeric_limits<int>::max() ||
		surface.GetNumberOfPolys() > std::numeric_limits<int>::max()) return &surface;

	std::array<std::vector<double>, 3> axes;
	vtkDataArray* coordinates[] = { grid.GetXCoordinates(), grid.GetYCoordinates(), grid.GetZCoordinates() };
	for (int axis = 0; axis < 3; ++axis)
	{
		auto& lines = axes[axis];
		if (!coordinates[axis] || coordinates[axis]->GetNumberOfTuples() < 2) return &surface;
		for (vtkIdType i = 0; i < coordinates[axis]->GetNumberOfTuples(); ++i)
		{
			const double x = coordinates[axis]->GetComponent(i, 0) * scale;
			if (!lines.empty() && x <= lines.back()) return &surface;
			lines.push_back(x);
		}
	}

	std::vector<Vertex> vertices(size);
	for (int i = 0; i < size; ++i)
	{
		auto& v = vertices[i];
		surface.GetPoint(i, v.point.GetData());
		v.value = scalars->GetComponent(i, 0);
		if (!std::isfinite(v.value)) return &surface;
		for (int axis = 0; axis < 3; ++axis)
		{
			v.gridPoint[axis] = gridCoordinate(axes[axis], v.point[axis]);
		}
	}
	std::vector<Triangle> triangles;
	triangles.reserve(surface.GetNumberOfPolys());
	auto* polys = surface.GetPolys();
	vtkIdType count;
	const vtkIdType* ids;
	for (polys->InitTraversal(); polys->GetNextCell(count, ids);)
	{
		if (count != 3 || ids[0] == ids[1] || ids[1] == ids[2] || ids[2] == ids[0]) return &surface;
		triangles.push_back({static_cast<int>(ids[0]), static_cast<int>(ids[1]), static_cast<int>(ids[2])});
	}

	const auto* range = scalars->GetRange();
	const double span = range[1] - range[0];
	if (!std::isfinite(span)) return &surface;
	if (span > 0.) smoothValues(vertices, triangles, radius, span);
	reduceSurface(vertices, triangles, radius, span > 0. ? span : 1.);

	// Only the display copy changes. Keep the cached field and its original
	// range available for other components, phases and unsmoothed plots.
	vtkNew<vtkPoints> points;
	points->SetDataType(surface.GetPoints()->GetDataType());
	vtkNew<vtkDoubleArray> values;
	vtkNew<vtkDoubleArray> directions;
	directions->SetNumberOfComponents(3);
	vtkNew<vtkCellArray> cells;
	cells->AllocateEstimate(triangles.size(), 3);
	std::vector<int> index(size, -1);
	for (const auto& t : triangles)
	{
		vtkIdType face[3];
		for (int j = 0; j < 3; ++j)
		{
			const int id = t[j];
			if (index[id] < 0)
			{
				index[id] = static_cast<int>(points->InsertNextPoint(vertices[id].point.GetData()));
				values->InsertNextValue(vertices[id].value);
				directions->InsertNextTuple(normals->GetTuple(id));
			}
			face[j] = index[id];
		}
		cells->InsertNextCell(3, face);
	}
	auto result = vtkSmartPointer<vtkPolyData>::New();
	result->SetPoints(points);
	result->SetPolys(cells);
	result->GetPointData()->SetScalars(values);
	result->GetPointData()->SetNormals(directions);
	return result;
}
