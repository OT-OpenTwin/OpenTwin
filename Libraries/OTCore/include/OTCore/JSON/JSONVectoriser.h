// @otlicense
// File: JSONVectoriser.h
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
#include "OTCore/JSON/JSON.h"
#include "OTCore/CoreAPIExport.h"

// std header
#include <list>
#include <string>
#include <optional>
#include <functional>


namespace ot {

	class OT_CORE_API_EXPORT JSONVectoriser
	{
	public:
		enum VectorisationFlag
		{
			NoFlags       = 0 << 0,
			AddLeavesOnly = 1 << 0,
			TopLevelOnly  = 1 << 1,

			Default = NoFlags
		};
		typedef Flags<VectorisationFlag> VectorisationFlags;

		static void vectorise(const JsonValue& _value, std::list<std::string>& _allEntries, const std::string& _nameBase, const VectorisationFlags& _flags = VectorisationFlag::Default);
		static std::optional<std::reference_wrapper<const JsonValue>>getValue(const JsonDocument& _structure, const std::string& _fieldName);

	private:
		static const std::string m_separator;
	};

}

OT_ADD_FLAG_FUNCTIONS(ot::JSONVectoriser::VectorisationFlag, ot::JSONVectoriser::VectorisationFlags)