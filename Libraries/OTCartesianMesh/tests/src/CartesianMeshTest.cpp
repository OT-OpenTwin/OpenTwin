// @otlicense
// File: CartesianMeshTest.cpp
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
#include "OTCartesianMesh/CartesianPortMask.h"
#include "OTModelEntities/EntityFacetData.h"
#include "OTModelEntities/EntityMeshCartesianData.h"

#include <gtest/gtest.h>
#include <stdexcept>

class CartesianMeshTest : public testing::Test
{
protected:
	EntityMeshCartesianData mesh;
	EntityFacetData facets;

	void SetUp() override
	{
		mesh.getMeshLinesX() = { -1, 0, 1, 2, 4 };
		mesh.getMeshLinesY() = { 0, 1, 2, 3 };
		mesh.getMeshLinesZ() = { 0, 1, 2 };
		// Narrow patch with no cell centre inside, pointing towards negative Z.
		auto& nodes = facets.getNodeVector();
		nodes.emplace_back().setCoords(0.1, 0.1, 0.);
		nodes.emplace_back().setCoords(0.1, 0.4, 0.);
		nodes.emplace_back().setCoords(1.9, 0.1, 0.);
		facets.getTriangleList().emplace_back(0, 1, 2, 7);
	}
};

TEST_F(CartesianMeshTest, RectangleClipsAtMeshAndExcludesEdgeContact)
{
	const std::array<double, 3> low{ 0., -5., 2. }, high{ 2., 1.2, 2. };
	CartesianPortMask mask(mesh, low, high, 2, 2, false);
	EXPECT_EQ(mask.getPlaneIndex(), 1u);
	EXPECT_EQ(mask.getUBegin(), 1u);
	EXPECT_EQ(mask.getUEnd(), 3u);
	EXPECT_EQ(mask.getVBegin(), 0u);
	EXPECT_EQ(mask.getVEnd(), 2u);
	EXPECT_EQ(mask.getMask(), std::vector<char>(4, 1));
	EXPECT_THROW(CartesianPortMask(mesh, low, high, 2, 2, true), std::out_of_range);
	EXPECT_THROW(CartesianPortMask(mesh, low, low, 2, 0, true), std::invalid_argument);
}

TEST_F(CartesianMeshTest, MaskUsesTriangleOverlapAndSnapsToRequestedLayer)
{
	CartesianPortMask mask(mesh, { { &facets, { 7 } } }, 2, 1, true);
	EXPECT_EQ(mask.getPlaneIndex(), 1u);
	EXPECT_DOUBLE_EQ(mask.getPlanePosition(), 1.);
	EXPECT_EQ(mask.getUBegin(), 1u);
	EXPECT_EQ(mask.getUEnd(), 3u);
	EXPECT_EQ(mask.getVBegin(), 0u);
	EXPECT_EQ(mask.getVEnd(), 1u);
	EXPECT_EQ(mask.getMask(), (std::vector<char>{ 1, 1 }));
	EXPECT_FALSE(mask.isInside(0, 0));
	EXPECT_FALSE(mask.isInside(3, 0));
	CartesianPortMask reversed(mesh, { { &facets, { 7 } } }, 2, 1, false, true);
	EXPECT_EQ(reversed.getPlaneIndex(), 0u);
	EXPECT_EQ(reversed.getMask(), mask.getMask());
	EXPECT_DOUBLE_EQ(facets.getNodeVector()[0].getCoord(2), 0.);
}

TEST_F(CartesianMeshTest, RejectsInvalidPlaneOrSelection)
{
	EXPECT_THROW(CartesianPortMask(mesh, {}, 2, 1, true), std::invalid_argument);
	EXPECT_THROW(CartesianPortMask(mesh, { { &facets, { 7 } } }, 0, 1, true), std::invalid_argument);
	EXPECT_THROW(CartesianPortMask(mesh, { { &facets, { 7 } } }, 2, 2, true), std::out_of_range);
	EXPECT_THROW(CartesianPortMask(mesh, { { &facets, { 8 } } }, 2, 1, true), std::invalid_argument);
}

TEST_F(CartesianMeshTest, RejectsInvalidFillInputs)
{
	EXPECT_THROW(CartesianMeshFill(mesh, {}, 3), std::invalid_argument);
	EXPECT_THROW(CartesianMeshFill(mesh, { nullptr }), std::invalid_argument);
	mesh.getMeshLinesY().clear();
	EXPECT_THROW(CartesianMeshFill(mesh, {}), std::invalid_argument);
}
