// @otlicense
// File: PythonWrapper.cpp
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

#include <signal.h>
#include "PythonWrapper.h"
#include "PythonExtension.h"
#include "Application.h"
#include "OTSystem/OperatingSystem.h"
#include "OTCore/Logging/Logger.h"

#include <thread>

#define PY_ARRAY_UNIQUE_SYMBOL PythonWrapper_ARRAY_API

#include "PythonObjectBuilder.h"
#include "OTCore/String.h"
#include <iostream>
#include "OutputPipeline.h"
#include "PackageHandler.h"

PythonWrapper::PythonWrapper()
{
	signal(SIGABRT, &signalHandlerAbort);
	OutputPipeline::instance().setupOutputPipeline();
}

PythonWrapper::~PythonWrapper() {
	if (!m_interpreterSuccessfullyInitialized) {
		closePythonInterpreter();
	}


}

void PythonWrapper::closePythonInterpreter() {
	int success = Py_FinalizeEx();
	if (success == -1) {
		throw PythonException();
	}
}


void PythonWrapper::initializePythonInterpreter(InterpreterPathSettings& _interpreterPathSettings)
{
	OT_LOG_D("Intializing Python interpreter");
	std::list<std::wstring> lookupPaths;
	const std::list<std::string>& defaultPaths = _interpreterPathSettings.getDefaultEnvironments();
	for (const std::string& defaultPath : defaultPaths)
	{
		lookupPaths.push_back(ot::String::toWString(defaultPath));
	}
	std::wstring homeW = ot::String::toWString(_interpreterPathSettings.getHomePath());
	lookupPaths.push_back(homeW);
	lookupPaths.push_back(ot::String::toWString(_interpreterPathSettings.getLibPath()));
	lookupPaths.push_back(ot::String::toWString(_interpreterPathSettings.getDllPath()));
	lookupPaths.push_back(ot::String::toWString(_interpreterPathSettings.getBinPath()));

	
	if (!_interpreterPathSettings.getCustomEnvironmentName().empty())
	{
		std::string customEnvironmentPath = _interpreterPathSettings.isPredefinedEnvironment() ?  _interpreterPathSettings.getEnvironmentsBasePath() : _interpreterPathSettings.getManifestEnvironmentsBasePath();
		customEnvironmentPath += "/" + _interpreterPathSettings.getCustomEnvironmentName();
		lookupPaths.push_back(ot::String::toWString(customEnvironmentPath));
		OT_LOG_D("Custom environment: " + customEnvironmentPath);
	}
	
	PyConfig config;
	PyConfig_InitIsolatedConfig(&config);
	config.module_search_paths_set = 1;
	config.site_import = 1;
	std::string debugPathOverview = "";
	PyStatus status = PyConfig_SetString(&config, &config.home, homeW.c_str());
	for (const std::wstring& pathComponent : lookupPaths) {
		if (PyStatus_Exception(status))
			break;
		status = PyWideStringList_Append(&config.module_search_paths, pathComponent.c_str());
		debugPathOverview += ot::String::toString(pathComponent) + ";";
	}

	OT_LOG_D("Python path: " + debugPathOverview);
	OT_LOG_D("Python home: " + _interpreterPathSettings.getHomePath());

	if (!PyStatus_Exception(status))
	{
		if (PyImport_AppendInittab("OpenTwin", PythonExtensions::PyInit_OpenTwin) < 0)
			status = PyStatus_Error("Failed to register the OpenTwin module.");
		else
			status = Py_InitializeFromConfig(&config);
	}
	PyConfig_Clear(&config);
	if (PyStatus_Exception(status))
	{
		const char* reason = status.err_msg ? status.err_msg : "Initialization requested an exit.";
		throw std::runtime_error(std::string("Failed to initialize Python: ") + reason);
	}
	m_interpreterSuccessfullyInitialized = true;

	OutputPipeline::instance().initiateRedirect();
}

void PythonWrapper::addToSysPath(const std::string& _newPathComponent) {
	const std::string addToPythonPath = "import sys\n"
		"sys.path.append(\""+_newPathComponent+"\")\n";
	execute(addToPythonPath);
}

void PythonWrapper::signalHandlerAbort(int _sig) {
	signal(SIGABRT, &signalHandlerAbort);
	Application::instance().getCommunicationHandler().writeToServer("OUTPUT:Abort was called and interpreter is being closed.");
	exit(ot::AppExitCode::GeneralError);
}



CPythonObjectNew PythonWrapper::execute(const std::string& _executionCommand, const std::string& _moduleName) {
	assert(m_interpreterSuccessfullyInitialized);
	CPythonObjectNew module(getModule(_moduleName));
	CPythonObjectBorrowed globalDirectory(PyModule_GetDict(module));
	CPythonObjectNew result(PyRun_String(_executionCommand.c_str(), Py_file_input, globalDirectory, globalDirectory));

	OutputPipeline::instance().flushOutput();

	if (result == nullptr)
	{
		throw PythonException();
	}

	return result;
}

CPythonObjectNew PythonWrapper::executeFunction(const std::string& _functionName, CPythonObject& _self, CPythonObject& _kwargs, const std::string& _moduleName) {
	assert(m_interpreterSuccessfullyInitialized);
	CPythonObjectNew function(getFunction(_functionName, _moduleName)); 
	
	CPythonObjectNew returnValue(PyObject_Call(function, _self, _kwargs));
	
	OutputPipeline::instance().flushOutput();

	if (!returnValue.ReferenceIsSet())
	{
		throw PythonException();
	}
	return returnValue;
}

CPythonObjectBorrowed PythonWrapper::getGlobalVariable(const std::string& _varName, const std::string& _moduleName) {
	assert(m_interpreterSuccessfullyInitialized);
	CPythonObjectNew module = (getModule(_moduleName));
	CPythonObjectBorrowed globalDirectory(PyModule_GetDict(module));
	CPythonObjectBorrowed pythonVar(PyDict_GetItemString(globalDirectory, _varName.c_str()));
	if (pythonVar == nullptr)
	{
		throw PythonException();
	}
	return pythonVar;
}

CPythonObjectBorrowed PythonWrapper::getGlobalDictionary(const std::string& _moduleName) {
	assert(m_interpreterSuccessfullyInitialized);
	CPythonObjectBorrowed module(PyImport_AddModule(_moduleName.c_str()));
	return PyModule_GetDict(module);
}

CPythonObjectNew PythonWrapper::getFunction(const std::string& _functionName, const std::string& _moduleName) {
	assert(m_interpreterSuccessfullyInitialized);
	CPythonObjectNew module = getModule(_moduleName);
	CPythonObjectNew function(PyObject_GetAttrString(module, _functionName.c_str()));
	if (function == nullptr)
	{
		throw PythonException();
	}

	if (PyCallable_Check(function) != 1)
	{
		throw std::exception(("Function " + _functionName + " does not exist in module " + _moduleName).c_str());
	}
	return function;
}

CPythonObjectNew PythonWrapper::getModule(const std::string& _moduleName) {
	assert(m_interpreterSuccessfullyInitialized);
	CPythonObjectNew module(PyImport_ImportModule(_moduleName.c_str()));

	if (module == nullptr)
	{
		if (_moduleName == "__main__")
		{
			throw PythonException();
		}
		PyErr_Clear();
		CPythonObjectBorrowed newModule(PyImport_AddModule(_moduleName.c_str()));
		if (!newModule)
			throw PythonException();
		return CPythonObjectNew(newModule.release());
	}
	else
	{
		return module;	
	}
}
