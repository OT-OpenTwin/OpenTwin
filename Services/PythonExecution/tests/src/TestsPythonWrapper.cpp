// @otlicense
// File: TestsPythonWrapper.cpp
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
#include "PythonObjectBuilder.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <cstdlib>
#include <filesystem>

TEST(PythonInitializationDeathTest, AddsExistingPython311ManifestEnvironmentToSearchPath)
{
	EXPECT_EXIT(
		{
			InterpreterPathSettings settings(static_cast<ot::UID>(42));
			PythonWrapper wrapper;
			wrapper.initializePythonInterpreter(settings);
			wrapper.execute("import sys\npaths = sys.path\n");
			CPythonObjectBorrowed paths = wrapper.getGlobalVariable("paths", "__main__");
			PythonObjectBuilder builder;
			const auto searchPaths = builder.getStringList(paths, "paths");
			const auto basePath = std::filesystem::path(settings.getManifestEnvironmentsBasePath());
			const auto environment = basePath / "42";
			const bool found = std::any_of(searchPaths.begin(), searchPaths.end(), [&](const std::string& path)
				{ return std::filesystem::path(path).lexically_normal() == environment; });
			std::exit(found && basePath.filename() == "PythonEnvironments" ? EXIT_SUCCESS : EXIT_FAILURE);
		},
		testing::ExitedWithCode(EXIT_SUCCESS), "");
}

TEST_F(FixturePythonWrapper, UsesPython311WithSeparateBuildTools)
{
	ExecuteString(
		"import sys, pathlib, packaging, pip\n"
		"version = sys.version_info.major * 100 + sys.version_info.minor\n"
		"tools_are_separate = int(all(pathlib.Path(module.__file__).parent.parent.name == 'PythonBuildTools' for module in (packaging, pip)))\n",
		getMainModulName());
	EXPECT_EQ(getGlobalVariable("version", getMainModulName()), 311);
	EXPECT_EQ(getGlobalVariable("tools_are_separate", getMainModulName()), 1);
}
TEST_F(FixturePythonWrapper, RepeatedExecution)
{
	const std::string command = "variable = variable + 1";
	const int repetitions = 100000;

	ExecuteString("variable = 0", getMainModulName());
	for (int i = 0; i < repetitions; i++)
	{
		ExecuteString(command, getMainModulName());
	}
	EXPECT_EQ(getGlobalVariable("variable", getMainModulName()), repetitions);
}

TEST_F(FixturePythonWrapper, ThrowWhenPythonRaises)
{
	const std::string command = "raise ValueError('invalid input')";
	EXPECT_THROW(ExecuteString(command, getMainModulName()), PythonException);
}

TEST_F(FixturePythonWrapper, GetGlobalVariableValue)
{
	ExecuteString("variable = 13",getMainModulName());
	int returnValue = getGlobalVariable("variable", getMainModulName());
	EXPECT_EQ(returnValue, 13);
}

TEST_F(FixturePythonWrapper, GetGlobalVariableValue_NewModule)
{
	const std::string modulName = "Example";
	ExecuteString("variable = 13", modulName);
	EXPECT_EQ(getGlobalVariable("variable", modulName), 13);
}
TEST_F(FixturePythonWrapper, GetGlobalVariableValue_WrongModule)
{
	const std::string modulName = "Bubble";
	ExecuteString("variable = 13", modulName);
	EXPECT_THROW(getGlobalVariable("variable", getMainModulName()), PythonException);
}

TEST_F(FixturePythonWrapper, GetGlobalVariableValue_NotExisting)
{
	const std::string modulName = "Example";
	ExecuteString("variable = 13", modulName);
	EXPECT_THROW(getGlobalVariable("NotExisting", getMainModulName()), PythonException);
}

