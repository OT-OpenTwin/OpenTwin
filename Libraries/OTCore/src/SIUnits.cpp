// @otlicense
// File: SIUnits.cpp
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

#include "OTCore/Units/SIUnits.h"

using namespace ot;

constexpr double pi = 3.14159265358979323846;

SIUnits& SIUnits::instance()
{
	static SIUnits INSTANCE;
	return INSTANCE;
}


SIUnits::SIUnits()
{
	//Base units
    for (auto& [sym, name, fac] : std::initializer_list<std::tuple<const char*, const char*, double>>{
        {"Y",  "yotta", 1e24},
        {"Z",  "zetta", 1e21},
        {"E",  "exa",   1e18},
        {"P",  "peta",  1e15},
        {"T",  "tera",  1e12},
        {"G",  "giga",  1e9 },
        {"M",  "mega",  1e6 },
        {"k",  "kilo",  1e3 },
        {"h",  "hecto", 1e2 },
        {"da", "deca",  1e1 },
        {"d",  "deci",  1e-1},
        {"c",  "centi", 1e-2},
        {"m",  "milli", 1e-3},
        {"u",  "micro", 1e-6},
        {"n",  "nano",  1e-9},
        {"p",  "pico",  1e-12},
        {"f",  "femto", 1e-15},
        {"a",  "atto",  1e-18},
        {"z",  "zepto", 1e-21},
        {"y",  "yocto", 1e-24},
        })
    {
        m_registry.addPrefix({ sym, name, fac });
    }

    auto helper = [](std::string _sym, std::string _name, std::string _set, Dimension _dim, double _scale = 1., double _offset = 0., UnitKind _unitKind = UnitKind::Linear) {
            return UnitDescriptor{ _sym, _name, _set, _dim, _scale, _offset,_unitKind };
        };

    // --- SI Base Units ---
    m_registry.addUnit(helper("m", "meter", "SI", LEN));
    m_registry.addUnit(helper("g", "gram", "SI", MASS, 1e-3));  // base is kg
    m_registry.addUnit(helper("s", "second", "SI", TIME));
    m_registry.addUnit(helper("A", "ampere", "SI", CURR));
    m_registry.addUnit(helper("K", "kelvin", "SI", TEMP));
    m_registry.addUnit(helper("mol", "mole", "SI", AMOUNT));
    m_registry.addUnit(helper("cd", "candela", "SI", LUM));

    m_registry.addAlias("degK", "K");

    // --- SI Derived Units ---
    m_registry.addUnit(helper("N", "newton", "SI", FORCE));
    m_registry.addUnit(helper("J", "joule", "SI", ENERGY));
    m_registry.addUnit(helper("W", "watt", "SI", POWER));
    m_registry.addUnit(helper("Pa", "pascal", "SI", PRESS));
    m_registry.addUnit(helper("Hz", "hertz", "SI", { 0,0,-1,0,0,0,0 }));
    m_registry.addUnit(helper("V", "volt", "SI", { 1,2,-3,-1,0,0,0 }));
    m_registry.addUnit(helper("C", "coulomb", "SI", { 0,0,1,1,0,0,0 }));
    m_registry.addUnit(helper("F", "farad", "SI", { -1,-2,4,2,0,0,0 }));
    m_registry.addUnit(helper("Ohm", "ohm", "SI", { 1,2,-3,-2,0,0,0 }));
    m_registry.addUnit(helper("T", "tesla", "SI", { 1,0,-2,-1,0,0,0 }));
    m_registry.addUnit(helper("lm", "lumen", "SI", LUM));
    m_registry.addUnit(helper("lx", "lux", "SI", { 0,-2,0,0,0,0,1 }));

    // --- Affine Temperature (SI-adjacent) ---
    m_registry.addUnit(helper("degC", "celsius", "SI", TEMP, 1.0, 273.15));
    m_registry.addAlias("Cel", "degC");

    // dB for amplitude ratios (S-parameters, voltage, field quantities)
    m_registry.addUnit(helper( "dB",  "decibel", "SI", Dimension{}, 1.0, 0.0, UnitKind::LogAmplitude ));

    // dBm: dB relative to 1 mW - power, so 10*log10
    m_registry.addUnit(helper( "dBm", "decibel-milliwatt", "SI", Dimension{}, 1.0, 0.0, UnitKind::LogPower ));

    // --- Angle units ---
    // SI base: radian (rad = 1 m/m, but tracked via pseudo-dimension)
    m_registry.addUnit(helper( getAngleUnitRad(), "radian", "SI", ANGLE, 1.0));
    m_registry.addUnit(helper(getAngleUnitDegrees(), "degree", "SI", ANGLE, pi / 180.0));
    m_registry.addUnit(helper( "grad", "gradian",     "SI",       ANGLE, pi / 200.0 ));
    m_registry.addUnit(helper( "rev",  "revolution",  "SI",       ANGLE, 2.0 * pi));
    m_registry.addUnit(helper( "arcmin","arcminute",  "SI",       ANGLE, pi / 10800.0 ));
    m_registry.addUnit(helper( "arcsec","arcsecond",  "SI",       ANGLE, pi / 648000.0 ));

    m_registry.addAlias("degree", "deg");
    m_registry.addAlias("Deg", "deg");
    m_registry.addAlias("degrees", "deg");
    m_registry.addAlias("radian", "rad");
    m_registry.addAlias("radians", "rad");
    m_registry.addAlias("gon", "grad");    

}

