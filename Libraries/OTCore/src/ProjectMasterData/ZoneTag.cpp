// @otlicense
// File: ZoneTag.cpp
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

#include "OTCore/ProductMasterData/ZoneTag.h"
#include "OTSystem/Exception.h"

std::string ot::ZoneTagConverter::toString(const ZoneTag& _zoneIndicator) const
{
    if(_zoneIndicator == ZoneTag::RAW)
    {
        return m_tagStringRaw;
    }
    else if(_zoneIndicator == ZoneTag::REFINED)
    {
        return m_tagStringRefined;
    }
    else if(_zoneIndicator == ZoneTag::COMPLIANT)
    {
        return m_tagStringCompliant;
	}

    throw ot::Exception::InvalidArgument("Unknown ZoneTag value.");
}

ot::ZoneTag ot::ZoneTagConverter::toZoneTag(const std::string& _zoneTagString) const
{
    if(_zoneTagString == m_tagStringRaw)
    {
        return ZoneTag::RAW;
    }
    else if(_zoneTagString == m_tagStringRefined)
    {
        return ZoneTag::REFINED;
    }
    else if(_zoneTagString == m_tagStringCompliant)
    {
        return ZoneTag::COMPLIANT;
	}

    throw ot::Exception::InvalidArgument("Unknown ZoneTag String: " + _zoneTagString);
}