TEST_F(FixturePythonWrapper, FunctionWithReturnValue)
{
	const std::string expectedValue = "Hello World";
	const std::string script = "def example():\n"
								"\tvariable = \"Hello \"\n"
								"\tvariable = variable + \"World\"\n"
								"\treturn variable";
	ExecuteString(script, getMainModulName());
	std::string returnValue = ExecuteFunctionWithReturnValue("example", getMainModulName());
	EXPECT_EQ(expectedValue, returnValue);
}

TEST_F(FixturePythonWrapper, FunctionWithReturnValueRepeated)
{
	const std::string expectedValue = "Hello World";
	const std::string script = "def example():\n"
		"\tvariable = \"Hello \"\n"
		"\tvariable = variable + \"World\"\n"
		"\treturn variable";
	ExecuteString(script, getMainModulName());
	for (int i = 0; i < 100; i++)
	{
		std::string returnValue = ExecuteFunctionWithReturnValue("example", getMainModulName());
		EXPECT_EQ(expectedValue, returnValue);
	}
}


TEST_F(FixturePythonWrapper, FunctionWithParameter)
{
	const int expectedValue = 26;
	const std::string script = "def example(value):\n"
		"\tvalue = value * 2\n"
		"\treturn value";
	ExecuteString(script, getMainModulName());
	int parameter = 13;
	int returnValue = ExecuteFunctionWithParameter("example",parameter, getMainModulName());
	EXPECT_EQ(expectedValue, returnValue);
}

TEST_F(FixturePythonWrapper, FunctionWithParameterRepeated)
{
	const int expectedValue = 26;
	const std::string script = "def example(value):\n"
		"\tvalue = value * 2\n"
		"\treturn value";
	ExecuteString(script, getMainModulName());
	int parameter = 13;
	for (int i = 0; i < 100; i++)
	{
		int returnValue = ExecuteFunctionWithParameter("example", parameter, getMainModulName());
		EXPECT_EQ(expectedValue, returnValue);
	}
}


TEST_F(FixturePythonWrapper, FunctionWithMultipleParameter)
{
	const int expectedValue = 29;
	const std::string script = "def example(value1, value2, stringValue):\n"
		"\tvalue = (value1 + value2) * 2\n"
		"\tif(stringValue == \"Suppe\"):\n"
		"\t\tvalue = value + 3\n"
		"\telse:\n"
		"\t\tvalue = value + 7\n"
		"\treturn value";
	ExecuteString(script, getMainModulName());
	
	int parameter1 = 7;
	int parameter2 = 6;
	std::string parameter3 = "Suppe";

	int returnValue = ExecuteFunctionWithMultipleParameter("example", parameter1, parameter2, parameter3, getMainModulName());
	EXPECT_EQ(expectedValue, returnValue);
}

TEST_F(FixturePythonWrapper, FunctionWithMultipleParameterRepeated)
{
	const int expectedValue = 29;
	const std::string script = "def example(value1, value2, stringValue):\n"
		"\tvalue = (value1 + value2) * 2\n"
		"\tif(stringValue == \"Suppe\"):\n"
		"\t\tvalue = value + 3\n"
		"\telse:\n"
		"\t\tvalue = value + 7\n"
		"\treturn value";
	ExecuteString(script, getMainModulName());

	int parameter1 = 7;
	int parameter2 = 6;
	std::string parameter3 = "Suppe";
	for (int i = 0; i < 100; i++)
	{
		int returnValue = ExecuteFunctionWithMultipleParameter("example", parameter1, parameter2, parameter3, getMainModulName());
		EXPECT_EQ(expectedValue, returnValue);
	}
}


TEST_F(FixturePythonWrapper, FunctionNotExisting)
{
	const std::string expectedValue = "Hello World";
	const std::string script = "def example():\n"
		"\tvariable = \"Hello \"\n"
		"\tvariable = variable + \"World\"\n"
		"\treturn variable";
	ExecuteString(script, getMainModulName());
	EXPECT_THROW(ExecuteFunctionWithReturnValue("NotExisting", getMainModulName()), PythonException);
}

