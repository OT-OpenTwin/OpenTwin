// @otlicense
// File: UnitRegistry.cpp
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

#include "OTCore/Units/UnitRegistry.h"
#include <cassert>
#include <algorithm>
using namespace ot;


void UnitRegistry::addUnit(UnitDescriptor&& _ud)
{
    assert(!_ud.m_symbol.empty());
    m_unitsBySymbol[_ud.m_symbol] = std::move(_ud);
}

void ot::UnitRegistry::addPrefix(PrefixDescriptor&& _pd) 
{
    assert(!_pd.m_symbol.empty());
    m_prefixes.push_back(std::move(_pd));
    // keep sorted longest-first for greedy prefix matching
    std::sort(m_prefixes.begin(), m_prefixes.end(),
        [](const PrefixDescriptor& _a, const PrefixDescriptor& _b) {
            return _a.m_symbol.size() > _b.m_symbol.size();
        });
}

std::optional<UnitDescriptor> ot::UnitRegistry::findUnit(const std::string& _symbol) const
{
    auto unitBySymbol = m_unitsBySymbol.find(_symbol);
    if (unitBySymbol == m_unitsBySymbol.end())
    {
        return std::nullopt;
    }
    else
    {
        return unitBySymbol->second;
    }
}

std::optional<PrefixDescriptor> ot::UnitRegistry::findPrefix(const std::string& _symbol) const
{
    for (const auto& prefix : m_prefixes)
    {
        if (prefix.m_symbol == _symbol)
        {
            return prefix;
        }
    }
    return std::nullopt;
}

void ot::UnitRegistry::addAlias(const std::string& _alias, const std::string& _canonicalSym)
{
    auto it = m_unitsBySymbol.find(_canonicalSym);
    assert(it != m_unitsBySymbol.end());
    
    UnitDescriptor aliased = it->second;
    aliased.m_symbol = _alias;  // keep everything else identical
    m_unitsBySymbol[_alias] = aliased;
}
