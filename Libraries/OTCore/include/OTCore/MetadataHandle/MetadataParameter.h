// @otlicense
// File: MetadataParameter.h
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

// OpenTwin header
#include "OTCore/CoreTypes.h"
#include "OTCore/Serializable.h"
#include "OTCore/Variable/Variable.h"
#include "OTCore/Variable/VariableToJSONConverter.h"
#include "OTCore/Variable/JSONToVariableConverter.h"
#include "OTCore/CoreAPIExport.h"
#include "OTCore/TypeNames.h"

// std header
#include <map>
#include <list>
#include <memory>
#include <string>

class OT_CORE_API_EXPORT MetadataParameter : public ot::Serializable
{
public:
	MetadataParameter() = default;
	MetadataParameter(const MetadataParameter& _other);
	MetadataParameter(MetadataParameter&& _other) noexcept;
	MetadataParameter& operator=(const MetadataParameter& _other);
	MetadataParameter& operator=(MetadataParameter&& _other);
	void swap(MetadataParameter& _origin, MetadataParameter& _target) noexcept;
	void copyWithoutValues(const MetadataParameter& _other);
	//Unique name
	std::string parameterName = "";

	//In case that the unique name is already taken, the name is extended with a number. The original name is kept in parameterLabel.
	std::string parameterLabel = "";
	
	/****************** Are set by the campaign handling class *********************/
	ot::UID parameterUID = 0;
	/******************************************************************************/
	
	std::string unit;
	std::string typeName;
	
	std::list<ot::Variable> values;
	ot::JsonDocument metaData;

	bool operator==(const MetadataParameter& other) const
	{
		const bool equal = ot::TypeNames::areCompatible(this->typeName, other.typeName) &&
			this->unit == other.unit &&
			this->parameterName == other.parameterName;
		return equal;
	}

	bool operator!=(const MetadataParameter& other) const
	{
		return !(*this == other);
	}

	virtual void addToJsonObject(ot::JsonValue& _object, ot::JsonAllocator& _allocator) const override;

	virtual void setFromJsonObject(const ot::ConstJsonObject& _object) override;


	size_t getMemSize();

private:
};
