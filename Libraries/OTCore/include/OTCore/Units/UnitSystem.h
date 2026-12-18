// @otlicense
// File: UnitSystem.h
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

#include "OTCore/Units/UnitRegistry.h"
#include <optional>
#include <string>
#include "OTCore/Units/ResolvedComponent.h"
#include "OTCore/CoreAPIExport.h"
#pragma warning(disable:4251)


namespace ot
{
	class OT_CORE_API_EXPORT UnitSystem
	{
	public:
		virtual std::string getSystemName() { return ""; }
        virtual std::optional<ResolvedComponent> resolve(const std::string& _symbol) const;

        // Dimension shorthands for the base quantities
        static constexpr Dimension DIMLESS{};
        static constexpr Dimension LEN{ 0,1,0,0,0,0,0,0 };
        static constexpr Dimension MASS{ 1,0,0,0,0,0,0,0 };
        static constexpr Dimension TIME{ 0,0,1,0,0,0,0,0 };
        static constexpr Dimension CURR{ 0,0,0,1,0,0,0,0 };
        static constexpr Dimension TEMP{ 0,0,0,0,1,0,0,0 };
        static constexpr Dimension AMOUNT{ 0,0,0,0,0,1,0,0 };
        static constexpr Dimension LUM{ 0,0,0,0,0,0,1,0 };

        // Dimension shorthands for derived quantities
        static constexpr Dimension FORCE = { 1,1,-2,0,0,0,0,0 };
        static constexpr Dimension ENERGY = { 1,2,-2,0,0,0,0,0 };
        static constexpr Dimension POWER = { 1,2,-3,0,0,0,0,0 };
        static constexpr Dimension PRESS = { 1,-1,-2,0,0,0,0,0 };
        static constexpr Dimension IRRAD = { 1,0,-3,0,0,0,0,0 }; // W/m^2 = kg/s^3
        static constexpr Dimension ANGLE{ 0,0,0,0,0,0,0, 1 };

	protected:
		UnitRegistry m_registry;
	};

}
