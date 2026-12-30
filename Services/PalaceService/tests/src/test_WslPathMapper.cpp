// @otlicense
// File: test_WslPathMapper.cpp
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

#include "WslPathMapper.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#endif

#include <chrono>
#include <filesystem>
#include <fstream>
#include <thread>
#include <gtest/gtest.h>

TEST(WslPathMapperTest, ConvertsDriveAndUncPaths) {
	EXPECT_EQ(WslPathMapper::winToWslMountPath(L"C:\\OT\\OpenTwin\\model.msh"), "/mnt/c/OT/OpenTwin/model.msh");
	EXPECT_EQ(WslPathMapper::winToWslMountPath(L"D:\\Data With Spaces\\sim.json"), "/mnt/d/Data With Spaces/sim.json");
	EXPECT_EQ(WslPathMapper::winToWslMountPath(L"\\\\wsl.localhost\\FedoraLinux-44\\var\\tmp\\job1"), "/var/tmp/job1");
	EXPECT_EQ(WslPathMapper::winToWslMountPath(L"\\\\wsl$\\Ubuntu\\home\\user\\test"), "/home/user/test");

	const auto unc = WslPathMapper::wslToWinUncPath(L"FedoraLinux-44", "/var/tmp/palace_job1");
	EXPECT_EQ(unc.wstring(), L"\\\\wsl.localhost\\FedoraLinux-44\\var\\tmp\\palace_job1");
}

TEST(WslPathMapperTest, QuotesPosixShellArguments) {
	EXPECT_EQ(WslPathMapper::quotePosixShellArg("simple"), "'simple'");
	EXPECT_EQ(WslPathMapper::quotePosixShellArg("a'b"), "'a'\"'\"'b'");
}

TEST(WslPathMapperTest, StagesAndCleansHost9PWorkspace) {
	namespace fs = std::filesystem;
	const fs::path tempBase = fs::temp_directory_path() / "ot_palace_test_staging";
	fs::create_directories(tempBase);

	const fs::path srcFile = tempBase / "input.msh";
	{
		std::ofstream out(srcFile);
		out << "$MeshFormat\n2.2 0 8\n$EndMeshFormat\n";
	}

	const StagingWorkspace ws = WslPathMapper::prepareStagingDir(L"Ubuntu", StagingMode::SharedHost9P, "unit_run", tempBase);
	EXPECT_EQ(ws.mode, StagingMode::SharedHost9P);
	EXPECT_TRUE(fs::exists(ws.winWorkDir));
	EXPECT_FALSE(ws.linuxWorkDir.empty());

	const TransferStats stats = WslPathMapper::stageInputFile(srcFile, ws.winWorkDir, "model.msh");
	EXPECT_EQ(stats.fileCount, 1u);
	EXPECT_GT(stats.totalBytes, 0u);
	EXPECT_TRUE(fs::exists(ws.winWorkDir / "model.msh"));

	EXPECT_TRUE(WslPathMapper::cleanupStagingDir(ws.winWorkDir));
	fs::remove_all(tempBase);
}

#ifdef _WIN32
TEST(WslPathMapperTest, RetriesTransientlyLockedStagingDirectory) {
	namespace fs = std::filesystem;
	const fs::path lockedDir = fs::temp_directory_path() / ("ot_palace_test_locked_" + WslPathMapper::makeUniqueRunId());
	fs::create_directories(lockedDir / "postpro");

	const fs::path lockedFile = lockedDir / "postpro" / "eig.csv";
	HANDLE hFile = CreateFileW(
		lockedFile.c_str(),
		GENERIC_WRITE,
		0, // exclusive lock (no sharing)
		nullptr,
		CREATE_NEW,
		FILE_ATTRIBUTE_NORMAL,
		nullptr
	);
	ASSERT_NE(hFile, INVALID_HANDLE_VALUE);

	std::jthread releaser([hFile]() {
		std::this_thread::sleep_for(std::chrono::milliseconds(100));
		CloseHandle(hFile);
	});

	const std::error_code ec = WslPathMapper::removeStagingDir(lockedDir);
	EXPECT_FALSE(ec) << ec.message();
	EXPECT_FALSE(fs::exists(lockedDir));
	EXPECT_FALSE(WslPathMapper::cleanupStagingDir(lockedDir));
}
#endif
