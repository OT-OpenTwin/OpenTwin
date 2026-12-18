// @otlicense
// File: ComplexNumberConversion.cpp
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

#include "OTCore/Math.h"
#include "OTCore/String.h"
#include "OTCore/Units/SIUnits.h"
#include "OTCore/ComplexNumbers/ComplexNumberConversion.h"

std::complex<double> ot::ComplexNumberConversion::polarToCartesian(const ComplexNumberDefinition& _complexNumberDefinition)
{
	assert(!_complexNumberDefinition.m_angleUnit.empty());

	double angle = 0;
	if(_complexNumberDefinition.m_angleUnit == ot::SIUnits::getAngleUnitDegrees())
	{
		angle = Math::degToRad(_complexNumberDefinition.m_secondValue);
	}
	else
	{
		angle = _complexNumberDefinition.m_secondValue;
	}

	std::complex<double> transformed =	polarToCartesian(_complexNumberDefinition.m_firstValue, angle);
	return transformed;
}

std::complex<double> ot::ComplexNumberConversion::polarToCartesian(double _magnitude, double _angle)
{
	double realPart = _magnitude * cos(_angle);
	double imagPart = _magnitude * sin(_angle);
	return {realPart, imagPart};
}

ot::ComplexNumberDefinition ot::ComplexNumberConversion::cartesianToPolar(std::complex<double> _complexNb)
{
	ComplexNumberDefinition complexNumber;
	complexNumber.m_firstValue = std::abs(_complexNb);
	complexNumber.m_secondValue = std::arg(_complexNb);
	complexNumber.m_format = ComplexNumberFormat::Polar;
	return complexNumber;
}

std::complex<double> ot::ComplexNumberConversion::fromString(const std::string& _complexString, const ot::ComplexNumberFormat& _format, const std::string& _angleUnit)
{
	std::list<std::string> components = ot::String::split(_complexString, ',');
	std::complex<double> value;
	if (components.size() != 2)
	{
		throw std::invalid_argument("Complex number value expected in the format '<first value>,<second value>'.");
	}
	try
	{
		ComplexNumberDefinition complexNumberDefinition;
		complexNumberDefinition.m_format = _format;
		complexNumberDefinition.m_firstValue = std::stod(components.front());
		complexNumberDefinition.m_secondValue = std::stod(components.back());
		complexNumberDefinition.m_angleUnit = _angleUnit;
		
		if(_format == ot::ComplexNumberFormat::Polar)
		{
			value = polarToCartesian(complexNumberDefinition);
			
		}
		else
		{
			value = std::complex<double>(complexNumberDefinition.m_firstValue, complexNumberDefinition.m_secondValue);
		}
		return value;
	}
	catch (const std::exception& e)
	{
		throw std::invalid_argument("Complex number value expected in the format '<first value>,<second value>'. " + std::string(e.what()));
	}
}
