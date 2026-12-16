// @otlicense
// File: CartesianMeshFillTest.cpp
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

#include "CartesianMeshCreation.h"
#include "OTCADEntities/EntityGeometry.h"
#include "OTModelEntities/CartesianMeshFill.h"
#include "OTModelEntities/EntityMeshCartesianData.h"
#include "OTModelEntities/EntityMeshCartesianFace.h"
#include "OTModelEntities/EntityMeshCartesianFaceList.h"
#include "OTModelEntities/EntityMeshCartesianItem.h"

#include "gtest/gtest.h"
#include <stdexcept>

class CartesianMeshFillTest : public testing::Test
{
protected:
	EntityMeshCartesianData mesh;
	EntityGeometry outer, inner;
	EntityMeshCartesianItem outerItem, innerItem;
	std::vector<EntityMeshCartesianItem*> items{ &outerItem, &innerItem };
	std::vector<EntityGeometry*> original;
	CartesianMeshCreation mesher;

	void SetUp() override
	{
		mesh.getMeshLinesX() = { -3, -1, 0, 1, 3, 5 };
		mesh.getMeshLinesY() = { 0, 1, 3, 4, 9 };
		mesh.getMeshLinesZ() = { 0, 1, 2, 4 };
		original.resize(mesh.getNumberCells(), nullptr);
		outer.setName("outer");
		inner.setName("inner");
	}

	void extract()
	{
		std::map<std::pair<EntityGeometry*, EntityGeometry*>, CartesianMeshBoundaryFacets*> patches;
		mesher.extractInterfaces(original, &mesh, patches);
		mesher.storeBoundaryFaces(patches);
		mesher.storeBoundaryFacesList(patches, &mesh);
		for (auto& patch : patches)
		{
			const int id = patch.second->getFaceEntity()->getSurfaceId();
			auto attach = [&](EntityGeometry* shape, int surface) {
				if (!shape) return;
				auto& item = shape == &outer ? outerItem : innerItem;
				const size_t n = item.getNumberFaces();
				item.setNumberFaces(n + 1);
				item.setFace(n, surface);
			};
			attach(patch.first.first, id);
			attach(patch.first.second, -id);
			delete patch.second;
		}
	}

	void checkAllDirections()
	{
		const size_t n[] = { mesh.getNumberLinesX() - 1, mesh.getNumberLinesY() - 1, mesh.getNumberLinesZ() - 1 };
		for (int normal = 0; normal < 3; normal++)
		{
			SCOPED_TRACE(normal);
			const int u = (normal + 1) % 3;
			const int v = (normal + 2) % 3;
			CartesianMeshFill index(mesh, items, normal);
			std::vector<CartesianMeshFill::ItemIndex> volume, plane, crop;
			index.createVolumeFill(volume);
			ASSERT_EQ(volume.size(), n[0] * n[1] * n[2]);
			for (size_t w = 0; w < n[normal]; w++)
			{
				index.createPlaneFill(w, plane);
				index.createPlaneFill(w, 1, n[u] - 1, 1, n[v], crop);
				ASSERT_EQ(plane.size(), n[u] * n[v]);
				ASSERT_EQ(crop.size(), (n[u] - 2) * (n[v] - 1));
				for (size_t j = 0; j < n[v]; j++)
				{
					for (size_t i = 0; i < n[u]; i++)
					{
						size_t xyz[3];
						xyz[u] = i;
						xyz[v] = j;
						xyz[normal] = w;
						auto shape = original[xyz[0] + (n[0] + 1) * (xyz[1] + (n[1] + 1) * xyz[2])];
						const unsigned expected = shape == &outer ? 1 : shape == &inner ? 2 : 0;
						EXPECT_EQ(volume[xyz[0] + n[0] * (xyz[1] + n[1] * xyz[2])], expected);
						EXPECT_EQ(plane[i + n[u] * j], expected);
						if (i > 0 && i < n[u] - 1 && j > 0)
						{
							EXPECT_EQ(crop[i - 1 + (n[u] - 2) * (j - 1)], expected);
						}
					}
				}
			}
		}
	}
};

TEST_F(CartesianMeshFillTest, NestedShapesAndCavities)
{
	for (size_t z = 0; z < 3; z++)
	{
		for (size_t y = 0; y < 4; y++)
		{
			for (size_t x = 0; x < 5; x++)
			{
				original[x + 6 * (y + 5 * z)] = (z == 1 && y == 1 && x > 0 && x < 4) ? &inner : &outer;
			}
		}
	}
	original[2 + 6 * (1 + 5)] = nullptr;
	extract();
	checkAllDirections();
}

TEST_F(CartesianMeshFillTest, AlternatingOwnersAndUnassignedCells)
{
	for (size_t i = 0; i < original.size(); i++)
	{
		original[i] = i % 7 == 0 ? nullptr : i % 2 == 0 ? &inner : &outer;
	}
	extract();
	checkAllDirections();
}

TEST_F(CartesianMeshFillTest, EmptyVolumeAndInvalidBounds)
{
	extract();
	checkAllDirections();
	CartesianMeshFill index(mesh, items);
	std::vector<CartesianMeshFill::ItemIndex> plane;
	EXPECT_THROW(index.createPlaneFill(3, plane), std::out_of_range);
	EXPECT_THROW(index.createPlaneFill(0, 0, 6, 0, 1, plane), std::out_of_range);
	EXPECT_THROW(CartesianMeshFill(mesh, items, -1), std::invalid_argument);
}

TEST_F(CartesianMeshFillTest, RejectsConformalAndIncompleteSurfaces)
{
	original[0] = &outer;
	extract();
	auto face = mesh.getMeshFaces()->getFace(1);
	ASSERT_NE(face, nullptr);
	face->setNumberCellFaces(0, 1);
	EXPECT_THROW(CartesianMeshFill(mesh, items), std::invalid_argument);
	face->setType(EntityMeshCartesianFace::POINT_BASED);
	EXPECT_THROW(CartesianMeshFill(mesh, items), std::invalid_argument);
}
