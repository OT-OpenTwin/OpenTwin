// @otlicense
// File: PyhonParameterBuilderGeneric.cpp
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

#include "OTCore/Python/PyhonParameterBuilderGeneric.h"
#include "OTCore/Variable/VariableToJSONConverter.h"
#include "OTCore/Variable/JSONToVariableConverter.h"
PythonParameter PyhonParameterBuilderGeneric::create(const std::string& _entityName, const std::map<std::string, std::list<ot::Variable>>& _parameter)
{
	ot::VariableToJSONConverter converter;
	ot::JsonDocument parameterDocument;
	for (const auto& singleParam : _parameter)
	{
		ot::JsonValue entry;
		if (singleParam.second.size() == 1)
		{
			entry = converter(singleParam.second.front(), parameterDocument.GetAllocator());
		}
		else
		{
			entry = converter(singleParam.second, parameterDocument.GetAllocator());

		}
		parameterDocument.AddMember(ot::JsonString(singleParam.first,parameterDocument.GetAllocator()), entry, parameterDocument.GetAllocator());
	}
	PythonParameter pythonParameter;
	pythonParameter.setCallingEntity(_entityName);
	pythonParameter.setAdditionalParameter(std::move(parameterDocument));
	pythonParameter.setPythonParameterType(getTypeName());
	return pythonParameter;
}


std::map < std::string, std::list<ot::Variable>> PyhonParameterBuilderGeneric::extract(const PythonParameter& _parameter)
{
	assert(_parameter.getPythonParameterType() == getTypeName());
	std::map < std::string, std::list<ot::Variable>> parameter;
	const ot::JsonDocument& parameterDoc = _parameter.getAdditionalParameter();
	ot::JSONToVariableConverter converter;
	for (auto& member : parameterDoc.GetObject())
	{
		std::string key = member.name.GetString();
		std::list<ot::Variable> entries;
		if (member.value.IsArray())
		{
			ot::ConstJsonArray arr = member.value.GetArray();
			entries =converter(arr);
		}
		else
		{
			entries.push_back(converter(member.value));
		}
		
		parameter.insert(std::pair<std::string, std::list<ot::Variable>>(key, entries));
	}
	return parameter;
}
