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

#include <chrono>
#include <filesystem>
#include <thread>
#include <sstream>
#include "SolverThermalStationary.h"
#include "OTSystem/OperatingSystem.h"
#include "gtest/gtest.h"

TEST(GetDPService, AbortSilentSolver)
{
    namespace fs = std::filesystem;
    using namespace std::chrono_literals;
    const auto work = fs::temp_directory_path() / ("GetDP_abort_" + std::to_string(GetCurrentProcessId()));
    ASSERT_TRUE(fs::create_directory(work));
    // Exercise the deployed GetDP parser with a finite loop and no solver output.
    std::ofstream(work / "model.pro") << R"PRO(
Printf("started") > "started.txt";
For i In {1:2000000}
    a = i;
EndFor
Printf("finished") > "finished.txt";
)PRO";

    class ThermalSolverFixture : public SolverThermalStationary
    {
    public:
        using SolverBase::runExecutableAndWaitForCompletion;
    };
    ThermalSolverFixture solver;
    std::stop_source stop;
    solver.setStopToken(stop.get_token());
    std::jthread cancel([&](std::stop_token done) {
        while (!done.stop_requested())
        {
            if (fs::exists(work / "started.txt"))
            {
                stop.request_stop();
                return;
            }
            std::this_thread::sleep_for(10ms);
        }
    });
    try
    {
        solver.runSolver(work.string(), nullptr);
    }
    catch (const std::string& error)
    {
        ADD_FAILURE() << error;
    }
    cancel.request_stop();
    cancel.join();
    EXPECT_TRUE(stop.stop_requested());
    EXPECT_TRUE(fs::exists(work / "started.txt"));
    EXPECT_FALSE(fs::exists(work / "finished.txt"));

    // A cancelled request must not launch GetDP. A fresh request must still finish.
    std::ofstream(work / "model.pro") << R"PRO(Printf("finished") > "finished.txt";)PRO";
    const auto command = "\"" + ot::OperatingSystem::getEnvironmentVariableString("OPENTWIN_DEV_ROOT") + "\\Deployment\\getdp.exe\" model";
    solver.runExecutableAndWaitForCompletion(command, work.string(), nullptr);
    EXPECT_FALSE(fs::exists(work / "finished.txt"));
    std::stop_source nextRun;
    solver.setStopToken(nextRun.get_token());
    EXPECT_TRUE(solver.runExecutableAndWaitForCompletion(command, work.string(), nullptr));
    EXPECT_TRUE(fs::exists(work / "finished.txt"));
    fs::remove_all(work);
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
