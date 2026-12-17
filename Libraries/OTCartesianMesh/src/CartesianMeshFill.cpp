// @otlicense
// File: CartesianMeshFill.cpp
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

#include "OTCartesianMesh/CartesianMeshFill.h"
#include "OTModelEntities/EntityMeshCartesianData.h"
#include "OTModelEntities/EntityMeshCartesianFace.h"
#include "OTModelEntities/EntityMeshCartesianFaceList.h"
#include "OTModelEntities/EntityMeshCartesianItem.h"

#include <algorithm>
#include <climits>
#include <cstdlib>
#include <map>
#include <stdexcept>

CartesianMeshFill::CartesianMeshFill(EntityMeshCartesianData& mesh, const std::vector<EntityMeshCartesianItem*>& items, int normal)
	: m_normal(normal)
{
	const size_t lines[] = { mesh.getNumberLinesX(), mesh.getNumberLinesY(), mesh.getNumberLinesZ() };
	if (normal < 0 || normal > 2 || lines[0] < 2 || lines[1] < 2 || lines[2] < 2)
	{
		throw std::invalid_argument("Invalid Cartesian mesh dimensions or plane normal");
	}
	if (lines[0] > SIZE_MAX / lines[1] / lines[2] || items.size() > UINT32_MAX)
	{
		throw std::overflow_error("Cartesian mesh exceeds index range");
	}

	const int u = (normal + 1) % 3;
	const int v = (normal + 2) % 3;
	m_width = lines[u] - 1;
	m_height = lines[v] - 1;
	m_depth = lines[normal] - 1;

	// Positive surface references own the starting side of the patch.
	// An absent owner on either side denotes the unassigned region.
	struct Owners { ItemIndex from = 0; ItemIndex to = 0; };
	std::map<int, Owners> owners;
	for (size_t i = 0; i < items.size(); i++)
	{
		auto item = items[i];
		if (!item) throw std::invalid_argument("Missing Cartesian mesh item");
		for (size_t j = 0; j < item->getNumberFaces(); j++)
		{
			const int id = item->getFaceId(j);
			if (id == 0 || id == INT_MIN) throw std::invalid_argument("Invalid Cartesian surface ID");
			auto& patch = owners[std::abs(id)];
			auto& owner = id > 0 ? patch.from : patch.to;
			if (owner) throw std::invalid_argument("Duplicate Cartesian surface owner");
			owner = static_cast<ItemIndex>(i + 1);
		}
	}

	auto faces = mesh.getMeshFaces();
	const size_t stride = m_width + 1; // Include the closing face of each scanline.
	for (const auto& entry : owners)
	{
		auto face = faces->getFace(entry.first);
		if (!face) throw std::invalid_argument("Missing Cartesian surface " + std::to_string(entry.first));
		if (face->getType() != EntityMeshCartesianFace::INDEX_BASED)
		{
			throw std::invalid_argument("CartesianMeshFill requires a non-conformal mesh");
		}

		for (size_t i = 0; i < face->getNumberCellFaces(u); i++)
		{
			const long long facet = face->getCellFace(u, i);
			if (facet == LLONG_MIN) throw std::invalid_argument("Invalid Cartesian facet index");
			const size_t index = static_cast<size_t>(std::abs(facet));
			const size_t xyz[] = { index % lines[0], index / lines[0] % lines[1], index / (lines[0] * lines[1]) };
			if (xyz[v] >= m_height || xyz[normal] >= m_depth || xyz[u] > m_width)
			{
				throw std::out_of_range("Cartesian facet outside mesh");
			}

			auto sides = entry.second;
			// A negative facet reverses the patch. At index zero the sign is
			// ambiguous, but the low boundary always starts outside the grid.
			if (facet < 0 || (facet == 0 && sides.from != 0)) std::swap(sides.from, sides.to);
			const size_t position = (xyz[normal] * m_height + xyz[v]) * stride + xyz[u];
			m_transitions.push_back({ position, sides.from, sides.to });
		}
	}

	std::sort(m_transitions.begin(), m_transitions.end(), [](const Transition& a, const Transition& b) {
		return a.position < b.position;
	});

	ItemIndex current = 0;
	size_t previous = SIZE_MAX;
	for (const auto& change : m_transitions)
	{
		if (change.position == previous || change.from != current ||
			(current && change.position / stride != previous / stride) ||
			(change.position % stride == m_width && change.to != 0))
		{
			throw std::invalid_argument("Inconsistent Cartesian mesh at scanline " + std::to_string(change.position / stride));
		}
		current = change.to;
		previous = change.position;
	}
	if (current) throw std::invalid_argument("Unclosed Cartesian mesh scanline");
}

void CartesianMeshFill::createPlaneFill(size_t plane, std::vector<ItemIndex>& fill) const
{
	createPlaneFill(plane, 0, m_width, 0, m_height, fill);
}

void CartesianMeshFill::createPlaneFill(size_t plane, size_t uBegin, size_t uEnd, size_t vBegin, size_t vEnd, std::vector<ItemIndex>& fill) const
{
	if (plane >= m_depth || uBegin >= uEnd || uEnd > m_width || vBegin >= vEnd || vEnd > m_height)
	{
		throw std::out_of_range("Invalid Cartesian mesh cross section");
	}

	const size_t stride = m_width + 1;
	const size_t first = (plane * m_height + vBegin) * stride;
	const size_t last = (plane * m_height + vEnd) * stride;
	fill.assign((uEnd - uBegin) * (vEnd - vBegin), 0);
	auto change = std::lower_bound(m_transitions.begin(), m_transitions.end(), first,
		[](const Transition& entry, size_t pos) { return entry.position < pos; });
	for (; change != m_transitions.end() && change->position < last; ++change)
	{
		if (!change->to) continue;
		const size_t begin = (std::max)(uBegin, change->position % stride);
		const size_t end = (std::min)(uEnd, (change + 1)->position % stride);
		if (begin >= end) continue;

		const size_t offset = (change->position - first) / stride * (uEnd - uBegin);
		std::fill_n(fill.begin() + offset + (begin - uBegin), end - begin, change->to);
	}
}

void CartesianMeshFill::createVolumeFill(std::vector<ItemIndex>& fill) const
{
	fill.resize(m_width * m_height * m_depth);
	std::vector<ItemIndex> slice;
	for (size_t w = 0; w < m_depth; w++)
	{
		createPlaneFill(w, slice);
		if (m_normal == 2)
		{
			std::copy(slice.begin(), slice.end(), fill.begin() + w * slice.size());
			continue;
		}
		for (size_t v = 0; v < m_height; v++)
		{
			for (size_t u = 0; u < m_width; u++)
			{
				const size_t index = m_normal == 0 ? w + m_depth * (u + m_width * v) : v + m_height * (w + m_depth * u);
				fill[index] = slice[v * m_width + u];
			}
		}
	}
}
