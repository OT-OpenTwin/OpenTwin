// @otlicense
// File: InterpreterPathSettings.cpp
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

#include "InterpreterPathSettings.h"
#include "OTSystem/OperatingSystem.h"
#include "OTCore/String.h"
#include "OTCore/Logging/Logger.h"
#include "PredefinedEnvironments.h"
#include <Python.h>

InterpreterPathSettings::InterpreterPathSettings(ot::UID _manifestUID)
{
	setupBasePaths();
	m_customEnvironmentName = _manifestUID == ot::invalidUID ? "" : std::to_string(_manifestUID);
	m_pathsAreSet = true;
}

InterpreterPathSettings::InterpreterPathSettings(const std::string& _predefinedEnvironmentName)
{
	m_predefinedEnvironment = true;
	OT_LOG_D("Initialize interpreter path settings for predefined environment: " + _predefinedEnvironmentName);
	setupBasePaths();

	if (_predefinedEnvironmentName == "Pyrit")
	{
		// Environment is a special, which already exists in the python interpreter installation
		OT_LOG_D("Initialize Pyrit environment");
		m_customEnvironmentName = PredefinedEnvironments::getPyritEnvironmentName();
	}
	else if (_predefinedEnvironmentName == "Core")
	{
		m_customEnvironmentName = "";
	}
	else
	{
		throw std::exception(("Initialisation with unknown environment: " + m_customEnvironmentName).c_str());
	}
	m_pathsAreSet = true;
}

void InterpreterPathSettings::setupBasePaths()
{
	std::string devEnvRootName = "OPENTWIN_DEV_ROOT";
	std::string devEnvRoot = ot::OperatingSystem::getEnvironmentVariableString(devEnvRootName.c_str());
	const std::string sharedNoAdminRightsPath = ot::OperatingSystem::getEnvironmentVariableString("PROGRAMDATA");
	if (sharedNoAdminRightsPath.empty())
	{
		OT_LOG_E("Failed to find PROGRAMDATA folder. Custom package installation for python will fail.");
	}
	else
	{
		m_manifestEnvironmentBase = sharedNoAdminRightsPath + "\\OpenTwin\\PythonEnvironments";
		// Python 3.11 uses the original manifest directory so existing environments can be reused.
		if (PY_MAJOR_VERSION != 3 || PY_MINOR_VERSION != 11)
		{
			m_manifestEnvironmentBase += "-" + std::to_string(PY_MAJOR_VERSION) + "." + std::to_string(PY_MINOR_VERSION);
		}
	}
	const std::string pythonRoot = ot::OperatingSystem::getEnvironmentVariableString("OT_PYTHON_ROOT");
	if (!devEnvRoot.empty() && !pythonRoot.empty())
	{
		m_environmentsBase = pythonRoot + "\\Environments";
		m_binPath = pythonRoot + "\\Interpreter\\Release";
		m_dllPath = m_environmentsBase + "\\CoreEnvironment\\DLLs\\Release";
	}
	else if (devEnvRoot.empty())
	{
		m_environmentsBase = ".\\PythonEnvironments";
		m_binPath = ".";
	}
	else
	{
		m_environmentsBase = devEnvRoot + "\\Deployment\\PythonEnvironments";
		m_binPath = devEnvRoot + "\\Deployment";
	}
	m_home = m_environmentsBase + "\\CoreEnvironment";
	if (m_dllPath.empty())
		m_dllPath = m_home + "\\DLLs";
	m_libPath = m_home + "\\Lib";
	std::string buildToolPath = m_environmentsBase + "\\" +  PredefinedEnvironments::getBuildToolsEnvironmentName();
	m_defaultEnvironments.push_back(buildToolPath);
}
