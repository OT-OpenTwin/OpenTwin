// @otlicense
// File: Descriptors.h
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

#include <string>
#include "OTCore/Units/Dimension.h"
#include "UnitKind.h"
namespace ot
{
    struct UnitDescriptor
    {
        std::string m_symbol;
        std::string m_name;           // human-readable, e.g. "kilometer"
        std::string m_unitSet;        // "SI", "imperial", "CGS", ...
        Dimension   m_dimension;
        double      toSIScale = 1.0; // value * toSIScale + toSIOffset = SI value
        double      toSIOffset = 0.0; // non-zero only for affine units (degC, degF)
        UnitKind m_unitKind = UnitKind::Linear;
        
        bool        isAffine() const { return toSIOffset != 0.0; } // Affine units Affine units are measurement units that require both a scaling factor(multiplication) and an offset(addition) to convert to a base unit, unlike linear units which only require scaling.Common examples are temperature scales like Celsius and Fahrenheit
        bool isLog() const { return m_unitKind == UnitKind::LogPower || m_unitKind == UnitKind::LogAmplitude; }
        double getLogMultiplier() const { return (m_unitKind == UnitKind::LogAmplitude) ? 20. : 10.; }
    };  

    struct PrefixDescriptor
    {
        std::string m_symbol;
        std::string m_name;
        double m_factor; 
    };
}
