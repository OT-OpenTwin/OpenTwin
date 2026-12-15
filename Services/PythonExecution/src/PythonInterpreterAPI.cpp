// @otlicense
// File: PythonInterpreterAPI.cpp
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

#include "PythonInterpreterAPI.h"
#include "Application.h"

#include "PythonLoadedModules.h"
#include "PythonModuleAPI.h"
#include "EntityBuffer.h"
#include "DataBuffer.h"
#include "PackageHandler.h"

#include "PackageHandler.h"
#include "PredefinedEnvironments.h"

#include "OTModelEntities/EntityAPI.h"
#include "OTModelEntities/EntityFileText.h"

#include <thread>

void PythonInterpreterAPI::initializeEnvironment(ot::UID _manifestEntityUID)
{
	OT_LOG_D("Initialize environment from manifest " + std::to_string(_manifestEntityUID));
	m_packageHandler.initializeManifest(_manifestEntityUID);
	ot::UID manifestUID = (m_packageHandler.getManifestUID());
	m_interpreterPathSettings = InterpreterPathSettings(manifestUID);
	m_wrapper.initializePythonInterpreter(m_interpreterPathSettings);
	
	//Means to check installation progress from other threads
	m_packageHandler.setInstallationNotifier(&m_workerWaiterState);
	
	if (m_interpreterPathSettings.getCustomEnvironmentName().empty())
	{
		m_packageHandler.setRunningInCoreEnvironment();
		OT_LOG_D("Running without custom environment. No additional installations allowed.");
	}
	else
	{
		//Installation may take some time, do it in a separate thread. Executions are stopped via the WorkerWaiterState until installation is done.
		std::string manifestEnvironmentPath = "";
		if (!m_interpreterPathSettings.getCustomEnvironmentName().empty())
		{
			manifestEnvironmentPath = m_interpreterPathSettings.getManifestEnvironmentsBasePath() + "/" + m_interpreterPathSettings.getCustomEnvironmentName();
		}
		std::thread workerThread(&PackageHandler::initializeEnvironmentWithManifest, &m_packageHandler, manifestEnvironmentPath);
		workerThread.detach();
	}

	m_wrapper.setPackageHandler(&m_packageHandler);
	m_garbageCollector.setInterpreterPathSettings(m_interpreterPathSettings);
	std::thread garbageCollectorThread(&EnvironmentsGarbageCollector::run, &m_garbageCollector);
	garbageCollectorThread.detach();
}

void PythonInterpreterAPI::initializeEnvironment(const std::string& _environmentName)
{
	OT_LOG_D("Initialize environment from predefined environment " + _environmentName);

	//Pyrit or OpenEMS next to a custom environment or instead ?
	m_interpreterPathSettings = InterpreterPathSettings(_environmentName);
	
	m_wrapper.initializePythonInterpreter(m_interpreterPathSettings);

	//Means to check installation progress from other threads
	m_packageHandler.setInstallationNotifier(&m_workerWaiterState);

	if(m_interpreterPathSettings.getCustomEnvironmentName().empty())
	{
		m_packageHandler.setRunningInCoreEnvironment();
		OT_LOG_D("Running without custom environment. No additional installations allowed.");
	}
	else
	{
		m_packageHandler.setRunningInFixedEnvironment();
		OT_LOG_D("Running with fixed environment. No additional installations allowed.");		
	}
	m_wrapper.setPackageHandler(&m_packageHandler);
	m_garbageCollector.setInterpreterPathSettings(m_interpreterPathSettings);
	std::thread garbageCollectorThread(&EnvironmentsGarbageCollector::run, &m_garbageCollector);
	garbageCollectorThread.detach();
}

void PythonInterpreterAPI::checkEnvironmentIsInitialised(ot::UID _manifestEntityUID)
{
	m_packageHandler.initializeManifest(_manifestEntityUID);
}

