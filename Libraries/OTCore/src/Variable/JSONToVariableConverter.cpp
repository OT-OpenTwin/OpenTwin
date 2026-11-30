// @otlicense
// File: JSONToVariableConverter.cpp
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

#include "OTCore/Variable/JSONToVariableConverter.h"
#include "OTCore/ComplexNumbers/SerialisationKeys.h"
#include "OTCore/Tuple/TupleDescriptionComplex.h"
#include "OTSystem/Exception.h"


ot::Variable ot::JSONToVariableConverter::operator()(const JsonValue& value)
{
	if (value.IsString())
	{
		return ot::Variable(value.GetString());
	}
	else if (value.IsInt())
	{
		return ot::Variable(value.GetInt());
	}
	else if (value.IsInt64())
	{
		return ot::Variable(value.GetInt64());
	}
	else if (value.IsFloat())
	{
		return ot::Variable(value.GetFloat());
	}
	else if (value.IsDouble())
	{
		return ot::Variable(value.GetDouble());
	}
	else if (value.IsBool())
	{
		return ot::Variable(value.GetBool());
	}
	else if (value.IsObject())
	{
		if (!json::exists(value, ot::ComplexNumbers::SerialisationKeys::g_real) || !json::exists(value, ot::ComplexNumbers::SerialisationKeys::g_imag))
		{
			throw ot::GeneralException("Not supported type for rapidjson::Value to variable_t conversion. Object does not contain the required members for complex number conversion.");
		}
		const double realPart = ot::json::getDouble(value, ot::ComplexNumbers::SerialisationKeys::g_real);
		const double imagPart = ot::json::getDouble(value, ot::ComplexNumbers::SerialisationKeys::g_imag);

		return ot::Variable(std::complex<double>(realPart,imagPart));
	}
	else if (value.IsArray())
	{
		double realPart = 0.0;
		double imagPart = 0.0;
		if (value.Size() != 2)
		{
			throw ot::GeneralException("Not supported type for rapidjson::Value to variable_t conversion. Array does not have the required size for complex number conversion.");
		}
		if (ot::json::isDouble(value.GetArray(), 0))
		{
			realPart = ot::json::getDouble(value.GetArray(), 0);
			imagPart = ot::json::getDouble(value.GetArray(), 1);
		}
		else if (ot::json::isInt(value.GetArray(), 0))
		{
			realPart = static_cast<double>(ot::json::getInt(value.GetArray(), 0));
			imagPart = static_cast<double>(ot::json::getInt(value.GetArray(), 1));
		}
		else if(ot::json::isFloat(value.GetArray(), 0))
		{
			realPart = static_cast<double>(ot::json::getFloat(value.GetArray(), 0));
			imagPart = static_cast<double>(ot::json::getFloat(value.GetArray(), 1));
		}
		else if (ot::json::isInt64(value.GetArray(), 0))
		{
			realPart = static_cast<double>(ot::json::getInt64(value.GetArray(), 0));
			imagPart = static_cast<double>(ot::json::getInt64(value.GetArray(), 1));
		}
		else
		{
			// Not supported
			assert(false);
            throw ot::GeneralException("Not supported array element type");
		}
		return ot::Variable(std::complex<double>(realPart, imagPart));
	}
	else if (value.IsNull())
	{
		return ot::Variable();
	}
	else
	{
		throw ot::GeneralException("Not supported type for rapidjson::Value to variable_t conversion.");
	}
}

