// @otlicense
// File: TestPythonAPI.cpp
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

#include "FixturePythonAPI.h"


TEST_F(FixturePythonAPI, TestModuleEntryPoint_SingleFunctionInModule)
{
	std::string expectedResult = "HelloWorld";
	std::string script = "import OpenTwin\n"
		"def HelloWorld():\n"
		"\tprint(\"Hello World\")\n"
		;
	SetupModule(script);
	std::string entryPoint = GetModuleEntryPoint();
	EXPECT_EQ(entryPoint, expectedResult);
}
TEST_F(FixturePythonAPI, TestModuleEntryPoint_MultipleFunctionsInModule)
{
	std::string expectedResult = "__main__";
	std::string script = "def HelloWorld():\n"
		"\tprint(\"Hello World\")\n"
		"def Kekse():\n"
		"\tprint(\"NomNom ... Nom\")\n"
		"def Truth():\n"
		"\tprint(\"42\")\n"
		;
	SetupModule(script);
	std::string entryPoint = GetModuleEntryPoint();
	EXPECT_EQ(entryPoint, expectedResult);
}

TEST_F(FixturePythonAPI, CreateParameterSet_String)
{
	const std::string expectedValue = "First";
	std::list<ot::Variable> parameter;
	parameter.emplace_back(ot::Variable(expectedValue.c_str()));
	parameter.emplace_back(ot::Variable(2));
	parameter.emplace_back(ot::Variable(3.));

	CPythonObjectNew pyParameter =CreateParameterSet(parameter); 
	PythonObjectBuilder pyObBuilder;
	std::string result = pyObBuilder.getStringValueFromTuple(pyParameter, 0, "First parameter");
	EXPECT_EQ(result, expectedValue);

}

TEST_F(FixturePythonAPI, CreateParameterSet_Int)
{
	const int32_t expectedValue = 2;
	std::list<ot::Variable> parameter;
	parameter.emplace_back(ot::Variable("First"));
	parameter.emplace_back(ot::Variable(expectedValue));
	parameter.emplace_back(ot::Variable(3.));

	CPythonObjectNew pyParameter = CreateParameterSet(parameter);
	PythonObjectBuilder pyObBuilder;
	int32_t result = pyObBuilder.getInt32ValueFromTuple(pyParameter, 1, "First parameter");
	EXPECT_EQ(result, expectedValue);

}

TEST_F(FixturePythonAPI, CreateParameterSet_Double)
{
	const double expectedValue = 3.;
	std::list<ot::Variable> parameter;
	parameter.emplace_back(ot::Variable("First"));
	parameter.emplace_back(ot::Variable(2));
	parameter.emplace_back(ot::Variable(expectedValue));

	CPythonObjectNew pyParameter = CreateParameterSet(parameter);
	PythonObjectBuilder pyObBuilder;
	double result = pyObBuilder.getDoubleValueFromTuple(pyParameter, 2, "First parameter");
	EXPECT_EQ(result, expectedValue);

}

TEST_F(FixturePythonAPI, ExecuteCommand)
{
	SetupModule("result = 6 * 7");
	PythonObjectBuilder builder;
	CPythonObjectBorrowed result = _wrapper.getGlobalVariable("result", _moduleName);
	EXPECT_EQ(builder.getInt32Value(result, "result"), 42);
}

TEST_F(FixturePythonAPI, PipelinePortsPreserveTypedDataAndMetadata)
{
	SetupModule(
		"import json\n"
		"import OpenTwin\n"
		"OpenTwin.SetPortData('Selection', '[42, 84]', 'EntityIDs')\n"
		"OpenTwin.SetPortMetaData('Selection', '{\"Origin\": \"Model\"}')\n"
		"data_type = OpenTwin.GetPortDataType('Selection')\n"
		"second_id = json.loads(OpenTwin.GetPortData('Selection'))[1]\n"
		"origin = json.loads(OpenTwin.GetPortMetaData('Selection'))['Origin']\n");

	PythonObjectBuilder builder;
	EXPECT_EQ(builder.getStringValue(_wrapper.getGlobalVariable("data_type", _moduleName), "data_type"), "EntityIDs");
	EXPECT_EQ(builder.getInt32Value(_wrapper.getGlobalVariable("second_id", _moduleName), "second_id"), 84);
	EXPECT_EQ(builder.getStringValue(_wrapper.getGlobalVariable("origin", _moduleName), "origin"), "Model");
}

TEST_F(FixturePythonAPI, PipelinePortsAcceptScalarJsonData)
{
	SetupModule(
		"import json\n"
		"import OpenTwin\n"
		"OpenTwin.SetPortData('DisplayValue', '329')\n"
		"OpenTwin.SetPortData('ScalarText', json.dumps('table cell'))\n"
		"OpenTwin.SetPortData('ScalarFlag', 'false')\n"
		"OpenTwin.SetPortData('ScalarNull', 'null')\n"
		"cell = json.loads(OpenTwin.GetPortData('DisplayValue'))\n"
		"text = json.loads(OpenTwin.GetPortData('ScalarText'))\n"
		"flag_is_false = int(json.loads(OpenTwin.GetPortData('ScalarFlag')) is False)\n"
		"null_is_none = int(json.loads(OpenTwin.GetPortData('ScalarNull')) is None)\n");

	PythonObjectBuilder builder;
	EXPECT_EQ(builder.getInt32Value(_wrapper.getGlobalVariable("cell", _moduleName), "cell"), 329);
	EXPECT_EQ(builder.getStringValue(_wrapper.getGlobalVariable("text", _moduleName), "text"), "table cell");
	EXPECT_EQ(builder.getInt32Value(_wrapper.getGlobalVariable("flag_is_false", _moduleName), "flag_is_false"), 1);
	EXPECT_EQ(builder.getInt32Value(_wrapper.getGlobalVariable("null_is_none", _moduleName), "null_is_none"), 1);
}

TEST_F(FixturePythonAPI, PipelinePortsRejectMalformedJsonWithoutOverwritingData)
{
	SetupModule(
		"import OpenTwin\n"
		"OpenTwin.SetPortData('InvalidJsonTest', '[42]')\n"
		"error = ''\n"
		"try:\n"
		"    OpenTwin.SetPortData('InvalidJsonTest', '329 trailing text')\n"
		"except RuntimeError as exc:\n"
		"    error = str(exc)\n"
		"data = OpenTwin.GetPortData('InvalidJsonTest')\n");

	PythonObjectBuilder builder;
	EXPECT_EQ(builder.getStringValue(_wrapper.getGlobalVariable("error", _moduleName), "error"), "Invalid JSON data on port InvalidJsonTest.");
	EXPECT_EQ(builder.getStringValue(_wrapper.getGlobalVariable("data", _moduleName), "data"), "[42]");
}
