// @otlicense
// File: SubprocessManager.h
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

#pragma once

#include "ProgressParser.h"

#include <functional>
#include <system_error>

class SubprocessManager {
public:
	SubprocessManager(const std::function<void(int)>& _progress, const std::function<void(const std::string&)>& _output)
		: m_progress(_progress), m_output(_output) {}

	// Returns false if cancelled before launch. A controlled stop still produces results. Execution errors throw.
	bool execute(const std::string& _solverDir, const std::string& _workDir, const std::string& _script, double _energyStopLevel,
		const std::function<bool()>& _abortRequested = {});
	const std::string& getLogText() const { return m_logText; }
	static std::error_code removeWorkingDirectory(const std::string& directory);

private:
	std::function<void(int)> m_progress;
	std::function<void(const std::string&)> m_output;
	std::string m_logText;
	ProgressParser m_progressParser;
};
