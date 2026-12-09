// @otlicense
// File: VtkVectorGlyphSampling.cpp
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

#include "VtkVectorGlyphSampling.h"

#include <vtkCell.h>
#include <vtkCellData.h>
#include <vtkDataArray.h>
#include <vtkDataSet.h>
#include <vtkDoubleArray.h>
#include <vtkIdTypeArray.h>
#include <vtkMath.h>
#include <vtkNew.h>
#include <vtkPlane.h>
#include <vtkPointData.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkProbeFilter.h>
#include <vtkStaticCellLocator.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace {
	using Bounds = std::array<double, 6>;

	std::array<int, 3> getGridCounts(const Bounds& bounds, int dimensions, int limit)
	{
		std::array<double, 3> extents{};
		for (int axis = 0; axis < dimensions; ++axis)
		{
			extents[axis] = bounds[2 * axis + 1] - bounds[2 * axis];
		}

		const double longest = *std::max_element(extents.begin(), extents.end());
		std::array<int, 3> counts{ 1, 1, 1 };
		if (longest <= 0.0) return counts;

		// Find the finest common spacing whose bounding grid fits the sample budget.
		double low = longest / (static_cast<double>(limit) + 1.0);
		double high = longest;
		for (int iteration = 0; iteration < 48; ++iteration)
		{
			const double spacing = 0.5 * (low + high);
			std::array<int, 3> candidate{ 1, 1, 1 };
			std::int64_t size = 1;
			for (int axis = 0; axis < dimensions; ++axis)
			{
				candidate[axis] = static_cast<int>(std::clamp(std::floor(extents[axis] / spacing), 1.0, static_cast<double>(limit)));
				size *= candidate[axis];
				if (size > limit) break;
			}

			if (size <= limit)
			{
				counts = candidate;
				high = spacing;
			}
			else
			{
				low = spacing;
			}
		}
		return counts;
	}

	void buildGrid(vtkDataSet& footprint, vtkPlane* plane, int limit, vtkPoints& points)
	{
		Bounds bounds{};
		double u[3]{}, v[3]{};
		if (plane != nullptr)
		{
			double normal[3];
			plane->GetNormal(normal);
			vtkMath::Normalize(normal);
			vtkMath::Perpendiculars(normal, u, v, 0.0);
			const double inf = std::numeric_limits<double>::infinity();
			bounds = { inf, -inf, inf, -inf, 0.0, 0.0 };

			for (vtkIdType id = 0; id < footprint.GetNumberOfPoints(); ++id)
			{
				double point[3], relative[3];
				footprint.GetPoint(id, point);
				vtkMath::Subtract(point, plane->GetOrigin(), relative);
				const double x = vtkMath::Dot(relative, u);
				const double y = vtkMath::Dot(relative, v);
				bounds[0] = std::min(bounds[0], x);
				bounds[1] = std::max(bounds[1], x);
				bounds[2] = std::min(bounds[2], y);
				bounds[3] = std::max(bounds[3], y);
			}
		}
		else
		{
			footprint.GetBounds(bounds.data());
		}

		const auto counts = getGridCounts(bounds, plane != nullptr ? 2 : 3, limit);
		// Center the lattice in its bounds. Use the same physical spacing on every axis.
		double spacing = std::numeric_limits<double>::infinity();
		for (int axis = 0; axis < 3; ++axis)
		{
			if (counts[axis] > 1)
			{
				spacing = std::min(spacing, (bounds[2 * axis + 1] - bounds[2 * axis]) / counts[axis]);
			}
		}
		if (!std::isfinite(spacing)) spacing = 0.0;

		for (int z = 0; z < counts[2]; ++z)
		{
			for (int y = 0; y < counts[1]; ++y)
			{
				for (int x = 0; x < counts[0]; ++x)
				{
					const double offsets[3]{
						bounds[0] + 0.5 * (bounds[1] - bounds[0]) + (x - 0.5 * (counts[0] - 1)) * spacing,
						bounds[2] + 0.5 * (bounds[3] - bounds[2]) + (y - 0.5 * (counts[1] - 1)) * spacing,
						bounds[4] + 0.5 * (bounds[5] - bounds[4]) + (z - 0.5 * (counts[2] - 1)) * spacing
					};
					if (plane == nullptr)
					{
						points.InsertNextPoint(offsets);
					}
					else
					{
						const double* origin = plane->GetOrigin();
						points.InsertNextPoint(origin[0] + offsets[0] * u[0] + offsets[1] * v[0],
							origin[1] + offsets[0] * u[1] + offsets[1] * v[1],
							origin[2] + offsets[0] * u[2] + offsets[1] * v[2]);
					}
				}
			}
		}
	}
}

