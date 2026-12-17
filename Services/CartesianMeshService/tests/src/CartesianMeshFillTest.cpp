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
#include "OTCartesianMesh/CartesianMeshFill.h"
#include "OTCartesianMesh/CartesianPortMask.h"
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

	void fillShape(EntityGeometry& body)
	{
		std::vector<char> shapeFill;
		std::vector<CartesianMeshFillFront> front(mesh.getNumberCells());
		std::map<EntityGeometry*, double> priorities;
		std::map<std::pair<EntityGeometry*, EntityGeometry*>, bool> overlaps;
		mesher.fillSingleShape(&body, original, shapeFill, &mesh, priorities, overlaps, front, nullptr);
	}

	void checkPort(const CartesianPortMask& mask)
	{
		const int normal = mask.getNormalDirection();
		CartesianMeshFill fill(mesh, items, normal);
		std::vector<CartesianMeshFill::ItemIndex> plane, crop;
		fill.createPlaneFill(mask.getPlaneIndex(), plane);
		fill.createPlaneFill(mask.getPlaneIndex(), mask.getUBegin(), mask.getUEnd(),
			mask.getVBegin(), mask.getVEnd(), crop);
		ASSERT_EQ(crop.size(), mask.getMask().size());
		for (size_t i = 0; i < crop.size(); ++i)
			EXPECT_EQ(crop[i] != 0, mask.getMask()[i] != 0) << i;

		const size_t n[] = { mesh.getNumberLinesX() - 1, mesh.getNumberLinesY() - 1, mesh.getNumberLinesZ() - 1 };
		const size_t nu = n[(normal + 1) % 3];
		for (size_t i = 0; i < plane.size(); ++i)
		{
			size_t xyz[3];
			xyz[normal] = mask.getPlaneIndex();
			xyz[(normal + 1) % 3] = i % nu;
			xyz[(normal + 2) % 3] = i / nu;
			const size_t index = xyz[0] + (n[0] + 1) * (xyz[1] + (n[1] + 1) * xyz[2]);
			EXPECT_EQ(original[index] != nullptr, mask.isInside(i % nu, i / nu)) << i;
			EXPECT_EQ(plane[i] != 0, mask.isInside(i % nu, i / nu)) << i;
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

namespace
{
	// Extrude a counterclockwise quadrilateral. Duplicate the vertices per face
	// to exercise welding across the rim just as with CAD facets.
	void addPrism(EntityFacetData& data, const double xy[4][2])
	{
		auto quad = [&](int a, int b, int c, int d, ot::UID face)
		{
			auto& nodes = data.getNodeVector();
			const size_t first = nodes.size();
			for (int k : { a, b, c, d })
				nodes.emplace_back().setCoords(xy[k % 4][0], xy[k % 4][1], k < 4 ? 1. : 5.);
			data.getTriangleList().emplace_back(first, first + 1, first + 2, face);
			data.getTriangleList().emplace_back(first, first + 2, first + 3, face);
		};
		quad(0, 3, 2, 1, 0);
		quad(4, 5, 6, 7, 1);
		for (int i = 0; i < 4; ++i)
		{
			const int j = (i + 1) % 4;
			quad(i, j, j + 4, i + 4, i + 2);
		}
	}
}

TEST_F(CartesianMeshFillTest, PortMaskAllAxesAndSnappedPlanes)
{
	mesh.getMeshLinesX() = { -2, 0, 1, 2, 3, 4, 6, 9 };
	mesh.getMeshLinesY() = { -1, 1, 2, 3, 4, 5, 7 };
	mesh.getMeshLinesZ() = { 0, 1, 2, 4, 5, 8 };
	original.assign(mesh.getNumberCells(), nullptr);
	const double corners[4][2] = { { 1, 1 }, { 6, 1 }, { 6, 5 }, { 1, 5 } };
	auto facets = outer.getFacets();
	addPrism(*facets, corners);
	fillShape(outer);
	extract();
	const int low[] = { 2, 1, 1 };
	const int high[] = { 6, 5, 4 };
	const ot::UID first[] = { 5, 2, 0 };
	const ot::UID last[] = { 3, 4, 1 };
	for (int d = 0; d < 3; ++d)
	{
		SCOPED_TRACE(d);
		checkPort(CartesianPortMask(mesh, { { facets, { first[d] } } }, d, low[d], true));
		checkPort(CartesianPortMask(mesh, { { facets, { last[d] } } }, d, high[d], false));
		checkPort(CartesianPortMask(mesh, { { facets, { first[d] } } }, d, low[d] + 1, true));
	}
	EXPECT_THROW(CartesianPortMask(mesh, { { facets, { 0, 1 } } }, 2, 1, true), std::invalid_argument);
	EXPECT_THROW(CartesianPortMask(mesh, { { facets, { 99 } } }, 2, 1, true), std::invalid_argument);
	EXPECT_THROW(CartesianPortMask(mesh, { { facets, { 0 } } }, 2, 0, false), std::out_of_range);
}

TEST_F(CartesianMeshFillTest, PortMaskSlopedEdgesAndSeparateBodies)
{
	mesh.getMeshLinesX() = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 };
	mesh.getMeshLinesY() = { 0, 1, 2, 3, 4, 5, 6, 7, 8 };
	mesh.getMeshLinesZ() = { 0, 1, 2, 3, 4, 5, 6 };
	original.assign(mesh.getNumberCells(), nullptr);
	const double diamond[4][2] = { { 1, 4 }, { 4, 1 }, { 7, 4 }, { 4, 7 } };
	const double box[4][2] = { { 8, 2 }, { 10, 2 }, { 10, 6 }, { 8, 6 } };
	addPrism(*outer.getFacets(), diamond);
	addPrism(*inner.getFacets(), box);
	fillShape(outer);
	fillShape(inner);
	extract();
	CartesianPortMask mask(mesh, { { outer.getFacets(), { 0 } }, { inner.getFacets(), { 0 } } }, 2, 1, true);
	EXPECT_FALSE(mask.isInside(7, 4));
	EXPECT_FALSE(mask.isInside(1, 1));
	EXPECT_TRUE(mask.isInside(8, 4));
	checkPort(mask);
}

TEST_F(CartesianMeshFillTest, PortMaskAnnulusWithSplitEndFace)
{
	mesh.getMeshLinesX().clear();
	for (int i = -10; i <= 10; ++i) mesh.getMeshLinesX().push_back(i);
	mesh.getMeshLinesY() = mesh.getMeshLinesX();
	mesh.getMeshLinesZ() = { -1, 0, 1, 2, 3, 4, 5 };
	original.assign(mesh.getNumberCells(), nullptr);
	auto facets = outer.getFacets();
	const int segments = 48;
	for (int i = 0; i < segments; ++i)
	{
		const double angle = 2. * std::acos(-1.) * i / segments;
		for (double z : { 0., 4. })
			for (double r : { 3.5, 8.5 })
				facets->getNodeVector().emplace_back().setCoords(r * std::cos(angle), r * std::sin(angle), z);
	}
	auto quad = [&](int a, int b, int c, int d, ot::UID face)
	{
		facets->getTriangleList().emplace_back(a, b, c, face);
		facets->getTriangleList().emplace_back(a, c, d, face);
	};
	for (int i = 0; i < segments; ++i)
	{
		const int a = 4 * i, b = 4 * ((i + 1) % segments);
		quad(a, b, b + 1, a + 1, i < segments / 2 ? 0 : 1);
		quad(a + 2, a + 3, b + 3, b + 2, 2);
		quad(a, a + 2, b + 2, b, 3);
		quad(a + 1, b + 1, b + 3, a + 3, 4);
	}
	fillShape(outer);
	extract();
	CartesianPortMask half(mesh, { { facets, { 0 } } }, 2, 1, true);
	EXPECT_TRUE(half.isInside(10, 15));
	EXPECT_FALSE(half.isInside(10, 4));
	CartesianPortMask ring(mesh, { { facets, { 0, 1 } } }, 2, 1, true);
	EXPECT_FALSE(ring.isInside(10, 10));
	EXPECT_TRUE(ring.isInside(10, 4));
	checkPort(ring);
	checkPort(CartesianPortMask(mesh, { { facets, { 2 } } }, 2, 5, false));
}
