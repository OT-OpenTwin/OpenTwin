// @otlicense
// File: TupleDescription.cpp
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

#include "OTCore/Tuple/TupleDescription.h"
#include "OTCore/String.h"
#include <algorithm>

std::vector<std::string> ot::TupleDescription::getTupleElementNames(const std::string& _formatName) const
{
	return m_tupleElementNamesByFormatName.find(_formatName) != m_tupleElementNamesByFormatName.end() ? m_tupleElementNamesByFormatName.at(_formatName) : std::vector<std::string>();
}

std::vector<std::string> ot::TupleDescription::getAllTupleElementNames() const
{
	std::list<std::string> allNames;
	for (const auto& elementNamesByFromatName : m_tupleElementNamesByFormatName)
	{
		allNames.insert(allNames.begin(), elementNamesByFromatName.second.begin(), elementNamesByFromatName.second.end());
	}
	return {allNames.begin(),allNames.end()};
}

std::vector<std::string> ot::TupleDescription::getUnitCombinations(const std::string& _formatName) const
{
	return m_unitCombinationsByFormatName.find(_formatName) != m_unitCombinationsByFormatName.end() ? m_unitCombinationsByFormatName.at(_formatName) : std::vector<std::string>();
}

std::string ot::TupleDescription::createCombinedUnitsString(const std::vector<std::string>& _units)
{
	std::string combinedUnitsString;
	for(const std::string& unit : _units)
	{
		if(unit.empty())
		{
			combinedUnitsString += "\"\"";
		}
		else
		{
			combinedUnitsString += unit;
		}
		combinedUnitsString += ",";
	}
	if(!combinedUnitsString.empty())
	{
		combinedUnitsString.pop_back(); // Remove the trailing comma.
	}
	return combinedUnitsString;
}

std::vector<std::string> ot::TupleDescription::separateCombinedUnitString(const std::string& _combinedUnitString)
{
	std::list<std::string> units =	ot::String::split(_combinedUnitString, ",");
	
	std::replace(units.begin(), units.end(), std::string("\"\""), std::string(""));
	return std::vector<std::string>{units.begin(), units.end()};
}

