// @otlicense
// File: CartesianMeshFill.h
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

#include <cstddef>
#include <cstdint>
#include <vector>

class EntityMeshCartesianData;
class EntityMeshCartesianItem;

//! Temporary scanline index for a non-conformal Cartesian mesh.
//! Supply all mesh items in a stable order. Zero represents an unassigned cell;
//! i + 1 identifies items[i], even when several items share a material.
//! The index retains no entity pointers. Coordinates refer to cells, not nodes.
class __declspec(dllexport) CartesianMeshFill
{
public:
	using ItemIndex = std::uint32_t;

	//! Normal 0/1/2 selects YZ/ZX/XY planes respectively, first axis fastest.
	CartesianMeshFill(EntityMeshCartesianData& mesh, const std::vector<EntityMeshCartesianItem*>& items, int normal = 2);

	//! Packed XYZ volume (X fastest), without the mesher's padding at the last grid lines.
	void createVolumeFill(std::vector<ItemIndex>& fill) const;

	void createPlaneFill(size_t plane, std::vector<ItemIndex>& fill) const;
	//! Bounds are half-open in the two local axes of the selected plane.
	void createPlaneFill(size_t plane, size_t uBegin, size_t uEnd, size_t vBegin, size_t vEnd, std::vector<ItemIndex>& fill) const;

private:
	struct Transition
	{
		size_t position;
		ItemIndex from;
		ItemIndex to;
	};

	int m_normal;
	size_t m_width;
	size_t m_height;
	size_t m_depth;
	std::vector<Transition> m_transitions;
};
