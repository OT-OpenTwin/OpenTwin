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

#include <sstream>
#include "SolverThermalStationary.h"
#include "VTRFieldReader.h"
#include "gtest/gtest.h"

TEST(GetDPService, TestName) {
  EXPECT_EQ(1, 1);
  EXPECT_TRUE(true);
}
TEST(GetDPService, AveragesAdjacentNormalFluxOnFixedTemperatureFaces)
{
    class ThermalSolverFixture : public SolverThermalStationary
    {
    public:
        using SolverBase::readNormalHeatFlowSurface;
    };

    std::istringstream wall("2 1  0 1 0  1 0 0  0 0 0  0 0 0  300 300 300\n");
    std::istringstream adjacent(
        "4 2  0 0 1  1 0 1  0 1 1  0 0 2  0 0 0  0 0 -100  0 0 -100  0 0 -100  0 0 -100\n"
        "4 3  0 0 -1  0 0 0  1 0 0  0 1 0  0 0 0  0 0 -100  5 0 -3  10 1 -6  0 20 -9\n");
    std::list<std::string> nodes;
    std::list<std::array<double, 3>> vectors;
    std::list<std::vector<size_t>> cells;

    ThermalSolverFixture::readNormalHeatFlowSurface(wall, adjacent, nodes, vectors, cells);

    ASSERT_EQ(cells.size(), 1);
    EXPECT_EQ(cells.front(), (std::vector<size_t>{0, 1, 2}));
    EXPECT_EQ(nodes, (std::list<std::string>{"0 0 0", "0 1 0", "1 0 0"}));
    ASSERT_EQ(vectors.size(), 1);
    EXPECT_EQ(vectors.front(), (std::array<double, 3>{0.0, 0.0, -6.0}));
}

TEST(VTRFieldReader, ReadFile)
{
	auto grid = VTRFieldReader::readFile();
	ASSERT_NE(grid.GetPointer(), nullptr);
	EXPECT_GT(grid->GetNumberOfPoints(), 0);
}