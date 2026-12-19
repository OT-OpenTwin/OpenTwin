// @otlicense
// File: test.cpp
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

#include "SubprocessHandler.h"
#include <gtest/gtest.h>

class SubprocessHandlerTest : public testing::Test {
protected:
	void SetUp() override {
		// Suspend before entry so the child cannot recursively run the tests.
		wchar_t path[32768];
		const DWORD length = GetModuleFileNameW(nullptr, path, 32768);
		ASSERT_GT(length, 0u);
		ASSERT_LT(length, 32768u);
		STARTUPINFOW startup{};
		startup.cb = sizeof(startup);
		PROCESS_INFORMATION process{};
		ASSERT_TRUE(CreateProcessW(path, nullptr, nullptr, nullptr, FALSE, CREATE_SUSPENDED | CREATE_NO_WINDOW,
			nullptr, nullptr, &startup, &process));
		CloseHandle(process.hThread);
		m_observer = process.hProcess;
		ASSERT_TRUE(DuplicateHandle(GetCurrentProcess(), m_observer, GetCurrentProcess(), &m_client,
			0, FALSE, DUPLICATE_SAME_ACCESS));
	}

	void TearDown() override {
		if (m_client) CloseHandle(m_client);
		if (m_observer) {
			if (WaitForSingleObject(m_observer, 0) == WAIT_TIMEOUT) {
				TerminateProcess(m_observer, 1);
				WaitForSingleObject(m_observer, 5000);
			}
			CloseHandle(m_observer);
		}
	}

	void checkShutdown() {
		SubprocessHandler::terminateAndWait(m_client);
		// A zero timeout verifies that shutdown already waited for termination.
		EXPECT_EQ(WaitForSingleObject(m_observer, 0), WAIT_OBJECT_0);
		ASSERT_EQ(m_client, nullptr);
		SubprocessHandler::terminateAndWait(m_client);
		EXPECT_EQ(m_client, nullptr);
	}

	HANDLE m_observer = nullptr;
	HANDLE m_client = nullptr;
};

TEST_F(SubprocessHandlerTest, WaitsForProcessExit) {
	ASSERT_EQ(WaitForSingleObject(m_observer, 0), WAIT_TIMEOUT);
	checkShutdown();
}

TEST_F(SubprocessHandlerTest, ReleasesAlreadyExitedProcess) {
	ASSERT_TRUE(TerminateProcess(m_observer, 0));
	ASSERT_EQ(WaitForSingleObject(m_observer, 5000), WAIT_OBJECT_0);
	checkShutdown();
}