void PythonInterpreterAPI::execute(std::list<std::string>& _scripts, std::list<PythonParameter>& _parameterSet, const std::list<std::string>& _entryPoints)
{
	if (!m_workerWaiterState.m_isWorkDone)
	{
		OT_LOG_D("Waiting for environment initialisation to finish...");
		std::unique_lock<std::mutex> lock(m_workerWaiterState.m_mutex);
		m_workerWaiterState.m_conditionalVariable.wait(lock);
		OT_LOG_D("... continue execution.");
	}
	assert(_scripts.size() == _parameterSet.size());
	std::list<ot::EntityInformation> scriptEntities = ensureScriptsAreLoaded(_scripts, _entryPoints);
	auto currentParameters = _parameterSet.begin();
	
	PythonObjectBuilder pyObBuilder;
	EntityBuffer::instance().clearBuffer();// Entities and properties are buffered by name. It needs to be cleared, so that no outdated entities are accessed in the next execution.
	
	for (ot::EntityInformation& scriptEntity : scriptEntities)
	{
		try
		{
			std::string moduleName = PythonLoadedModules::instance().getModuleName(scriptEntity).value();
			std::string entryPoint = m_moduleEntrypointByModuleName[moduleName];
			
			PythonParameter& parametersForScript = *currentParameters;

			std::string executorName = parametersForScript.getCallingEntity(); // May be empty string if nothing was set on the requesting side. 
			CPythonObjectNew executor = pyObBuilder.setString(executorName);
			if (!executor)
				throw PythonException();
			CPythonObjectNew args(PyTuple_Pack(1, static_cast<PyObject *>(executor)));
			if (!args)
				throw PythonException();
			
			const bool hasKwargs = !parametersForScript.getAdditionalParameter().ObjectEmpty();
			CPythonObjectNew kwargs(hasKwargs ? pyObBuilder.ConvertKwargsMap(parametersForScript) : CPythonObjectNew(nullptr));
			if (hasKwargs && !kwargs)
				throw PythonException();

			OT_LOG_D("Execute script " + scriptEntity.getEntityName());
			CPythonObjectNew pReturnValue = m_wrapper.executeFunction(entryPoint, args,kwargs, moduleName);
			try
			{
				if (PyUnicode_Check(pReturnValue))
				{
					const std::string returnString = pyObBuilder.getStringValue(pReturnValue, "");
					DataBuffer::instance().addReturnData(scriptEntity.getEntityName(),returnString);
				}
			}
			catch (std::exception&){}
			currentParameters++;
			OT_LOG_D("Script execution succeeded");
		}
		catch (const std::exception& e)
		{
			const std::string message = "Script " + scriptEntity.getEntityName() + " failed in execution due to: " + std::string(e.what());
			throw std::exception(message.c_str());
		}
	}
	EntityBuffer::instance().saveChangedEntities();
}

void PythonInterpreterAPI::execute(const std::string& command) noexcept(false)
{
	if (!m_workerWaiterState.m_isWorkDone)
	{
		OT_LOG_D("Waiting for environment initialisation to finish...");
		std::unique_lock<std::mutex> lock(m_workerWaiterState.m_mutex);
		m_workerWaiterState.m_conditionalVariable.wait(lock);
		OT_LOG_D("... continue execution.");
	}

	std::string moduleName = std::to_string(EntityBase::getUidGenerator()->getUID());
	CPythonObjectNew pReturnValue = m_wrapper.execute(command,moduleName);
	ot::ReturnValues returnValues;
	PythonObjectBuilder pyObBuilder;
	try
	{
		const std::string returnString = pyObBuilder.getStringValue(pReturnValue, "");
		DataBuffer::instance().addReturnData("", returnString);
	}
	catch (std::exception&) { 
	}
}

void PythonInterpreterAPI::cleanup()
{
	m_packageHandler.clearBuffer();
}

