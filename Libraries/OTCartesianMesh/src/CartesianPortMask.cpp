// @otlicense
// File: CartesianPortMask.cpp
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

#include "OTCartesianMesh/CartesianPortMask.h"
#include "OTModelEntities/EntityFacetData.h"
#include "OTModelEntities/EntityMeshCartesianData.h"
#include "OTCartesianMesh/CartesianMeshRasterizer.h"

#include <algorithm>
#include <cfloat>
#include <stdexcept>

using Lines = std::vector<double>;

CartesianPortMask::CartesianPortMask(EntityMeshCartesianData& mesh, const std::array<double, 3>& low,
	const std::array<double, 3>& high, int normal, size_t gridLine, bool positive) : m_normal(normal)
{
	const Lines* grid[] = { &mesh.getMeshLinesX(), &mesh.getMeshLinesY(), &mesh.getMeshLinesZ() };
	if (normal < 0 || normal > 2) throw std::invalid_argument("Invalid port normal");
	for (auto lines : grid)
		if (lines->size() < 2) throw std::invalid_argument("Empty port grid");
	const auto& w = *grid[normal];
	if (gridLine >= w.size() - (positive ? 1 : 0) || (!positive && !gridLine))
		throw std::out_of_range("No cell layer on the selected side of the port");
	m_plane = positive ? gridLine : gridLine - 1;
	m_position = w[gridLine];
	const double tolerance = 1.e-4 * mesh.getSmallestStepWidth();
	auto crop = [&](int axis, size_t& begin, size_t& end) {
		const auto& lines = *grid[axis];
		const double a = std::max(lines.front(), low[axis]) + tolerance;
		const double b = std::min(lines.back(), high[axis]) - tolerance;
		if (!(a < b)) throw std::invalid_argument("Empty rectangular port inside mesh");
		begin = std::upper_bound(lines.begin(), lines.end(), a) - lines.begin() - 1;
		end = std::lower_bound(lines.begin(), lines.end(), b) - lines.begin();
	};
	crop((normal + 1) % 3, m_uBegin, m_uEnd);
	crop((normal + 2) % 3, m_vBegin, m_vEnd);
	m_mask.assign((m_uEnd - m_uBegin) * (m_vEnd - m_vBegin), 1);
}

CartesianPortMask::CartesianPortMask(EntityMeshCartesianData& mesh, const Selection& faces,
	int normal, size_t gridLine, bool positive) : CartesianPortMask(mesh, faces, normal, gridLine, positive, false)
{
}

CartesianPortMask::CartesianPortMask(EntityMeshCartesianData& mesh, const Selection& faces,
	int normal, size_t gridLine, bool positive, bool invert) : m_normal(normal)
{
	Lines* grid[] = { &mesh.getMeshLinesX(), &mesh.getMeshLinesY(), &mesh.getMeshLinesZ() };
	if (normal < 0 || normal > 2 || faces.empty()) throw std::invalid_argument("Invalid port selection");
	for (auto lines : grid)
	{
		if (lines->size() < 2) throw std::invalid_argument("Empty port grid");
	}
	const int u = (normal + 1) % 3;
	const int v = (normal + 2) % 3;
	const Lines& w = *grid[normal];
	if (gridLine >= w.size() - (positive ? 1 : 0) || (!positive && gridLine == 0))
		throw std::out_of_range("No cell layer on the selected side of the port");
	m_plane = positive ? gridLine : gridLine - 1;
	m_position = w[gridLine];

	const double step = mesh.getSmallestStepWidth();
	if (!(step > 0.)) throw std::invalid_argument("Invalid mesh spacing");
	double low[] = { DBL_MAX, DBL_MAX, DBL_MAX };
	double high[] = { -DBL_MAX, -DBL_MAX, -DBL_MAX };
	for (const auto& selection : faces)
	{
		auto facets = selection.first;
		if (!facets || selection.second.empty()) throw std::invalid_argument("Missing port faces");
		std::set<ot::UID> missing = selection.second;
		for (auto& triangle : facets->getTriangleList())
		{
			if (!selection.second.count(triangle.getFaceId())) continue;
			missing.erase(triangle.getFaceId());
			for (int i = 0; i < 3; ++i)
			{
				auto& point = facets->getNodeVector().at(triangle.getNode(i));
				for (int d = 0; d < 3; ++d)
				{
					low[d] = std::min(low[d], point.getCoord(d));
					high[d] = std::max(high[d], point.getCoord(d));
				}
			}
		}
		if (!missing.empty()) throw std::invalid_argument("Unknown port face ID");
	}
	if (high[normal] - low[normal] > 1.e-4 * step)
		throw std::invalid_argument("Port faces must be coplanar and perpendicular to the selected axis");

	// Keep the original XYZ order for the overlap test. Only allocate the adjacent layer.
	Lines local[3];
	size_t offset[3] = {};
	local[normal] = { w[m_plane], w[m_plane + 1] };
	for (int d : { u, v })
	{
		const auto& lines = *grid[d];
		// Allow one extra cell for inward displacement, welding and box tolerance.
		auto first = std::lower_bound(lines.begin(), lines.end(), low[d] - step);
		auto last = std::upper_bound(lines.begin(), lines.end(), high[d] + step);
		if (first != lines.begin()) --first;
		if (last != lines.end()) ++last;
		if (last - first < 2) throw std::invalid_argument("Port outside mesh");
		offset[d] = first - lines.begin();
		local[d].assign(first, last);
	}
	Lines* layer[] = { &local[0], &local[1], &local[2] };
	const size_t stride[] = { 1, local[0].size() - 1, (local[0].size() - 1) * (local[1].size() - 1) };
	const size_t nu = local[u].size() - 1, nv = local[v].size() - 1;
	std::vector<char> hits(nu * nv, 0);
	const double shift = m_position - (invert ? -0.5 : 0.5) * (low[normal] + high[normal]);
	for (const auto& selection : faces)
	{
		CartesianMeshRasterizer::render(*selection.first, step, layer, stride[1], stride[2], hits, nullptr, nullptr,
			&selection.second, normal, shift, invert);
	}

	m_uBegin = nu;
	m_vBegin = nv;
	m_uEnd = m_vEnd = 0;
	for (size_t j = 0; j < nv; ++j)
	{
		for (size_t i = 0; i < nu; ++i)
		{
			if (!hits[i * stride[u] + j * stride[v]]) continue;
			m_uBegin = std::min(m_uBegin, i);
			m_vBegin = std::min(m_vBegin, j);
			m_uEnd = std::max(m_uEnd, i + 1);
			m_vEnd = std::max(m_vEnd, j + 1);
		}
	}
	if (!m_uEnd) throw std::invalid_argument("No selected triangles intersect the port layer");
	m_mask.reserve((m_uEnd - m_uBegin) * (m_vEnd - m_vBegin));
	for (size_t j = m_vBegin; j < m_vEnd; ++j)
		for (size_t i = m_uBegin; i < m_uEnd; ++i)
			m_mask.push_back(hits[i * stride[u] + j * stride[v]]);

	m_uBegin += offset[u];
	m_uEnd += offset[u];
	m_vBegin += offset[v];
	m_vEnd += offset[v];
}

bool CartesianPortMask::isInside(size_t u, size_t v) const
{
	return u >= m_uBegin && u < m_uEnd && v >= m_vBegin && v < m_vEnd &&
		m_mask[(u - m_uBegin) + (m_uEnd - m_uBegin) * (v - m_vBegin)] != 0;
}
