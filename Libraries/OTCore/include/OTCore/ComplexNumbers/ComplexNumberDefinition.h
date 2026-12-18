// @otlicense
// File: ComplexNumberDefinition.h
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
#include "OTCore/CoreAPIExport.h"
#include "OTCore/ComplexNumbers/ComplexNumberFormat.h"
#pragma warning(disable:4251)

namespace ot
{
	struct OT_CORE_API_EXPORT ComplexNumberDefinition
	{
		double m_firstValue; //Real part if Cartesian, magnitude if Polar.
		double m_secondValue; //Imaginary part if Cartesian, angle if Polar. 
		ot::ComplexNumberFormat m_format;
		std::string m_angleUnit; // Only relevant if the format is Polar. Should be taken out of the SIUnits::Derived namespace.
	};
}


