// @otlicense
// File: FixturePythonAPI.h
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
#pragma once
#include <gtest/gtest.h>
#include "PythonObjectBuilder.h"
#include "PythonModuleAPI.h"
#include "FixturePythonWrapper.h"

class FixturePythonAPI : public testing::Test
{
public:
	CPythonObjectNew CreateParameterSet(const std::list<ot::Variable>& parameterSet)
	{
		PythonObjectBuilder builder;
		return builder.setVariableTuple(parameterSet);
	}

	std::string GetModuleEntryPoint()
	{
		CPythonObjectNew module(PyImport_ImportModule(_moduleName.c_str()));
		if (!module)
			throw PythonException();
		return PythonModuleAPI::instance().getModuleEntryPoint(module);
	}

	void SetupModule(const std::string& script);

protected:
	PythonWrapper& _wrapper = getTestPythonWrapper();
	const std::string _moduleName = std::string("ModuleTest_") + testing::UnitTest::GetInstance()->current_test_info()->name();
};
