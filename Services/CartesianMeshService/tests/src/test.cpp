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

#include "MeshLineCalculator.h"
#include "OTCADEntities/EntityGeometry.h"

#include <BRepBuilderAPI_MakeFace.hxx>
#include <ElSLib.hxx>
#include <gp.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Sphere.hxx>
#include <gp_Torus.hxx>

#include <algorithm>
#include <cmath>
#include "gtest/gtest.h"

TEST(CartesianMeshService, PartialCylinderUsesTransverseCenterAndTrimmedExtrema)
{
	const gp_Cylinder cylinder(gp_Ax3(gp_Pnt(4.0, 5.0, 6.0), gp::DZ(), gp::DX()), 2.0);
	const double startAngle = 0.2;
	const double endAngle = 2.0;
	EntityGeometry geometry(0, nullptr, nullptr, nullptr);
	geometry.setName("Partial cylinder");
	geometry.setBrep(BRepBuilderAPI_MakeFace(cylinder, startAngle, endAngle, 0.0, 3.0).Face());

	// Deliberately omit the Y maximum between the tessellation nodes.
	EntityFacetData* facets = geometry.getFacets();
	auto& nodes = facets->getNodeVector();
	nodes.resize(3);
	nodes[0].setCoords(4.0 + 2.0 * std::cos(startAngle), 5.0 + 2.0 * std::sin(startAngle), 6.0);
	nodes[1].setCoords(4.0 + 2.0 * std::cos(endAngle), 5.0 + 2.0 * std::sin(endAngle), 6.0);
	nodes[2].setCoords(nodes[0].getCoord(0), nodes[0].getCoord(1), 9.0);
	facets->getTriangleList().emplace_back(0, 1, 2, 0);

	EntityMeshCartesian mesh(0, nullptr, nullptr, nullptr);
	MeshLineCalculator calculator;
	calculator.setMesh(&mesh);
	calculator.setMeshEntities({ &geometry });
	calculator.setMaximumEdgeLength(0.37);
	calculator.setStepsAlongDiagonal(1.0);
	calculator.setMaximumMeshRatio(100.0);
	calculator.updateMeshLines();

	const auto hasLine = [&calculator](int direction, double position)
	{
		const auto& lines = calculator.getMeshLines(direction);
		return std::any_of(lines.begin(), lines.end(), [position](double coord) { return std::abs(coord - position) < 1e-8; });
	};

	EXPECT_TRUE(hasLine(0, 4.0));
	EXPECT_TRUE(hasLine(0, 4.0 + 2.0 * std::cos(endAngle)));
	EXPECT_TRUE(hasLine(0, 4.0 + 2.0 * std::cos(startAngle)));
	EXPECT_TRUE(hasLine(1, 5.0));
	EXPECT_TRUE(hasLine(1, 5.0 + 2.0 * std::sin(startAngle)));
	EXPECT_TRUE(hasLine(1, 7.0));
	EXPECT_TRUE(hasLine(2, 6.0));
	EXPECT_FALSE(hasLine(2, 7.5));
	EXPECT_TRUE(hasLine(2, 9.0));
}