vtkSmartPointer<vtkPolyData> ot::sampleVectorGlyphs(vtkDataSet& source, vtkDataSet& footprint, vtkPlane* plane, int maxArrows)
{
	auto result = vtkSmartPointer<vtkPolyData>::New();
	auto* sourceVectors = source.GetPointData()->GetVectors();
	if (sourceVectors == nullptr) sourceVectors = source.GetCellData()->GetVectors();
	if (sourceVectors == nullptr || sourceVectors->GetName() == nullptr || footprint.GetNumberOfCells() == 0) return result;

	vtkNew<vtkPoints> candidates;
	candidates->SetDataTypeToDouble();
	buildGrid(footprint, plane, std::max(1, maxArrows), *candidates);

	vtkNew<vtkPolyData> sampleGrid;
	sampleGrid->SetPoints(candidates);

	vtkNew<vtkStaticCellLocator> locator;
	vtkNew<vtkProbeFilter> probe;
	probe->SetCellLocatorPrototype(locator);
	probe->SetInputData(sampleGrid);
	probe->SetSourceData(&source);
	probe->Update();

	if (probe->GetValidPoints()->GetNumberOfTuples() == 0)
	{
		// A coarse lattice can miss a thin slice or a small part of the domain entirely.
		vtkCell* cell = footprint.GetCell(0);
		double parameters[3], center[3];
		int subId = cell->GetParametricCenter(parameters);
		std::vector<double> weights(cell->GetNumberOfPoints());
		cell->EvaluateLocation(subId, parameters, center, weights.data());
		candidates->Reset();
		candidates->InsertNextPoint(center);
		candidates->Modified();
		sampleGrid->Modified();
		probe->Update();
	}

	auto* sampledVectors = probe->GetOutput()->GetPointData()->GetArray(sourceVectors->GetName());
	if (sampledVectors == nullptr) return result;

	vtkNew<vtkPoints> validPoints;
	validPoints->SetDataTypeToDouble();
	vtkNew<vtkDoubleArray> vectors;
	vectors->SetName("GlyphVector");
	vectors->SetNumberOfComponents(3);
	vtkNew<vtkDoubleArray> magnitudes;
	magnitudes->SetName("GlyphMagnitude");

	auto* valid = probe->GetValidPoints();
	for (vtkIdType index = 0; index < valid->GetNumberOfTuples(); ++index)
	{
		const vtkIdType id = valid->GetValue(index);
		double point[3], vector[3];
		candidates->GetPoint(id, point);
		sampledVectors->GetTuple(id, vector);
		const double magnitude = std::hypot(vector[0], vector[1], vector[2]);
		if (!std::isfinite(magnitude)) continue;
		validPoints->InsertNextPoint(point);
		vectors->InsertNextTuple(vector);
		magnitudes->InsertNextValue(magnitude);
	}

	result->SetPoints(validPoints);
	result->GetPointData()->SetVectors(vectors);
	result->GetPointData()->SetScalars(magnitudes);
	return result;
}

void ot::scaleGlyphVectorsLogarithmically(vtkPolyData& samples, double minMagnitude, double maxMagnitude)
{
	auto* vectors = samples.GetPointData()->GetVectors();
	auto* magnitudes = samples.GetPointData()->GetScalars();
	vtkNew<vtkDoubleArray> scaledVectors;
	scaledVectors->SetName("GlyphScaledVector");
	scaledVectors->SetNumberOfComponents(3);
	scaledVectors->SetNumberOfTuples(samples.GetNumberOfPoints());

	// Squaring the normalized log position separates lengths in the upper decades.
	// Keep the weakest nonzero arrows visible at 2% of full size.
	constexpr double minLength = 0.02;
	const double logMin = std::log10(minMagnitude);
	const double logMax = std::log10(maxMagnitude);
	const double logSpan = logMax - logMin;
	for (vtkIdType index = 0; index < samples.GetNumberOfPoints(); ++index)
	{
		const double magnitude = magnitudes->GetTuple1(index);
		if (magnitude <= 0.0 || maxMagnitude <= 0.0)
		{
			scaledVectors->SetTuple3(index, 0.0, 0.0, 0.0);
			continue;
		}

		const double logPosition = logSpan > 0.0
			? std::clamp((std::log10(magnitude) - logMin) / logSpan, 0.0, 1.0)
			: 1.0;
		const double length = minLength + (1.0 - minLength) * logPosition * logPosition;
		double vector[3];
		vectors->GetTuple(index, vector);
		scaledVectors->SetTuple3(index, (vector[0] / magnitude) * length,
			(vector[1] / magnitude) * length, (vector[2] / magnitude) * length);
	}
	samples.GetPointData()->SetVectors(scaledVectors);
}
