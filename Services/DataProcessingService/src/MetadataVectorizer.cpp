// @otlicense
// File: MetadataVectorizer.cpp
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

#include "MetadataVectorizer.h"
#include "OTCore/String.h"

const std::string MetadataVectorizer::m_separator = "~";

void MetadataVectorizer::vectorize(const ot::JsonValue& _value, std::list<std::string>& _allEntries, const std::string& _nameBase)
{
	if (_value.IsObject())
	{
		std::string separator = _nameBase.empty() ? "" : m_separator;
		for (auto& element : _value.GetObject())
		{
			std::string name = _nameBase + separator + element.name.GetString();
            ot::String::removeControlCharacters(name);
			_allEntries.push_back(name);
			if (element.value.IsObject())
			{
				vectorize(element.value, _allEntries, name);
			}
		}
	}
}

const ot::JsonValue& MetadataVectorizer::getValue(const ot::JsonDocument& _structure, const std::string& _fieldName)
{
    std::list<std::string> entries = ot::String::split(_fieldName, m_separator);

    const ot::JsonValue* cur = &_structure;
    for (const std::string& entry : entries)
    {
        if (!cur->IsObject()) 
        {
            throw std::exception("Failed to access selected metadata.");
        }

        auto obj = cur->GetObject();
        if (!ot::json::exists(obj, entry)) 
        {
            throw std::exception("Failed to find selected metadata.");
        }

        const ot::JsonValue& value = obj[entry.c_str()];

        if (entry == entries.back()) {
            return value;
        }

        cur = &value;                                       
    }

    throw std::exception("Failed to access selected metadata.");
}

