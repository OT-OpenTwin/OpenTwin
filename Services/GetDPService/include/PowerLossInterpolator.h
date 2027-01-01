// @otlicense
// File: PowerLossInterpolator.h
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

// Standard libraries
#include <array>
#include <optional>

// ThirdParty Libraries
#include <vtkRectilinearGrid.h>

// OT
#include "OTModelEntities/EntityMeshTetItem.h"
#include "OTModelEntities/EntityMeshTetData.h"

class PowerLossInterpolator {
public:
	PowerLossInterpolator(vtkRectilinearGrid* _hexGrid);
	~PowerLossInterpolator() {}

	void interpolate(EntityMeshTetItem *_item, EntityMeshTetData *_meshData, const size_t &_tetIndex);
	std::optional<double> interpolateAt(const std::array<double, 3>& _position) const;
	std::array<double, 3> getTetCenter(EntityMeshTetItem* item, EntityMeshTetData* meshData, const size_t& tetIndex) const;

private:
	vtkRectilinearGrid *m_hexGrid;
};