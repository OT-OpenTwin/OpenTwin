// @otlicense
// File: CartesianFIT2DTest.cpp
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

#include "OTCartesianMesh/CartesianFIT2D.h"
#include <gtest/gtest.h>
#include <map>
#include <stdexcept>

namespace
{
	using FIT = CartesianFIT2D;
	using Fill = std::vector<CartesianMeshFill::ItemIndex>;

	TEST(CartesianFIT2D, ConductorsFollowConstrainedEdges)
	{
		const std::vector<double> lines{ 0, 1, 2, 3, 4, 5, 6, 7 };
		std::vector<char> mask(49, 1);
		Fill cells(49, 1);
		auto count = [&]() {
			return FIT(lines, lines, mask, cells, { {}, {}, { true } }, 1.).conductorLoops().rows();
		};
		EXPECT_EQ(count(), 1u);
		cells[2 + 7 * 3] = 2;
		EXPECT_EQ(count(), 2u);
		mask[5 + 7 * 3] = 0;
		EXPECT_EQ(count(), 3u);
		cells[6 + 7 * 3] = 0; // Connect the masked hole to the outer wall.
		EXPECT_EQ(count(), 2u);
		cells[1 + 7 * 3] = cells[7 * 3] = 2;
		EXPECT_EQ(count(), 1u);
	}

	void checkComplex(const FIT& fit)
	{
		const auto& g = fit.gradient();
		const auto& c = fit.curl();
		ASSERT_EQ(g.rows(), fit.diagonals().length.size());
		ASSERT_EQ(c.columns, g.rows());
		ASSERT_EQ(c.rows(), fit.diagonals().area.size());
		ASSERT_EQ(g.columns, fit.diagonals().dualArea.size());
		// Form each row of C G exactly, including nodes next to holes and PEC edges.
		for (size_t row = 0; row < c.rows(); ++row)
		{
			std::map<int, int> product;
			for (size_t i = c.offsets[row]; i < c.offsets[row + 1]; ++i)
			{
				const int edge = c.column[i];
				ASSERT_LT(static_cast<size_t>(edge), g.rows());
				for (size_t j = g.offsets[edge]; j < g.offsets[edge + 1]; ++j)
				{
					ASSERT_LT(static_cast<size_t>(g.column[j]), g.columns);
					product[g.column[j]] += c.sign[i] * g.sign[j];
				}
			}
			for (const auto& entry : product) EXPECT_EQ(entry.second, 0) << row << ", " << entry.first;
		}
	}
}

TEST(CartesianFIT2D, MagneticWallsClipDualCells)
{
	const FIT fit({ 0, 2 }, { 0, 4 }, { 1 }, { 1 }, { {}, { false, 3., 2. } }, 1., { true, true, true, true });
	checkComplex(fit);
	EXPECT_EQ(fit.conductorLoops().rows(), 0u);
	const auto& d = fit.diagonals();
	ASSERT_EQ(d.dualArea.size(), 4u);
	for (size_t i = 0; i < 4; ++i)
	{
		EXPECT_DOUBLE_EQ(d.dualArea[i], 2.);
		EXPECT_DOUBLE_EQ(d.epsilonW[i], 6. * FIT::epsilon0);
	}
	ASSERT_EQ(d.length.size(), 4u);
	EXPECT_DOUBLE_EQ(d.dualLength[0], 2.);
	EXPECT_DOUBLE_EQ(d.dualLength[2], 1.);
	EXPECT_DOUBLE_EQ(d.epsilonT[0], 3. * FIT::epsilon0);
	EXPECT_DOUBLE_EQ(d.muT[2], 8. * FIT::mu0);
}

TEST(CartesianFIT2D, PecTakesPrecedenceAtMagneticWall)
{
	const FIT fit({ 0, 1, 3 }, { 0, 2, 5 }, { 1, 1, 0, 1 }, Fill(4, 1),
		{ {}, {} }, 1., { false, true, true, true });
	checkComplex(fit);
	const auto& id = fit.indices();
	EXPECT_EQ(id.ew[0], -1);
	EXPECT_EQ(id.ew[7], -1);
	EXPECT_EQ(id.eu[4], -1);
	ASSERT_GE(id.ew[8], 0);
	EXPECT_DOUBLE_EQ(fit.diagonals().dualArea[id.ew[8]], 1.5);
	ASSERT_GE(id.ew[1], 0);
	EXPECT_DOUBLE_EQ(fit.diagonals().dualArea[id.ew[1]], 1.5);
}

