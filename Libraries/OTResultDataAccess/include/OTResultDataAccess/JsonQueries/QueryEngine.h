// @otlicense
// File: QueryEngine.h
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

#include "OTCore/QueryDescription/ValueComparisonDescription.h"
#include "OTCore/JSON/JSON.h"
#include <vector>
#include <string>
#include "OTCore/Variable/Variable.h"

class QueryEngine
{
public:
	bool matches(const ot::ValueComparisonDescription& _comparisionDef, const ot::JsonValue& _givenValue);
private:
	bool compareSingleValue(const ot::ValueComparisonDescription& _comparisionDef, const ot::JsonValue& _value);
	struct RangeDefinition
	{
		std::string lowerBound;
		std::string upperBound;
		bool lowerInclusive;
		bool upperInclusive;
	};
	RangeDefinition parseRange(const std::string& _value);
	std::string getJsonValueTypeName(const ot::JsonValue& _value);
	std::vector<std::string> splitCommaSeparated(const std::string& _value);

	bool isInsideRange(
		const ot::Variable& _value,
		const ot::Variable& _lowerBound,
		const ot::Variable& _upperBound,
		bool _lowerInclusive,
		bool _upperInclusive);
	
};
