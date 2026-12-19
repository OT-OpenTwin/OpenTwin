// @otlicense
// File: SubprocessHandler.cpp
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

// Service header
#include "Timeouts.h"
#include "SubprocessHandler.h"
#include "SubprocessManager.h"

// OpenTwin header
#include "OTSystem/SystemProcess.h"
#include "OTSystem/OperatingSystem.h"
#include "OTCore/Logging/Logger.h"

// std header
#include <thread>

SubprocessHandler::SubprocessHandler(SubprocessManager* _manager)
	: m_manager(_manager), m_clientHandle(nullptr), m_performHealthCheck(false), m_healthCheckThread(nullptr)
{
	OTAssertNullptr(m_manager);
}

SubprocessHandler::~SubprocessHandler() {
	m_performHealthCheck = false;
	if (m_healthCheckThread) {
		m_healthCheckThread->join();
		delete m_healthCheckThread;
		m_healthCheckThread = nullptr;
	}
}

bool SubprocessHandler::ensureSubprocessRunning(const std::string& _serverName) {
	if (m_clientHandle) {
		return true;
	}

	std::lock_guard<std::mutex> lock(m_mutex);
	if (m_healthCheckThread) {
		if (m_performHealthCheck) {
			OT_LOG_E("Health check thread already exists");
		}
		m_performHealthCheck = false;
		m_healthCheckThread->join();
		delete m_healthCheckThread;
		m_healthCheckThread = nullptr;
	}

	// Create start args
	std::string subprocessPath = this->findSubprocessPath();
	const std::string arg0_ExecutablePath = "\"" + subprocessPath + "\"";
	const std::string arg1_ServerName = "\"" + _serverName + "\"";
	const std::string arg2_sitePackages = "\"\"";
	const std::string arg3_RedirectOurput = "\"1\"";
	std::string commandLine = arg0_ExecutablePath + " " + arg1_ServerName + " " + arg2_sitePackages + " " + arg3_RedirectOurput;
	OT_LOG_D("Commandline: " + commandLine);
	// Run sub
	ot::RunResult result = ot::SystemProcess::runApplication(subprocessPath + m_executableName, commandLine, m_clientHandle);
	if (!result.isOk()) {
		m_clientHandle = nullptr;
		OT_LOG_E("Failed to start subprocess with error code: " + std::to_string(result.getErrorCode()) + "\nMessage: " + result.getErrorMessage());
		return false;
	}

	// Start health check
	m_performHealthCheck = true;
	m_healthCheckThread = new std::thread(&SubprocessHandler::healthCheckWorker, this);

	return true;
}

std::string SubprocessHandler::findSubprocessPath(void) const {
#ifdef _DEBUG
	const char* otRootFolder = ot::OperatingSystem::getEnvironmentVariable("OPENTWIN_DEV_ROOT");
	if (otRootFolder) {
		std::string result = std::string(otRootFolder) + "\\Deployment\\";
		delete[] otRootFolder;
		otRootFolder = nullptr;
		return result;
	}
	else {
		OT_LOG_E("OPENTWIN_DEV_ROOT environment not set");
		return ".\\";
	}
#else
	return ".\\";
#endif // DEBUG

}

void SubprocessHandler::shutdownSubprocess(void) {
	// Stop health check
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		m_performHealthCheck = false;
	}
	if (m_healthCheckThread) {
		m_healthCheckThread->join();
		delete m_healthCheckThread;
		m_healthCheckThread = nullptr;
	}

	terminateAndWait(m_clientHandle);
}

void SubprocessHandler::terminateAndWait(OT_PROCESS_HANDLE& _handle) {
	// The health check may already have closed the handle.
	if (!_handle) {
		return;
	}

	// TerminateProcess is asynchronous. Keep the handle until exit is confirmed.
	if (!TerminateProcess(_handle, 0)) {
		const DWORD error = GetLastError();
		if (WaitForSingleObject(_handle, 0) != WAIT_OBJECT_0) {
			OT_LOG_E("Failed to terminate subprocess. Windows error " + std::to_string(error));
			return;
		}
	}
	else if (WaitForSingleObject(_handle, INFINITE) != WAIT_OBJECT_0) {
		const DWORD error = GetLastError();
		OT_LOG_E("Failed to wait for subprocess termination. Windows error " + std::to_string(error));
		return;
	}

	CloseHandle(_handle);
	_handle = nullptr;
	OT_LOG_D("Subprocess terminated");
}

void SubprocessHandler::healthCheckWorker(void) {
	while (m_performHealthCheck) {
		std::this_thread::sleep_for(std::chrono::milliseconds(Timeouts::defaultTickTime));
		{
			std::lock_guard<std::mutex> lock(m_mutex);
			if (!ot::SystemProcess::isApplicationRunning(m_clientHandle)) {
				m_performHealthCheck = false;
				
				CloseHandle(m_clientHandle);
				m_clientHandle = nullptr;

				OT_LOG_E("Client process stopped working");

				if (m_manager) {
					m_manager->stopConnectionHandlingAfterCrash();
				}
			}
		}
	}
}