TEST(CartesianFIT2D, RectangularGuideAndMetric)
{
	FIT fit({ 0, 1, 3, 6 }, { 0, 2, 6 }, std::vector<char>(6, 1), Fill(6, 1),
		{ {}, { false, 4., 3., 2. } }, 0.001);
	const auto& d = fit.diagonals();
	ASSERT_EQ(d.length.size(), 7u);
	ASSERT_EQ(d.dualArea.size(), 2u);
	ASSERT_EQ(d.area.size(), 6u);
	EXPECT_DOUBLE_EQ(d.length[1], 0.002);
	EXPECT_DOUBLE_EQ(d.dualLength[1], 0.003);
	EXPECT_DOUBLE_EQ(d.dualArea[0], 4.5e-6);
	EXPECT_DOUBLE_EQ(d.area[5], 12.e-6);
	EXPECT_DOUBLE_EQ(d.epsilonW[0], FIT::epsilon0 * 4. * 4.5e-6);
	EXPECT_DOUBLE_EQ(d.sigmaW[0], 9.e-6);
	EXPECT_DOUBLE_EQ(d.muW[5], FIT::mu0 * 3. * 12.e-6);
	for (size_t i = 0; i < d.length.size(); ++i)
		EXPECT_DOUBLE_EQ(d.epsilonT[i] * d.muT[i], FIT::epsilon0 * FIT::mu0 * 12.);
	const auto& g = fit.gradient();
	ASSERT_EQ(g.offsets[2] - g.offsets[1], 2u);
	EXPECT_EQ(g.sign[g.offsets[1]], -1);
	EXPECT_EQ(g.sign[g.offsets[1] + 1], 1);
	const auto& c = fit.curl();
	ASSERT_EQ(c.offsets[1], 2u);
	EXPECT_EQ(c.column[0], fit.indices().ev[1]);
	EXPECT_EQ(c.sign[0], 1);
	EXPECT_EQ(c.column[1], fit.indices().eu[3]);
	EXPECT_EQ(c.sign[1], -1);
	checkComplex(fit);
}

TEST(CartesianFIT2D, HolePecAndFieldFree)
{
	std::vector<char> mask(30, 1);
	Fill cells(30, 1);
	mask[0] = 0;
	cells[14] = 2;
	cells[22] = 0;
	FIT fit({ 0, 1, 2, 4, 5, 6, 7 }, { 0, 1, 3, 4, 7, 9 }, mask, cells, { {}, {}, { true } }, 1.);
	const auto& id = fit.indices();
	EXPECT_EQ(fit.curl().rows(), 27u);
	EXPECT_EQ(id.hw[0], -1);
	EXPECT_EQ(id.hw[14], -1);
	EXPECT_EQ(id.hw[22], -1);
	EXPECT_EQ(id.eu[14], -1);
	EXPECT_EQ(id.eu[20], -1);
	EXPECT_EQ(id.ev[16], -1);
	EXPECT_EQ(id.ev[17], -1);
	EXPECT_EQ(id.ew[16], -1);
	EXPECT_GE(id.eu[13], 0);
	ASSERT_GT(fit.gradient().columns, 0u);
	checkComplex(fit);
}

TEST(CartesianFIT2D, EmptyAndInvalidSections)
{
	const std::vector<double> lines{ 0, 1 };
	FIT empty(lines, lines, { 1 }, { 0 }, {}, 1.);
	EXPECT_EQ(empty.curl().rows(), 0u);
	checkComplex(empty);
	EXPECT_THROW(FIT(lines, lines, {}, { 0 }, {}, 1.), std::invalid_argument);
	EXPECT_THROW(FIT(lines, lines, { 1 }, { 1 }, {}, 1.), std::invalid_argument);
	EXPECT_THROW(FIT(lines, { 0, 0 }, { 1 }, { 0 }, {}, 1.), std::invalid_argument);
	EXPECT_THROW(FIT(lines, lines, { 1 }, { 0 }, {}, 0.), std::invalid_argument);
}
