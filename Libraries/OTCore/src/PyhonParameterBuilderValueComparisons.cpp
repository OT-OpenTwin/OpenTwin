// @otlicense
// File: PyhonParameterBuilderValueComparisons.cpp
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

#include "OTCore/Python/PyhonParameterBuilderValueComparisons.h"

PythonParameter PyhonParameterBuilderValueComparisons::create(const std::string& _entityName, const std::list<ot::ValueComparisonDescription>& _valueComp)
{
	PythonParameter param;
	param.setCallingEntity(_entityName);
	ot::JsonDocument parameterDoc;
	ot::JsonArray valueComparisons;
	for (const auto& valueComp : _valueComp)
	{
		ot::JsonObject entry;
		valueComp.addToJsonObject(entry, parameterDoc.GetAllocator());
		valueComparisons.PushBack(entry, parameterDoc.GetAllocator());
	}
	parameterDoc.AddMember("ValueComparisons", valueComparisons, parameterDoc.GetAllocator());
	param.setAdditionalParameter(std::move(parameterDoc));
	param.setPythonParameterType(getTypeName());
	return param;
}


std::list<ot::ValueComparisonDescription> PyhonParameterBuilderValueComparisons::extract(const PythonParameter& _parameter)
{
	assert(_parameter.getPythonParameterType() == getTypeName());
	std::list<ot::ValueComparisonDescription> valueComparisons;
	const ot::JsonDocument& parameterDoc = _parameter.getAdditionalParameter();
	if (parameterDoc.HasMember("ValueComparisons"))
	{
		ot::ConstJsonArray valueComparisonArray = ot::json::getArray(parameterDoc, "ValueComparisons");
		for (const auto& valueComparisonEntry : valueComparisonArray)
		{
			ot::ValueComparisonDescription valueComp;
			valueComp.setFromJsonObject(valueComparisonEntry.GetObject());
			valueComparisons.push_back(valueComp);
		}
	}
	return valueComparisons;
}