TEST(CartesianMeshService, PartialSphereUsesCenterAndTrimmedExtrema)
{
	const gp_Sphere sphere(gp_Ax3(gp_Pnt(4.0, 5.0, 6.0), gp::DZ(), gp::DX()), 2.0);
	const double uMin = 0.2, uMax = 2.0;
	const double vMin = 0.3, vMax = 1.1;
	EntityGeometry geometry(0, nullptr, nullptr, nullptr);
	geometry.setName("Partial sphere");
	geometry.setBrep(BRepBuilderAPI_MakeFace(sphere, uMin, uMax, vMin, vMax).Face());

	EntityFacetData* facets = geometry.getFacets();
	auto& nodes = facets->getNodeVector();
	const gp_Pnt corners[] = {
		ElSLib::Value(uMin, vMin, sphere),
		ElSLib::Value(uMax, vMin, sphere),
		ElSLib::Value(uMin, vMax, sphere)
	};
	for (const gp_Pnt& corner : corners)
		nodes.emplace_back().setCoords(corner.X(), corner.Y(), corner.Z());
	facets->getTriangleList().emplace_back(0, 1, 2, 0);

	EntityMeshCartesian mesh(0, nullptr, nullptr, nullptr);
	MeshLineCalculator calculator;
	calculator.setMesh(&mesh);
	calculator.setMeshEntities({ &geometry });
	calculator.setMaximumEdgeLength(0.37);
	calculator.setStepsAlongDiagonal(1.0);
	calculator.setMaximumMeshRatio(100.0);
	calculator.updateMeshLines();

	const auto hasLine = [&calculator](int direction, double position)
	{
		const auto& lines = calculator.getMeshLines(direction);
		return std::any_of(lines.begin(), lines.end(), [position](double coord) { return std::abs(coord - position) < 1e-8; });
	};

	EXPECT_TRUE(hasLine(0, corners[1].X()));
	EXPECT_TRUE(hasLine(0, 4.0));
	EXPECT_TRUE(hasLine(0, corners[0].X()));
	EXPECT_TRUE(hasLine(1, 5.0));
	EXPECT_TRUE(hasLine(1, corners[2].Y()));
	EXPECT_TRUE(hasLine(1, 5.0 + 2.0 * std::cos(vMin)));
	EXPECT_TRUE(hasLine(2, 6.0));
	EXPECT_TRUE(hasLine(2, corners[0].Z()));
	EXPECT_TRUE(hasLine(2, corners[2].Z()));
}

TEST(CartesianMeshService, PartialTorusUsesOnlyInnerRadiusPointsOnTheFace)
{
	const gp_Torus torus(gp_Ax3(gp_Pnt(4.0, 5.0, 6.0), gp::DZ(), gp::DX()), 3.0, 1.0);
	const double uMin = 0.3, uMax = 4.0;
	const double vMin = 0.4, vMax = 4.3;
	EntityGeometry geometry(0, nullptr, nullptr, nullptr);
	geometry.setName("Partial torus");
	geometry.setBrep(BRepBuilderAPI_MakeFace(torus, uMin, uMax, vMin, vMax).Face());

	EntityFacetData* facets = geometry.getFacets();
	auto& nodes = facets->getNodeVector();
	const gp_Pnt corners[] = {
		ElSLib::Value(uMin, vMin, torus),
		ElSLib::Value(uMax, vMin, torus),
		ElSLib::Value(uMin, vMax, torus)
	};
	for (const gp_Pnt& corner : corners)
		nodes.emplace_back().setCoords(corner.X(), corner.Y(), corner.Z());
	facets->getTriangleList().emplace_back(0, 1, 2, 0);

	EntityMeshCartesian mesh(0, nullptr, nullptr, nullptr);
	MeshLineCalculator calculator;
	calculator.setMesh(&mesh);
	calculator.setMeshEntities({ &geometry });
	calculator.setMaximumEdgeLength(0.37);
	calculator.setStepsAlongDiagonal(1.0);
	calculator.setMaximumMeshRatio(100.0);
	calculator.updateMeshLines();

	const auto hasLine = [&calculator](int direction, double position)
	{
		const auto& lines = calculator.getMeshLines(direction);
		return std::any_of(lines.begin(), lines.end(), [position](double coord) { return std::abs(coord - position) < 1e-8; });
	};

	const double outerRadius = 3.0 + std::cos(vMin);
	EXPECT_TRUE(hasLine(0, 4.0 - outerRadius));
	EXPECT_TRUE(hasLine(0, 4.0));
	EXPECT_TRUE(hasLine(0, corners[0].X()));
	EXPECT_TRUE(hasLine(1, corners[1].Y()));
	EXPECT_TRUE(hasLine(1, 5.0));
	EXPECT_TRUE(hasLine(1, 5.0 + outerRadius));
	EXPECT_TRUE(hasLine(2, corners[2].Z()));
	EXPECT_FALSE(hasLine(2, 6.0));
	EXPECT_TRUE(hasLine(2, 7.0));

	EXPECT_TRUE(hasLine(0, 2.0));
	EXPECT_FALSE(hasLine(0, 6.0));
	EXPECT_TRUE(hasLine(1, 7.0));
	EXPECT_FALSE(hasLine(1, 3.0));
}
