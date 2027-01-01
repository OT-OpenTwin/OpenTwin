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

#include <vtkPointData.h>
#include <vtkDataArray.h>
#include <vtkGenericCell.h>

PowerLossInterpolator::PowerLossInterpolator(vtkRectilinearGrid* _grid)
    : m_hexGrid(_grid) {}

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

std::optional<double> PowerLossInterpolator::interpolateAt(const std::array<double, 3>& _position) const
{
	if (!m_hexGrid)
		return std::nullopt;

	int dimensions[3];
	m_hexGrid->GetDimensions(dimensions);

	// Check if its a three dimensional grid
	if (dimensions[0] < 2 || dimensions[1] < 2 || dimensions[2] < 2)
		return std::nullopt;

	// Get the power loss density values
	auto *sar = m_hexGrid->GetPointData()->GetArray("SAR-local");
	if (!sar || sar->GetNumberOfComponents() != 1 || sar->GetNumberOfTuples() != m_hexGrid->GetNumberOfPoints())
		return std::nullopt;

	// Check if the point we want interpolate is valid
	double point[3] = {_position[0], _position[1], _position[2]};
	for (double coordinate : point)
		if (!std::isfinite(coordinate))
			return std::nullopt;

	// 
	vtkNew<vtkGenericCell> cell;
	int subId;
	double pcoords[3];
	double weights[8];
	vtkIdType cellId = m_hexGrid->FindCell(point, nullptr, cell, -1, 0.0, subId, pcoords, weights);
	if (cellId < 0)
		return std::nullopt;

	m_hexGrid->GetCell(cellId, cell);

	// Calculate the power loss value at the given position and return it
	double value = 0.0;
	for (int i = 0; i < 8; ++i)
	{
		vtkIdType pointId = cell->GetPointId(i);
		value += weights[i] * sar->GetTuple1(pointId);
	}

	return value;
}

void PowerLossInterpolator::interpolate(EntityMeshTetItem *_item, EntityMeshTetData *_meshData, const size_t &_tetIndex)
{
	for (int i = 0; i < _item->getNumberTets(); i++)
	{
		auto center = getTetCenter(_item, _meshData, _tetIndex);
		std::optional<double> interpolatedValue = interpolateAt(center);
		if (!interpolatedValue.has_value())
			return;

		double powerLossValue = interpolatedValue.value();	
	}
	
}