TEST_F(FixturePythonWrapper, PythonExtensionWithParameter)
{
	const int expectedValue = 20;
	const std::string module = "InitialTestModule";
	std::string function = "WithOneParameter";
	int result = ExecuteFunctionWithParameter(function, 7, module);
	EXPECT_EQ(expectedValue, result);
}

TEST_F(FixturePythonWrapper, PythonExtensionWithParameterRepeated)
{
	const int expectedValue = 20;
	const std::string module = "test";
	std::string function = "ThisIsATest";
	const std::string script = "import InitialTestModule\n"
		"def ThisIsATest(x):\n"
		"\treturn InitialTestModule.WithOneParameter(x)\n";
	ExecuteString(script, module);
	for (int i = 0; i < 100; i++)
	{
		int result = ExecuteFunctionWithParameter(function, 7, module);
		EXPECT_EQ(expectedValue, result);
	}
}

TEST_F(FixturePythonWrapper, PythonExtensionWithoutParameter)
{
	const std::string expectedValue = "Hello from the extension";
	const std::string module = "InitialTestModule";
	std::string function = "WithoutParameter";
	std::string result = ExecuteFunctionWithReturnValue(function, module);
	EXPECT_EQ(expectedValue, result);
}


TEST_F(FixturePythonWrapper, PythonExtensionWithMultipleParameter)
{
	const int expectedValue = 33;
	const std::string module = "InitialTestModule";
	std::string function = "WithMultipleParameter";
	
	int parameter1 = 7;
	int parameter2 = 6;
	std::string parameter3 = "Suppe";

	int result = ExecuteFunctionWithMultipleParameter(function,parameter1,parameter2,parameter3, module);
	EXPECT_EQ(expectedValue, result);
}

TEST_F(FixturePythonWrapper, PythonExtensionWithMultipleParameterRepeated)
{
	const int expectedValue = 33;
	std::string function = "ThisIsATest";
	const std::string script = "import InitialTestModule\n"
		"def ThisIsATest(x, y, z):\n"
		"\treturn InitialTestModule.WithMultipleParameter(x,y,z)\n";
	ExecuteString(script, getMainModulName());
	
	for (int i = 0; i < 100; i++)
	{
		int result = ExecuteFunctionWithMultipleParameter(function, 7,6, "Suppe", getMainModulName());
		EXPECT_EQ(expectedValue, result);
	}
}


TEST_F(FixturePythonWrapper, PythonExtensionFromOtherModule)
{
	const std::string script = "import InitialTestModule\n"
		"value = InitialTestModule.WithoutParameter()";
	ExecuteString(script + "\nlength = len(value)", "someModule");
	EXPECT_EQ(getGlobalVariable("length", "someModule"), 24);
}

TEST_F(FixturePythonWrapper, PythonExtensionFunctionGetter)
{
	const std::string anotherScript = "import InitialTestModule\n"
		"def add(x,y):\n"
		"\tvalue = InitialTestModule.WithOneParameter(x)\n"
		"\treturn value + y\n"
		;
	ExecuteString(anotherScript, "anotherModule");

	const std::string script = "import InitialTestModule\n"
		"def main():\n"
		"\tfunct = InitialTestModule.getFunction(\"anotherModule\",\"add\")\n"
		"\treturnValue = funct(3,5)\n"
		"\treturn str(returnValue)\n"
		;
	ExecuteString(script, "mainModule");

	std::string result = ExecuteFunctionWithReturnValue("main", "mainModule");
	
	EXPECT_EQ(result, "21");
}

TEST_F(FixturePythonWrapper, PythonImportsStandardLibraryModule)
{
	const std::string script = "import json\n"
		"value = json.loads('42')\n";
	ExecuteString(script, getMainModulName());
	EXPECT_EQ(getGlobalVariable("value", getMainModulName()), 42);
}
