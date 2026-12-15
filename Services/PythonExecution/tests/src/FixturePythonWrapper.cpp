// @otlicense
// File: FixturePythonWrapper.cpp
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

#include "FixturePythonWrapper.h"
#include "PythonObjectWrapper/CPythonObjectNew.h"
#include "PythonObjectBuilder.h"
#include "TestingPythonExtensions.h"

PythonWrapper& getTestPythonWrapper()
{
	static PythonWrapper wrapper;
	static const bool initialized = [&]()
	{
		if (PyImport_AppendInittab("InitialTestModule", TestingPythonExtensions::PyInit_Testing) < 0)
			throw std::runtime_error("Failed to register InitialTestModule.");
		InterpreterPathSettings settings("Core");
		wrapper.initializePythonInterpreter(settings);
		return true;
	}();
	(void)initialized;
	return wrapper;
}

FixturePythonWrapper::FixturePythonWrapper()
	: _wrapper(getTestPythonWrapper()),
	  _mainModuleName(std::string("WrapperTest_") + testing::UnitTest::GetInstance()->current_test_info()->name())
{
}

void FixturePythonWrapper::ExecuteString(const std::string& command, const std::string& moduleName)
{
	_wrapper.execute(command, moduleName);
}

std::string FixturePythonWrapper::ExecuteFunctionWithReturnValue(const std::string& functionName, const std::string& moduleName)
{
	CPythonObjectNew parameter(PyTuple_New(0));
	CPythonObjectNew kwargs(nullptr);
	CPythonObjectNew returnVal = _wrapper.executeFunction(functionName, parameter, kwargs, moduleName);
	PythonObjectBuilder pyObBuilder;
	return pyObBuilder.getStringValue(returnVal, "return Value");
}

int FixturePythonWrapper::ExecuteFunctionWithParameter(const std::string& functionName, int parameter, const std::string& moduleName)
{
	PythonObjectBuilder pyObBuilder;
	pyObBuilder.StartTupleAssemply(1);
	auto value = pyObBuilder.setInt32(parameter);
	pyObBuilder << &value;
	CPythonObjectNew pythonParameter = pyObBuilder.getAssembledTuple();

	CPythonObjectNew kwargs(nullptr);
	CPythonObjectNew returnVal = _wrapper.executeFunction(functionName, pythonParameter, kwargs, moduleName);
	return pyObBuilder.getInt32Value(returnVal, "return Value");
}

int FixturePythonWrapper::ExecuteFunctionWithMultipleParameter(const std::string& functionName, int parameter1, int parameter2, std::string parameter3, const std::string& moduleName)
{
	PythonObjectBuilder pyObBuilder;
	pyObBuilder.StartTupleAssemply(3);
	auto param1 = pyObBuilder.setInt32(parameter1);
	pyObBuilder << &param1;
	auto param2 = pyObBuilder.setInt32(parameter2);
	pyObBuilder << &param2;
	auto param3 = pyObBuilder.setString(parameter3);
	pyObBuilder << &param3;

	CPythonObjectNew pythonParameter = pyObBuilder.getAssembledTuple();
	
	CPythonObjectNew kwargs(nullptr);
	CPythonObjectNew returnVal = _wrapper.executeFunction(functionName, pythonParameter, kwargs, moduleName);
	return pyObBuilder.getInt32Value(returnVal, "return Value");
}


int32_t FixturePythonWrapper::getGlobalVariable(const std::string& varName, const std::string& moduleName)
{
	PythonObjectBuilder pyObBuilder;
	CPythonObjectBorrowed variable = _wrapper.getGlobalVariable(varName, moduleName);
	return pyObBuilder.getInt32Value(variable, varName);
}
