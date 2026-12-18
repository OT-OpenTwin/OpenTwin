// @otlicense
// File: QueryDescription.cpp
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

#include "OTCore//QueryDescription/QueryDescription.h"

ot::QueryDescription::QueryDescription(const ot::ValueComparisonDescription& _comparisonDescription, const QueryTargetDescription& _queryComparison)
	: m_comparisonDescription(_comparisonDescription), m_queryTargetDescription(_queryComparison)
{}

void ot::QueryDescription::setQueryTargetDescription(const QueryTargetDescription& _queryTargetDescription)
{
	m_queryTargetDescription = _queryTargetDescription;
}

void ot::QueryDescription::setComparisonDescription(const ot::ValueComparisonDescription& _valueComparison)
{
	m_comparisonDescription = _valueComparison;
}

const ot::QueryTargetDescription& ot::QueryDescription::getQueryTargetDescription() const
{
	return m_queryTargetDescription;
}

const ot::ValueComparisonDescription& ot::QueryDescription::getValueComparisonDescription() const
{
	return m_comparisonDescription;
}

void ot::QueryDescription::addToJsonObject(JsonValue& _jsonObject, JsonAllocator& _allocator) const
{
	ot::JsonObject comparisonDesc;
	m_comparisonDescription.addToJsonObject(comparisonDesc, _allocator);
	_jsonObject.AddMember("comparison", comparisonDesc,_allocator);

	ot::JsonObject targetDescription;
	m_queryTargetDescription.addToJsonObject(targetDescription, _allocator);
	_jsonObject.AddMember("targetDesc", targetDescription, _allocator);
}

void ot::QueryDescription::setFromJsonObject(const ConstJsonObject& _jsonObject)
{
	ot::ConstJsonObject compObj = ot::json::getObject(_jsonObject, "comparison");
	m_comparisonDescription.setFromJsonObject(compObj);

	ot::ConstJsonObject targetObj = ot::json::getObject(_jsonObject, "targetDesc");
	m_queryTargetDescription.setFromJsonObject(targetObj);
}