std::list<ot::EntityInformation> PythonInterpreterAPI::ensureScriptsAreLoaded(const std::list<std::string>& _scripts, const std::list<std::string>& _entryPointFunctionNames)
{
	//First we get the information of the used scripts
	std::list<std::string> uniqueScriptNames = _scripts;
	uniqueScriptNames.sort();
	uniqueScriptNames.unique();
	std::list<ot::EntityInformation> entityInfos;
	ot::ModelServiceAPI::getEntityInformation(uniqueScriptNames, entityInfos);
	
	std::map<std::string, ot::EntityInformation> entityInfosByName;
	for (const ot::EntityInformation& entityInfo : entityInfos)
	{
		entityInfosByName[entityInfo.getEntityName()] = entityInfo;
	}
 
	//If some of the requested scripts are not existend in the current model state, we end the execution here
	if (entityInfos.size() != uniqueScriptNames.size())
	{
		std::string missingScripts = "";
		for (std::string& scriptName : uniqueScriptNames)
		{
			auto entityInfoByName =	entityInfosByName.find(scriptName);

			if (entityInfoByName == entityInfosByName.end())
			{ 
				missingScripts += scriptName + ", "; 
			}
		}
		missingScripts = missingScripts.substr(0, missingScripts.size() - 2);
		throw std::exception(("scripts were not found: " + missingScripts).c_str());
	}
	
	//Now we load all scripts
	Application::instance().prefetchDocumentsFromStorage(entityInfos);
	std::list<std::string> scriptExecutions;
	for (ot::EntityInformation& entityInfo : entityInfos)
	{
		OT_LOG_D("Loading script " + entityInfo.getEntityName());
		const std::string scriptExecution = loadScipt(entityInfo);
		scriptExecutions.push_back(scriptExecution);
	}
	
	for (const std::string& scriptExecution : scriptExecutions)
	{
		m_packageHandler.extractMissingPackages(scriptExecution);
	}
	
	m_packageHandler.importMissingPackages();
	auto entityInfo = entityInfos.begin();
	auto entryPointFunctionName = _entryPointFunctionNames.begin();
	for (const std::string& scriptExecution : scriptExecutions)
	{
		addScriptAsModule(scriptExecution, *entityInfo, *entryPointFunctionName);
		if (entityInfo != entityInfos.end())
		{
			entityInfo++;
			entryPointFunctionName++;
		}
	}
	//Now we build up a list of the execution scripts but with their entityInformation instead of their plain names
	std::list<ot::EntityInformation> scriptEntityInfoList;
	for (const std::string& scriptName : _scripts)
	{
		scriptEntityInfoList.push_back(entityInfosByName[scriptName]);
	}
	assert(scriptEntityInfoList.size() == entityInfos.size());
	return scriptEntityInfoList;
}

std::string PythonInterpreterAPI::loadScipt(const ot::EntityInformation& _entityInformation)
{
	try
	{
		EntityBase* baseEntity = ot::EntityAPI::readEntityFromEntityIDandVersion(_entityInformation.getEntityID(), _entityInformation.getEntityVersion());
		if (!baseEntity) {
			throw ot::Exception::ObjectNotFound("Failed to read entity from ID and Version { \"ID\": " + std::to_string(_entityInformation.getEntityID()) + ", \"Version\": " + std::to_string(_entityInformation.getEntityVersion()) + " }");
		}
		std::unique_ptr<EntityFileText> script(dynamic_cast<EntityFileText*>(baseEntity));
		if (!script) {
			throw ot::Exception::InvalidType("Invalid entity type { \"Expected\": \"" + EntityFileText::className() + "\", \"Actual\": \"" + baseEntity->getClassName() + "\" }");
		}
		std::string execution = script->getText();
		return execution;
	}
	catch (std::exception& e)
	{
		const std::string message = "Failed to load script: " + _entityInformation.getEntityName() + " due to: " + e.what();
		throw std::exception(message.c_str());
	}
}

void PythonInterpreterAPI::addScriptAsModule(const std::string _execution, const ot::EntityInformation& _entityInformation, const std::string& _entryPointFunctionName)
{
	//First we add a module for the script execution. This way there won't be any namespace conflicts between the scripts since they are all executed in the same namespace
	const std::string moduleName = PythonLoadedModules::instance().addModuleForEntity(_entityInformation);
	if (moduleName == "")
	{
		const std::string message = "failed to determine a module name for script: " + _entityInformation.getEntityName();
		throw std::exception(message.c_str());
	}
	
	//Executing the script in this module will only add the contained functions to the module. No return value expected. Error handling by the wrapper
	auto result = m_wrapper.execute(_execution, moduleName);
	
	//Since potentially multiple functions exist in a module, an entry point needs to be explicitly defined
	PythonModuleAPI& moduleAPI = PythonModuleAPI::instance();
	moduleAPI.setEntryPoint(moduleName, _entryPointFunctionName);
	const std::string entryPoint = moduleAPI.getModuleEntryPoint(moduleName);
	OT_LOG_D("Determined entry point for " + _entityInformation.getEntityName() + " to be: " + entryPoint);
	m_moduleEntrypointByModuleName[moduleName] = entryPoint;
}

