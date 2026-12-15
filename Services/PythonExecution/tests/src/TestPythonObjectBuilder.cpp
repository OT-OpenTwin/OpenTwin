// @otlicense
// File: TestPythonObjectBuilder.cpp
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

#include <gtest/gtest.h>
#include <limits>
#include <optional>
#include <memory>

#include "PythonObjectBuilder.h"
#include "FixturePythonObjectBuilder.h"
#include "OTCore/DataStruct/GenericDataStructVector.h"
#include "OTCore/DataStruct/GenericDataStructMatrix.h"

TEST_F(FixturePythonObjectBuilder, FloatToVariable)
{
	constexpr float expectedValue = std::numeric_limits<float>::max();
	PythonObjectBuilder builder;
	CPythonObjectNew doubleValue = builder.setDouble(expectedValue); 
	std::optional<ot::Variable> value = 	builder.getVariable(doubleValue);
	//PythonObjects do not differ between float and double. Its all double
	EXPECT_TRUE(value.value().isDouble());
}

TEST_F(FixturePythonObjectBuilder, DoubleToVariable)
{
	constexpr double expectedValue = std::numeric_limits<double>::max();
	PythonObjectBuilder builder;
	CPythonObjectNew doubleValue = builder.setDouble(expectedValue);
	std::optional<ot::Variable> value = builder.getVariable(doubleValue);
	double clearValue = value.value().getDouble();
	EXPECT_EQ(expectedValue, clearValue);
}

TEST_F(FixturePythonObjectBuilder, Int32ToVariable)
{
	constexpr int32_t expectedValue = std::numeric_limits<int32_t>::max();
	PythonObjectBuilder builder;
	CPythonObjectNew pValue = builder.setInt32(expectedValue);
	std::optional<ot::Variable> vValue = builder.getVariable(pValue);
	//difference between int32 and int64 cannot be detected in a pythonobject. Thus int32 is stored as a int64.
	EXPECT_TRUE(vValue.value().isInt64());
}

TEST_F(FixturePythonObjectBuilder, Int64ToVariable)
{
	constexpr int64_t expectedValue = std::numeric_limits<int64_t>::max();
	PythonObjectBuilder builder;
	CPythonObjectNew pValue = builder.setInt64(expectedValue);
	std::optional<ot::Variable> vValue = builder.getVariable(pValue);
	int64_t value = vValue.value().getInt64();
	EXPECT_EQ(expectedValue, value);
}

TEST_F(FixturePythonObjectBuilder, StringToVariable)
{
	std::string expectedValue = "Blub";
	PythonObjectBuilder builder;
	CPythonObjectNew pValue =  builder.setString(expectedValue);
	std::optional<ot::Variable> vValue = builder.getVariable(pValue);
	std::string value =std::string(vValue.value().getConstCharPtr());
	EXPECT_EQ(expectedValue, value);
}

TEST_F(FixturePythonObjectBuilder, TupleCreation)
{
	PythonObjectBuilder builder;
	builder.StartTupleAssemply(4);
	auto val1 = builder.setInt32(1);
	builder << &val1;
	auto val2 = builder.setString("Temp");
	builder << &val2;
	auto val3 = builder.setBool(true);
	builder << &val3;
	auto val4 = builder.setDouble(3.);
	builder << &val4;

	CPythonObjectNew result(builder.getAssembledTuple());
	EXPECT_TRUE(PyTuple_Check(result));
	EXPECT_TRUE(result != nullptr);
	EXPECT_EQ(PyTuple_Size(result), 4);
}

TEST_F(FixturePythonObjectBuilder, Variable)
{
	ot::Variable expected(3.134);

	PythonObjectBuilder builder;
	auto pValue = builder.setVariable(expected);
	auto actual = builder.getVariable(pValue);
	
	ASSERT_EQ(actual, expected);
}

TEST_F(FixturePythonObjectBuilder, VariableList)
{
	std::list<ot::Variable> expected{ ot::Variable(3.134), ot::Variable(5.1), ot::Variable(13.) };


	PythonObjectBuilder builder;
	auto pValue = builder.setVariableList(expected);

	auto actual = builder.getVariableList(pValue);
	ASSERT_EQ(actual.size(), expected.size());
	auto actualVal = actual.begin();
	for (const auto& extectedVal : expected)
	{
		EXPECT_EQ(*actualVal, extectedVal);
		actualVal++;
	}
}
