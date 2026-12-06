// @otlicense
// File: ZoneTag.h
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

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4251)
#endif

#include <string>
#include <list>
#include <optional>
#include "OTCore/CoreAPIExport.h"

namespace ot
{
	enum class ZoneTag
	{
		RAW,
		REFINED,
		COMPLIANT
	};

	class OT_CORE_API_EXPORT ZoneTagConverter
	{
	public:
		std::string toString(const ZoneTag& _zoneIndicator) const;
		ZoneTag toZoneTag(const std::string& _zoneTagString) const;
		std::list<std::string> getAllZoneTagStrings() { return { m_tagStringRaw , m_tagStringRefined, m_tagStringCompliant}; }
		std::list<ZoneTag> getAllZoneTags() { return { ZoneTag::RAW, ZoneTag:: REFINED, ZoneTag::COMPLIANT}; }
		std::optional<ZoneTag> nextInLine(ZoneTag _targetZoneTag) 
		{ 
			if (_targetZoneTag == ZoneTag::RAW)
			{
				return ZoneTag::REFINED;
			}
			else if (_targetZoneTag == ZoneTag::REFINED)
			{
				return ZoneTag::COMPLIANT;
			}
			else
			{
				return std::nullopt;
			}
		}
	private:
		std::string m_tagStringRaw = "RAW";
		std::string m_tagStringRefined = "REFINED";
		std::string m_tagStringCompliant = "COMPLIANT";
	};
}

#ifdef _MSC_VER
#pragma warning(pop)
#endif