ot::Variable ot::JSONToVariableConverter::operator()(const JsonValue& value, const std::string _type)
{
	
	if (_type == ot::TypeNames::getStringTypeName())
	{
		if (value.IsString())
		{
			return ot::Variable(value.GetString());
		}
		else
		{ 
			throw ot::GeneralException("Cast to variant not possible due to type mismatch");
		}
	}
	else if (_type == ot::TypeNames::getInt32TypeName())
	{
		if (value.IsInt64() || value.IsInt())
		{
			return ot::Variable(value.GetInt());
		}
		else if (value.IsNull())
		{
			return ot::Variable();
		}
		else
		{
			throw ot::GeneralException("Cast to variant not possible due to type mismatch");
		}
	}
	else if (_type == ot::TypeNames::getInt64TypeName())
	{
		if (value.IsInt64() || value.IsInt())
		{
			return ot::Variable(value.GetInt64());
		}
		else if (value.IsNull())
		{
			return ot::Variable();
		}
		else
		{
			throw ot::GeneralException("Cast to variant not possible due to type mismatch");
		}
	}
	else if (_type == ot::TypeNames::getFloatTypeName())
	{
		if (value.IsNumber())
		{
			return ot::Variable(value.GetFloat());
		}
		else if (value.IsNull())
		{
			return ot::Variable();
		}
		else
		{
			throw ot::GeneralException("Cast to variant not possible due to type mismatch");
		}
	}
	else if (_type == ot::TypeNames::getDoubleTypeName())
	{
		if (value.IsNumber())
		{
			return ot::Variable(value.GetDouble());
		}
		else if (value.IsNull())
		{
			return ot::Variable();
		}
		else
		{
			throw ot::GeneralException("Cast to variant not possible due to type mismatch");
		}
	}
	else if (_type == ot::TypeNames::getBoolTypeName())
	{
		return ot::Variable(value.GetBool());
	}
	else
	{
		assert(false);
		throw ot::GeneralException("Cast to variant not possible due to unknown type name");
	}
}


ot::Variable ot::JSONToVariableConverter::operator() (const ot::JsonValue& value, const ot::TupleInstance& _tupleInstance)
{
	if (_tupleInstance.isSingle())
	{
		const std::string type = _tupleInstance.getTupleElementDataTypes().front();
		return operator()(value, type);
	}
	else
	{
		if (_tupleInstance.getTupleTypeName() == TupleDescriptionComplex::name())
		{
			ot::ConstJsonObject temp = value.GetObject();
			double real = temp[ot::ComplexNumbers::SerialisationKeys::g_real.c_str()].GetDouble();
			double imag = temp[ot::ComplexNumbers::SerialisationKeys::g_imag.c_str()].GetDouble();
			return ot::Variable(std::complex<double>(real, imag));
		}
		else
		{
			throw ot::GeneralException("Cast to variant not possible due to type mismatch");
		}
			
	}
}


std::list<ot::Variable> ot::JSONToVariableConverter::operator()(ot::ConstJsonArray& value)
{
	std::list<ot::Variable> variables;
	const rapidjson::SizeType arraySize = value.Size();

	for (rapidjson::SizeType i = 0; i < arraySize; i++)
	{
		const ot::Variable variable = operator()(value[i]);
		variables.push_back(variable);
	}
	return variables;
}

bool ot::JSONToVariableConverter::typeIsCompatible(const JsonValue& value, const ot::TupleInstance& _tupleInstance)
{
	bool compatible = false;
	if (_tupleInstance.isSingle())
	{
		std::string elementType = _tupleInstance.getTupleElementDataTypes().front();
		compatible = typeIsCompatible(value, elementType);
	}
	else
	{
		
		if (_tupleInstance.getTupleTypeName() == TupleDescriptionComplex::name())
		{
			compatible = value.IsObject() && 
				json::exists(value, ot::ComplexNumbers::SerialisationKeys::g_real) &&
				json::exists(value, ot::ComplexNumbers::SerialisationKeys::g_imag);
		}
	}
	return compatible;
}

bool ot::JSONToVariableConverter::typeIsCompatible(const ot::JsonValue& value, const std::string& _type)
{
	bool compatible = false;
	if (_type == ot::TypeNames::getStringTypeName())
	{
		compatible = value.IsString();
	}
	else if (_type == ot::TypeNames::getInt32TypeName())
	{
		compatible = value.IsInt() || value.IsNumber() || value.IsNull();
	}
	else if (_type == ot::TypeNames::getInt64TypeName())
	{
		compatible = value.IsInt64() || value.IsNumber() || value.IsNull();
	}
	else if (_type == ot::TypeNames::getFloatTypeName())
	{
		compatible = value.IsFloat() || value.IsNumber() || value.IsNull();
	}
	else if (_type == ot::TypeNames::getDoubleTypeName())
	{
		compatible = value.IsDouble() || value.IsNumber() || value.IsNull();
	}
	else if (_type == ot::TypeNames::getBoolTypeName())
	{
		compatible = value.IsBool();
	}
	else
	{
		assert(false);
	}
	return compatible;
}
