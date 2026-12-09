// @otlicense
// File: test.cpp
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

#include <iostream>
#include "gtest/gtest.h"

#include "VtkVectorGlyphSampling.h"

#include <vtkCellData.h>
#include <vtkCutter.h>
#include <vtkDataSetTriangleFilter.h>
#include <vtkDoubleArray.h>
#include <vtkImageData.h>
#include <vtkNew.h>
#include <vtkPlane.h>
#include <vtkPointData.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkUnstructuredGrid.h>

#include <cmath>
#include <set>

TEST(VisualizationService, TestName) {
  EXPECT_EQ(1, 1);
  EXPECT_TRUE(true);
}

TEST(VisualizationService, SamplesCellVectorsOnRegularVolumeGrid)
{
	vtkNew<vtkImageData> source;
	source->SetDimensions(3, 2, 2);

	vtkNew<vtkDoubleArray> vectors;
	vectors->SetName("CellVector");
	vectors->SetNumberOfComponents(3);
	vectors->InsertNextTuple3(3.0, 0.0, 0.0);
	vectors->InsertNextTuple3(0.0, 4.0, 0.0);
	source->GetCellData()->SetVectors(vectors);

	vtkNew<vtkDataSetTriangleFilter> triangulate;
	triangulate->SetInputData(source);
	triangulate->Update();

	auto* mesh = triangulate->GetOutput();
	auto samples = ot::sampleVectorGlyphs(*mesh, *mesh, nullptr, 16);
	ASSERT_EQ(samples->GetNumberOfPoints(), 16);
	auto* sampledVectors = samples->GetPointData()->GetVectors();
	auto* magnitudes = samples->GetPointData()->GetScalars();
	ASSERT_NE(sampledVectors, nullptr);
	ASSERT_NE(magnitudes, nullptr);

	std::set<double> xCoordinates;
	for (vtkIdType index = 0; index < samples->GetNumberOfPoints(); ++index)
	{
		double point[3], vector[3];
		samples->GetPoint(index, point);
		sampledVectors->GetTuple(index, vector);
		xCoordinates.insert(point[0]);
		EXPECT_DOUBLE_EQ(vector[0], point[0] < 1.0 ? 3.0 : 0.0);
		EXPECT_DOUBLE_EQ(vector[1], point[0] < 1.0 ? 0.0 : 4.0);
		EXPECT_DOUBLE_EQ(magnitudes->GetTuple1(index), point[0] < 1.0 ? 3.0 : 4.0);
	}
	EXPECT_EQ(xCoordinates, (std::set<double>{0.25, 0.75, 1.25, 1.75}));
}

TEST(VisualizationService, InterpolatesPointVectorsOnObliqueSlice)
{
	vtkNew<vtkImageData> source;
	source->SetDimensions(3, 3, 3);
	vtkNew<vtkDoubleArray> vectors;
	vectors->SetName("PointVector");
	vectors->SetNumberOfComponents(3);
	for (vtkIdType index = 0; index < source->GetNumberOfPoints(); ++index)
	{
		vectors->InsertNextTuple(source->GetPoint(index));
	}
	source->GetPointData()->SetVectors(vectors);

	vtkNew<vtkDataSetTriangleFilter> triangulate;
	triangulate->SetInputData(source);
	triangulate->Update();

	vtkNew<vtkPlane> plane;
	plane->SetNormal(1.0, 1.0, 1.0);
	plane->SetOrigin(1.0, 1.0, 1.0);
	vtkNew<vtkCutter> cutter;
	cutter->SetCutFunction(plane);
	cutter->SetInputConnection(triangulate->GetOutputPort());
	cutter->Update();

	auto samples = ot::sampleVectorGlyphs(*triangulate->GetOutput(), *cutter->GetOutput(), plane, 60);
	ASSERT_GT(samples->GetNumberOfPoints(), 1);
	EXPECT_LE(samples->GetNumberOfPoints(), 60);
	auto* sampledVectors = samples->GetPointData()->GetVectors();
	ASSERT_NE(sampledVectors, nullptr);
	for (vtkIdType index = 0; index < samples->GetNumberOfPoints(); ++index)
	{
		double point[3], vector[3];
		samples->GetPoint(index, point);
		sampledVectors->GetTuple(index, vector);
		EXPECT_NEAR(plane->EvaluateFunction(point), 0.0, 1e-12);
		for (int axis = 0; axis < 3; ++axis)
		{
			EXPECT_GE(point[axis], 0.0);
			EXPECT_LE(point[axis], 2.0);
			EXPECT_NEAR(vector[axis], point[axis], 1e-12);
		}
	}
}

TEST(VisualizationService, LogarithmicGlyphLengthsKeepMagnitudesForColoring)
{
	vtkNew<vtkPoints> points;
	vtkNew<vtkDoubleArray> vectors;
	vectors->SetNumberOfComponents(3);
	vtkNew<vtkDoubleArray> magnitudes;
	constexpr double minimum = 1.8e-9;
	constexpr double maximum = 8.29e5;
	const double midpoint = std::sqrt(minimum * maximum);
	for (double magnitude : {0.0, minimum, midpoint, maximum, 2.0 * maximum})
	{
		points->InsertNextPoint(magnitude, 0.0, 0.0);
		vectors->InsertNextTuple3(0.0, -magnitude, 0.0);
		magnitudes->InsertNextValue(magnitude);
	}

	vtkNew<vtkPolyData> samples;
	samples->SetPoints(points);
	samples->GetPointData()->SetVectors(vectors);
	samples->GetPointData()->SetScalars(magnitudes);

	ot::scaleGlyphVectorsLogarithmically(*samples, minimum, maximum);

	auto* scaled = samples->GetPointData()->GetVectors();
	EXPECT_DOUBLE_EQ(scaled->GetComponent(0, 1), 0.0);
	EXPECT_DOUBLE_EQ(scaled->GetComponent(1, 1), -0.02);
	EXPECT_NEAR(scaled->GetComponent(2, 1), -0.265, 1e-12);
	EXPECT_DOUBLE_EQ(scaled->GetComponent(3, 1), -1.0);
	EXPECT_DOUBLE_EQ(scaled->GetComponent(4, 1), -1.0);
	EXPECT_EQ(samples->GetPointData()->GetScalars(), magnitudes.GetPointer());
	EXPECT_DOUBLE_EQ(samples->GetPointData()->GetScalars()->GetTuple1(1), minimum);
}
