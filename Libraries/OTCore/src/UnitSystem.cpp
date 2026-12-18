// @otlicense
// File: UnitSystem.cpp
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

#include "OTCore/Units/UnitSystem.h"

using namespace ot;
std::optional<ResolvedComponent> UnitSystem::resolve(const std::string& _symbol) const
        {
            // 1. Try full symbol as a registered unit first (e.g. "km" if registered)
            if (auto unit = m_registry.findUnit(_symbol))
            {
                return ResolvedComponent{ {"", "identity", 1.0}, *unit };
            }
            // 2. Greedy longest-prefix match
            for (const auto& pfx : m_registry.getPrefixes()) {
                if (_symbol.size() > pfx.m_symbol.size() &&
                    _symbol.substr(0, pfx.m_symbol.size()) == pfx.m_symbol)
                {
                    auto rest = _symbol.substr(pfx.m_symbol.size());
                    if (auto unit = m_registry.findUnit(rest))
                    {
                        return ResolvedComponent{ pfx, *unit };
                    }
                }
            }
            return std::nullopt;
        }