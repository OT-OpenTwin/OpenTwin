// @otlicense
// File: PowerLossInterpolator.cpp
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

#include "PowerLossInterpolator.h"

PowerLossInterpolator::PowerLossInterpolator(vtkRectilinearGrid* _grid)
    : m_hexGrid(_grid) {}

PowerLossInterpolator::~PowerLossInterpolator() {}

std::array<double, 3> PowerLossInterpolator::getTetCenter(EntityMeshTetItem* _item, EntityMeshTetData* _meshData, const size_t &_tetIndex) const
{
	std::array<double, 3> center = {0.0, 0.0, 0.0};

	 for (int i = 0; i < 4; ++i)
	{
		size_t node = _item->getTetNode(_tetIndex, i);

		double coords[3];
		_meshData->getNodeCoords(node, coords);

		for (int d = 0; d < 3; ++d)
			center[d] += coords[d] / 4.0;
	}

	 return center;
}