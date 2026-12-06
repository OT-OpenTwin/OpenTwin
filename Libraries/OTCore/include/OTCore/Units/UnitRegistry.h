// @otlicense
// File: UnitRegistry.h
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
#include <optional>
#include <map>
#include <vector>

#include "OTCore/Units/Descriptors.h"
#include "OTCore/CoreAPIExport.h"

namespace ot
{
    class OT_CORE_API_EXPORT UnitRegistry
    {
    public:
        void addUnit(UnitDescriptor&& _unitDescriptor);
        void addPrefix(PrefixDescriptor&& _prefixDescriptor);
        std::optional<UnitDescriptor> findUnit(const std::string& _symbol) const;
        std::optional<PrefixDescriptor> findPrefix(const std::string& _symbol) const;
        const std::vector<PrefixDescriptor>& getPrefixes() const { return m_prefixes; }
        void addAlias(const std::string& alias, const std::string& canonicalSym);
    private:
        std::map<std::string, UnitDescriptor> m_unitsBySymbol;
        std::vector<PrefixDescriptor> m_prefixes;
    };
}

#ifdef _MSC_VER
#pragma warning(pop)
#endif
