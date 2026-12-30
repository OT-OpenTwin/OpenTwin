// @otlicense
// File: test_WslProcessRunner.cpp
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

#include "WslProcessRunner.h"

#include <gtest/gtest.h>

TEST(WslProcessRunnerTest, PreCancelledRunnerReturnsCancelledWithoutLaunching) {
	WslProcessRunner runner;
	runner.requestCancel();
	EXPECT_TRUE(runner.isCancelRequested());

	const ProcessResult res = runner.runWslCommand(L"uname -s");
	EXPECT_TRUE(res.cancelled);
	EXPECT_FALSE(res.success);

	runner.resetCancel();
	EXPECT_FALSE(runner.isCancelRequested());
}

TEST(WslProcessRunnerTest, AutoDetectsInstalledPalaceEnvironmentWhenWslPresent) {
	const auto distros = WslProcessRunner::listInstalledDistros();
	if (distros.empty()) {
		GTEST_SKIP() << "No WSL2 distributions installed on this host.";
	}

	const ResolvedPalaceEnvironment env = WslProcessRunner::resolvePalaceEnvironment("Auto", "auto");
	if (!env.found) {
		GTEST_SKIP() << "AWS Palace not installed in detected WSL2 distributions: " << env.diagnosticMessage;
	}

	EXPECT_FALSE(env.distro.empty());
	EXPECT_FALSE(env.palaceBinaryPath.empty());
}
