// @otlicense
// File: JSONHelper.cpp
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

// OpenTwin header
#include "OTCore/Logging/Logger.h"
#include "OTCore/JSON/JSONHelper.h"
#include "rapidjson/prettywriter.h"
#include "rapidjson/stringbuffer.h"
#include "OTCore/TypeNames.h"
#include "OTCore/ComplexNumbers/ComplexNumberFormat.h"
#include "OTSystem/Exception.h"

#undef Object
#undef ObjectW
#undef GetObject
#undef GetObjectW

#define OT_JSON_checkMemberExists(___object, ___memberName, ___errorAction) if (!___object.HasMember(___memberName)) { OTAssert(0, "JSON object member missing"); OT_LOG_E("JSON object member \"" + std::string(___memberName) + "\" missing"); ___errorAction; }

#define OT_JSON_createMemberIterator(___object, ___memberName, ___iteratorName) ot::JsonMemberIterator ___iteratorName = ___object.FindMember(___memberName)

#define OT_JSON_checkMemberIteratorType(___it, ___memberName, ___memberType, ___errorAction) if (!___it->value.Is##___memberType()) { OTAssert(0, "JSON object member invalid type"); OT_LOG_E("JSON object member \"" + std::string(___memberName) + "\" is not a " #___memberType); ___errorAction; }

#define OT_JSON_getFromObject(___object, ___memberName, ___memberType, ___errorAction) \
OT_JSON_checkMemberExists(___object, ___memberName, ___errorAction); \
OT_JSON_createMemberIterator(___object, ___memberName, lclit); \
OT_JSON_checkMemberIteratorType(lclit, ___memberName, ___memberType, ___errorAction); \
return lclit->value.Get##___memberType();

#define OT_JSON_getListFromObject(___object, ___memberName, ___entryType, ___list, ___errorAction) \
OT_JSON_checkMemberExists(___object, ___memberName, ___errorAction); \
OT_JSON_createMemberIterator(___object, ___memberName, lclit); \
OT_JSON_checkMemberIteratorType(lclit, ___memberName, Array, ___errorAction); \
for (rapidjson::SizeType i = 0; i < lclit->value.Size(); i++) { \
	if (!lclit->value[i].Is##___entryType()) { OT_LOG_E("Array entry at index \"" + std::to_string(i) + "\" is not a " #___entryType); ___errorAction; } \
	___list.push_back(lclit->value[i].Get##___entryType()); \
} \
return ___list

#define OT_JSON_getArrayFromObject(___object, ___memberName, ___entryType, ___entryTypeJson, ___sizeMember) \
___entryType* ret = nullptr; \
OT_JSON_checkMemberExists(___object, ___memberName, return nullptr); \
OT_JSON_createMemberIterator(___object, ___memberName, lclit); \
OT_JSON_checkMemberIteratorType(lclit, ___memberName, Array, return nullptr); \
___sizeMember = lclit->value.Size(); \
ret = new ___entryType[___sizeMember]; \
for (JsonSizeType i = 0; i < ___sizeMember; i++) { \
	if (!lclit->value[i].Is##___entryTypeJson()) { OT_LOG_E("Array entry at index \"" + std::to_string(i) + "\" is not a " #___entryTypeJson); delete[]ret; return nullptr; } \
	ret[i] = lclit->value[i].Get##___entryTypeJson(); \
} \
return ret;

#define OT_JSON_checkArrayEntry(___array, ___ix, ___entryType, ___errorAction) if (!_value[_ix].Is##___entryType()) { OT_LOG_E("Array entry \"" + std::to_string(_ix) + "\" is not a " #___entryType); ___errorAction; }

#define OT_JSON_getFromArray(___array, ___ix, ___entryType, ___errorAction) \
OT_JSON_checkArrayEntry(___array, ___ix, ___entryType, ___errorAction); \
return ___array[___ix].Get##___entryType();

#define OT_JSON_getListFromArray(___array, ___ix, ___entryType, ___list, ___errorAction) \
OT_JSON_checkArrayEntry(___array, ___ix, Array, ___errorAction); \
ot::ConstJsonArray it = ___array[___ix].Get##Array(); \
for (rapidjson::SizeType i = 0; i < it.Size(); i++) { \
	___list.push_back(it[i].Get##___entryType()); \
} \
return ___list;

namespace ot {
	namespace intern {
		class JSONManager {
		public:
			static JSONManager& instance(void) {
				static JSONManager g_instance;
				return g_instance;
			}

			static ConstJsonObject getObject(void) {
				return JSONManager::instance().m_obj.getConstObject();
			}

			static ConstJsonArray getArray(void) {
				return JSONManager::instance().m_arr.constRef().GetArray();
			}

		private:
			JSONManager()
				: m_arr(rapidjson::kArrayType) {
			}

			JsonDocument m_obj;
			JsonDocument m_arr;
		};
	}

}

std::string ot::json::toErrorString(rapidjson::ParseResult _result) {
	return toErrorString(_result.Code(), _result.Offset());
}

std::string ot::json::toErrorString(rapidjson::ParseErrorCode _code) {
	std::string result;
	switch (_code) {
	case rapidjson::kParseErrorNone:
		result = "None";
		break;

	case rapidjson::kParseErrorDocumentEmpty:
		result = "The document is empty";
		break;

	case rapidjson::kParseErrorDocumentRootNotSingular:
		result = "The document root must not follow by other values";
		break;

	case rapidjson::kParseErrorValueInvalid:
		result = "Invalid value";
		break;

	case rapidjson::kParseErrorObjectMissName:
		result = "Missing a name for object member";
		break;

	case rapidjson::kParseErrorObjectMissColon:
		result = "Missing a colon after a name of object member";
		break;

	case rapidjson::kParseErrorObjectMissCommaOrCurlyBracket:
		result = "Missing a comma or curly backet '}' after an object member";
		break;

	case rapidjson::kParseErrorArrayMissCommaOrSquareBracket:
		result = "Missing a comma or square bracket ']' after an array element";
		break;

	case rapidjson::kParseErrorStringUnicodeEscapeInvalidHex:
		result = "Incorrect hex digit after \\u escape in string";
		break;

	case rapidjson::kParseErrorStringUnicodeSurrogateInvalid:
		result = "The surrogate pair in string is invalid";
		break;

	case rapidjson::kParseErrorStringEscapeInvalid:
		result = "Invalid escape character in string";
		break;

	case rapidjson::kParseErrorStringMissQuotationMark:
		result = "Missing a closing quotation mark in string";
		break;

	case rapidjson::kParseErrorStringInvalidEncoding:
		result = "Invalid encoding in string";
		break;

	case rapidjson::kParseErrorNumberTooBig:
		result = "Number too big to be stored in double";
		break;

	case rapidjson::kParseErrorNumberMissFraction:
		result = "Miss fraction part in number";
		break;

	case rapidjson::kParseErrorNumberMissExponent:
		result = "Miss exponent in number";
		break;

	case rapidjson::kParseErrorTermination:
		result = "Parsing was terminated";
		break;

	case rapidjson::kParseErrorUnspecificSyntaxError:
		result = "Unspecific syntax error";
		break;

	default:
		result = "Unknown error";
		break;
	}

	return result;
}

std::string ot::json::toErrorString(rapidjson::ParseErrorCode _code, size_t _offset) {
	std::string result = toErrorString(_code);
	if (_code != rapidjson::kParseErrorNone && _code != rapidjson::kParseErrorDocumentEmpty) {
		result.append(" (at offset ").append(std::to_string(_offset) + ")");
	}
	return result;
}

bool ot::json::exists(const JsonValue& _value, const char* _member) {
	return _value.HasMember(_member);
}

bool ot::json::exists(const JsonValue& _value, const std::string& _member) {
	return _value.HasMember(_member.c_str());
}

bool ot::json::exists(const ConstJsonObject& _value, const char* _member) {
	return _value.HasMember(_member);
}

bool ot::json::exists(const ConstJsonObject& _value, const std::string& _member) {
	return _value.HasMember(_member.c_str());
}

bool ot::json::isNull(const JsonValue& _value, const char* _member) {
	if (!_value.HasMember(_member)) return false;
	return _value[_member].IsNull();
}

bool ot::json::isNull(const JsonValue& _value, const std::string& _member) {
	if (!_value.HasMember(_member.c_str())) return false;
	return _value[_member.c_str()].IsNull();
}

bool ot::json::isNull(const ConstJsonObject& _value, const char* _member) {
	if (!_value.HasMember(_member)) return false;
	return _value[_member].IsNull();
}

bool ot::json::isNull(const ConstJsonObject& _value, const std::string& _member) {
	if (!_value.HasMember(_member.c_str())) return false;
	return _value[_member.c_str()].IsNull();
}

bool ot::json::isBool(const JsonValue& _value, const char* _member) {
	if (!_value.HasMember(_member)) return false;
	return _value[_member].IsBool();
}

bool ot::json::isBool(const JsonValue& _value, const std::string& _member) {
	if (!_value.HasMember(_member.c_str())) return false;
	return _value[_member.c_str()].IsBool();
}

bool ot::json::isBool(const ConstJsonObject& _value, const char* _member) {
	if (!_value.HasMember(_member)) return false;
	return _value[_member].IsBool();
}

bool ot::json::isBool(const ConstJsonObject& _value, const std::string& _member) {
	if (!_value.HasMember(_member.c_str())) return false;
	return _value[_member.c_str()].IsBool();
}

bool ot::json::isInt(const JsonValue& _value, const char* _member) {
	if (!_value.HasMember(_member)) return false;
	return _value[_member].IsInt();
}

bool ot::json::isInt(const JsonValue& _value, const std::string& _member) {
	if (!_value.HasMember(_member.c_str())) return false;
	return _value[_member.c_str()].IsInt();
}

bool ot::json::isInt(const ConstJsonObject& _value, const char* _member) {
	if (!_value.HasMember(_member)) return false;
	return _value[_member].IsInt();
}

bool ot::json::isInt(const ConstJsonObject& _value, const std::string& _member) {
	if (!_value.HasMember(_member.c_str())) return false;
	return _value[_member.c_str()].IsInt();
}

bool ot::json::isUInt(const JsonValue& _value, const char* _member) {
	if (!_value.HasMember(_member)) return false;
	return _value[_member].IsUint();
}

bool ot::json::isUInt(const JsonValue& _value, const std::string& _member) {
	if (!_value.HasMember(_member.c_str())) return false;
	return _value[_member.c_str()].IsUint();
}

bool ot::json::isUInt(const ConstJsonObject& _value, const char* _member) {
	if (!_value.HasMember(_member)) return false;
	return _value[_member].IsUint();
}

bool ot::json::isUInt(const ConstJsonObject& _value, const std::string& _member) {
	if (!_value.HasMember(_member.c_str())) return false;
	return _value[_member.c_str()].IsUint();
}

bool ot::json::isInt64(const JsonValue& _value, const char* _member) {
	if (!_value.HasMember(_member)) return false;
	return _value[_member].IsInt64();
}

bool ot::json::isInt64(const JsonValue& _value, const std::string& _member) {
	if (!_value.HasMember(_member.c_str())) return false;
	return _value[_member.c_str()].IsInt64();
}

bool ot::json::isInt64(const ConstJsonObject& _value, const char* _member) {
	if (!_value.HasMember(_member)) return false;
	return _value[_member].IsInt64();
}

bool ot::json::isInt64(const ConstJsonObject& _value, const std::string& _member) {
	if (!_value.HasMember(_member.c_str())) return false;
	return _value[_member.c_str()].IsInt64();
}

bool ot::json::isUInt64(const JsonValue& _value, const char* _member) {
	if (!_value.HasMember(_member)) return false;
	return _value[_member].IsUint64();
}

bool ot::json::isUInt64(const JsonValue& _value, const std::string& _member) {
	if (!_value.HasMember(_member.c_str())) return false;
	return _value[_member.c_str()].IsUint64();
}

bool ot::json::isUInt64(const ConstJsonObject& _value, const char* _member) {
	if (!_value.HasMember(_member)) return false;
	return _value[_member].IsUint64();
}

bool ot::json::isUInt64(const ConstJsonObject& _value, const std::string& _member) {
	if (!_value.HasMember(_member.c_str())) return false;
	return _value[_member.c_str()].IsUint64();
}

bool ot::json::isFloat(const JsonValue& _value, const char* _member) {
	if (!_value.HasMember(_member)) return false;
	return _value[_member].IsFloat();
}

bool ot::json::isFloat(const JsonValue& _value, const std::string& _member) {
	if (!_value.HasMember(_member.c_str())) return false;
	return _value[_member.c_str()].IsFloat();
}

bool ot::json::isFloat(const ConstJsonObject& _value, const char* _member) {
	if (!_value.HasMember(_member)) return false;
	return _value[_member].IsFloat();
}

bool ot::json::isFloat(const ConstJsonObject& _value, const std::string& _member) {
	if (!_value.HasMember(_member.c_str())) return false;
	return _value[_member.c_str()].IsFloat();
}

bool ot::json::isDouble(const JsonValue& _value, const char* _member) {
	if (!_value.HasMember(_member)) return false;
	return _value[_member].IsDouble();
}

bool ot::json::isDouble(const JsonValue& _value, const std::string& _member) {
	if (!_value.HasMember(_member.c_str())) return false;
	return _value[_member.c_str()].IsDouble();
}

bool ot::json::isDouble(const ConstJsonObject& _value, const char* _member) {
	if (!_value.HasMember(_member)) return false;
	return _value[_member].IsDouble();
}

bool ot::json::isDouble(const ConstJsonObject& _value, const std::string& _member) {
	if (!_value.HasMember(_member.c_str())) return false;
	return _value[_member.c_str()].IsDouble();
}

bool ot::json::isString(const JsonValue& _value, const char* _member) {
	if (!_value.HasMember(_member)) return false;
	return _value[_member].IsString();
}

bool ot::json::isString(const JsonValue& _value, const std::string& _member) {
	if (!_value.HasMember(_member.c_str())) return false;
	return _value[_member.c_str()].IsString();
}

bool ot::json::isString(const ConstJsonObject& _value, const char* _member) {
	if (!_value.HasMember(_member)) return false;
	return _value[_member].IsString();
}

bool ot::json::isString(const ConstJsonObject& _value, const std::string& _member) {
	if (!_value.HasMember(_member.c_str())) return false;
	return _value[_member.c_str()].IsString();
}

bool ot::json::isObject(const JsonValue& _value, const char* _member) {
	if (!_value.HasMember(_member)) return false;
	return _value[_member].IsObject();
}

bool ot::json::isObject(const JsonValue& _value, const std::string& _member) {
	if (!_value.HasMember(_member.c_str())) return false;
	return _value[_member.c_str()].IsObject();
}

bool ot::json::isObject(const ConstJsonObject& _value, const char* _member) {
	if (!_value.HasMember(_member)) return false;
	return _value[_member].IsObject();
}

bool ot::json::isObject(const ConstJsonObject& _value, const std::string& _member) {
	if (!_value.HasMember(_member.c_str())) return false;
	return _value[_member.c_str()].IsObject();
}

bool ot::json::isArray(const JsonValue& _value, const char* _member) {
	if (!_value.HasMember(_member)) return false;
	return _value[_member].IsArray();
}

bool ot::json::isArray(const JsonValue& _value, const std::string& _member) {
	if (!_value.HasMember(_member.c_str())) return false;
	return _value[_member.c_str()].IsArray();
}

bool ot::json::isArray(const ConstJsonObject& _value, const char* _member) {
	if (!_value.HasMember(_member)) return false;
	return _value[_member].IsArray();
}

bool ot::json::isArray(const ConstJsonObject& _value, const std::string& _member) {
	if (!_value.HasMember(_member.c_str())) return false;
	return _value[_member.c_str()].IsArray();
}

bool ot::json::getBool(const JsonValue& _value, const char* _member, bool _default) {
	OT_JSON_getFromObject(_value, _member, Bool, return _default);
}

bool ot::json::getBool(const JsonValue& _value, const std::string& _member, bool _default) {
	OT_JSON_getFromObject(_value, _member.c_str(), Bool, return _default);
}

bool ot::json::getBool(const ConstJsonObject& _value, const char* _member, bool _default) {
	OT_JSON_getFromObject(_value, _member, Bool, return _default);
}

bool ot::json::getBool(const ConstJsonObject& _value, const std::string& _member, bool _default) {
	OT_JSON_getFromObject(_value, _member.c_str(), Bool, return _default);
}

int32_t ot::json::getInt(const JsonValue& _value, const char* _member, int32_t _default) {
	OT_JSON_getFromObject(_value, _member, Int, return _default);
}

int32_t ot::json::getInt(const JsonValue& _value, const std::string& _member, int32_t _default) {
	OT_JSON_getFromObject(_value, _member.c_str(), Int, return _default);
}

int32_t ot::json::getInt(const ConstJsonObject& _value, const char* _member, int32_t _default) {
	OT_JSON_getFromObject(_value, _member, Int, return _default);
}

int32_t ot::json::getInt(const ConstJsonObject& _value, const std::string& _member, int32_t _default) {
	OT_JSON_getFromObject(_value, _member.c_str(), Int, return _default);
}

uint32_t ot::json::getUInt(const JsonValue& _value, const char* _member, uint32_t _default) {
	OT_JSON_getFromObject(_value, _member, Uint, return _default);
}

uint32_t ot::json::getUInt(const JsonValue& _value, const std::string& _member, uint32_t _default) {
	OT_JSON_getFromObject(_value, _member.c_str(), Uint, return _default);
}

uint32_t ot::json::getUInt(const ConstJsonObject& _value, const char* _member, uint32_t _default) {
	OT_JSON_getFromObject(_value, _member, Uint, return _default);
}

uint32_t ot::json::getUInt(const ConstJsonObject& _value, const std::string& _member, uint32_t _default) {
	OT_JSON_getFromObject(_value, _member.c_str(), Uint, return _default);
}

int64_t ot::json::getInt64(const JsonValue& _value, const char* _member, int64_t _default) {
	OT_JSON_getFromObject(_value, _member, Int64, return _default);
}

int64_t ot::json::getInt64(const JsonValue& _value, const std::string& _member, int64_t _default) {
	OT_JSON_getFromObject(_value, _member.c_str(), Int64, return _default);
}

int64_t ot::json::getInt64(const ConstJsonObject& _value, const char* _member, int64_t _default) {
	OT_JSON_getFromObject(_value, _member, Int64, return _default);
}

int64_t ot::json::getInt64(const ConstJsonObject& _value, const std::string& _member, int64_t _default) {
	OT_JSON_getFromObject(_value, _member.c_str(), Int64, return _default);
}

uint64_t ot::json::getUInt64(const JsonValue& _value, const char* _member, uint64_t _default) {
	OT_JSON_getFromObject(_value, _member, Uint64, return _default);
}

uint64_t ot::json::getUInt64(const JsonValue& _value, const std::string& _member, uint64_t _default) {
	OT_JSON_getFromObject(_value, _member.c_str(), Uint64, return _default);
}

uint64_t ot::json::getUInt64(const ConstJsonObject& _value, const char* _member, uint64_t _default) {
	OT_JSON_getFromObject(_value, _member, Uint64, return _default);
}

uint64_t ot::json::getUInt64(const ConstJsonObject& _value, const std::string& _member, uint64_t _default) {
	OT_JSON_getFromObject(_value, _member.c_str(), Uint64, return _default);
}

float ot::json::getFloat(const JsonValue& _value, const char* _member, float _default) {
	OT_JSON_getFromObject(_value, _member, Float, return _default);
}

float ot::json::getFloat(const JsonValue& _value, const std::string& _member, float _default) {
	OT_JSON_getFromObject(_value, _member.c_str(), Float, return _default);
}

float ot::json::getFloat(const ConstJsonObject& _value, const char* _member, float _default) {
	OT_JSON_getFromObject(_value, _member, Float, return _default);
}

float ot::json::getFloat(const ConstJsonObject& _value, const std::string& _member, float _default) {
	OT_JSON_getFromObject(_value, _member.c_str(), Float, return _default);
}

double ot::json::getDouble(const JsonValue& _value, const char* _member, double _default) {
	OT_JSON_getFromObject(_value, _member, Double, return _default);
}

double ot::json::getDouble(const JsonValue& _value, const std::string& _member, double _default) {
	OT_JSON_getFromObject(_value, _member.c_str(), Double, return _default);
}

double ot::json::getDouble(const ConstJsonObject& _value, const char* _member, double _default) {
	OT_JSON_getFromObject(_value, _member, Double, return _default);
}

double ot::json::getDouble(const ConstJsonObject& _value, const std::string& _member, double _default) {
	OT_JSON_getFromObject(_value, _member.c_str(), Double, return _default);
}

std::string ot::json::getString(const JsonValue& _value, const char* _member, const std::string& _default) {
	OT_JSON_getFromObject(_value, _member, String, return _default);
}

std::string ot::json::getString(const JsonValue& _value, const std::string& _member, const std::string& _default) {
	OT_JSON_getFromObject(_value, _member.c_str(), String, return _default);
}

std::string ot::json::getString(const ConstJsonObject& _value, const char* _member, const std::string& _default) {
	OT_JSON_getFromObject(_value, _member, String, return _default);
}

std::string ot::json::getString(const ConstJsonObject& _value, const std::string& _member, const std::string& _default) {
	OT_JSON_getFromObject(_value, _member.c_str(), String, return _default);
}

ot::ConstJsonObject ot::json::getObject(const JsonValue& _value, const char* _member) {
	OT_JSON_getFromObject(_value, _member, Object, return intern::JSONManager::getObject());
}

ot::ConstJsonObject ot::json::getObject(const JsonValue& _value, const std::string& _member) {
	OT_JSON_getFromObject(_value, _member.c_str(), Object, return intern::JSONManager::getObject());
}

ot::ConstJsonObject ot::json::getObject(const ConstJsonObject& _value, const char* _member) {
	OT_JSON_getFromObject(_value, _member, Object, return intern::JSONManager::getObject());
}

ot::ConstJsonObject ot::json::getObject(const ConstJsonObject& _value, const std::string& _member) {
	OT_JSON_getFromObject(_value, _member.c_str(), Object, return intern::JSONManager::getObject());
}

ot::ConstJsonArray ot::json::getArray(const JsonValue& _value, const char* _member) {
	OT_JSON_getFromObject(_value, _member, Array, return intern::JSONManager::getArray());
}

ot::ConstJsonArray ot::json::getArray(const JsonValue& _value, const std::string& _member) {
	OT_JSON_getFromObject(_value, _member.c_str(), Array, return intern::JSONManager::getArray());
}

ot::ConstJsonArray ot::json::getArray(const ConstJsonObject& _value, const char* _member) {
	OT_JSON_getFromObject(_value, _member, Array, return intern::JSONManager::getArray());
}

ot::ConstJsonArray ot::json::getArray(const ConstJsonObject& _value, const std::string& _member) {
	OT_JSON_getFromObject(_value, _member.c_str(), Array, return intern::JSONManager::getArray());
}

std::list<bool> ot::json::getBoolList(const JsonValue& _value, const char* _member, const std::list<bool>& _default) {
	std::list<bool> ret;
	OT_JSON_getListFromObject(_value, _member, Bool, ret, return _default);
}

std::list<bool> ot::json::getBoolList(const JsonValue& _value, const std::string& _member, const std::list<bool>& _default) {
	std::list<bool> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Bool, ret, return _default);
}

std::list<bool> ot::json::getBoolList(const ConstJsonObject& _value, const char* _member, const std::list<bool>& _default) {
	std::list<bool> ret;
	OT_JSON_getListFromObject(_value, _member, Bool, ret, return _default);
}

std::list<bool> ot::json::getBoolList(const ConstJsonObject& _value, const std::string& _member, const std::list<bool>& _default) {
	std::list<bool> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Bool, ret, return _default);
}

std::list<int32_t> ot::json::getIntList(const JsonValue& _value, const char* _member, const std::list<int32_t>& _default) {
	std::list<int32_t> ret;
	OT_JSON_getListFromObject(_value, _member, Int, ret, return _default);
}

std::list<int32_t> ot::json::getIntList(const JsonValue& _value, const std::string& _member, const std::list<int32_t>& _default) {
	std::list<int32_t> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Int, ret, return _default);
}

std::list<int32_t> ot::json::getIntList(const ConstJsonObject& _value, const char* _member, const std::list<int32_t>& _default) {
	std::list<int32_t> ret;
	OT_JSON_getListFromObject(_value, _member, Int, ret, return _default);
}

std::list<int32_t> ot::json::getIntList(const ConstJsonObject& _value, const std::string& _member, const std::list<int32_t>& _default) {
	std::list<int32_t> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Int, ret, return _default);
}

std::list<uint32_t> ot::json::getUIntList(const JsonValue& _value, const char* _member, const std::list<uint32_t>& _default) {
	std::list<uint32_t> ret;
	OT_JSON_getListFromObject(_value, _member, Uint, ret, return _default);
}

std::list<uint32_t> ot::json::getUIntList(const JsonValue& _value, const std::string& _member, const std::list<uint32_t>& _default) {
	std::list<uint32_t> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Uint, ret, return _default);
}

std::list<uint32_t> ot::json::getUIntList(const ConstJsonObject& _value, const char* _member, const std::list<uint32_t>& _default) {
	std::list<uint32_t> ret;
	OT_JSON_getListFromObject(_value, _member, Uint, ret, return _default);
}

std::list<uint32_t> ot::json::getUIntList(const ConstJsonObject& _value, const std::string& _member, const std::list<uint32_t>& _default) {
	std::list<uint32_t> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Uint, ret, return _default);
}

std::list<int64_t> ot::json::getInt64List(const JsonValue& _value, const char* _member, const std::list<int64_t>& _default) {
	std::list<int64_t> ret;
	OT_JSON_getListFromObject(_value, _member, Int64, ret, return _default);
}

std::list<int64_t> ot::json::getInt64List(const JsonValue& _value, const std::string& _member, const std::list<int64_t>& _default) {
	std::list<int64_t> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Int64, ret, return _default);
}

std::list<int64_t> ot::json::getInt64List(const ConstJsonObject& _value, const char* _member, const std::list<int64_t>& _default) {
	std::list<int64_t> ret;
	OT_JSON_getListFromObject(_value, _member, Int64, ret, return _default);
}

std::list<int64_t> ot::json::getInt64List(const ConstJsonObject& _value, const std::string& _member, const std::list<int64_t>& _default) {
	std::list<int64_t> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Int64, ret, return _default);
}

std::list<uint64_t> ot::json::getUInt64List(const JsonValue& _value, const char* _member, const std::list<uint64_t>& _default) {
	std::list<uint64_t> ret;
	OT_JSON_getListFromObject(_value, _member, Uint64, ret, return _default);
}

std::list<uint64_t> ot::json::getUInt64List(const JsonValue& _value, const std::string& _member, const std::list<uint64_t>& _default) {
	std::list<uint64_t> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Uint64, ret, return _default);
}

std::list<uint64_t> ot::json::getUInt64List(const ConstJsonObject& _value, const char* _member, const std::list<uint64_t>& _default) {
	std::list<uint64_t> ret;
	OT_JSON_getListFromObject(_value, _member, Uint64, ret, return _default);
}

std::list<uint64_t> ot::json::getUInt64List(const ConstJsonObject& _value, const std::string& _member, const std::list<uint64_t>& _default) {
	std::list<uint64_t> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Uint64, ret, return _default);
}

std::list<float> ot::json::getFloatList(const JsonValue& _value, const char* _member, const std::list<float>& _default) {
	std::list<float> ret;
	OT_JSON_getListFromObject(_value, _member, Float, ret, return _default);
}

std::list<float> ot::json::getFloatList(const JsonValue& _value, const std::string& _member, const std::list<float>& _default) {
	std::list<float> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Float, ret, return _default);
}

std::list<float> ot::json::getFloatList(const ConstJsonObject& _value, const char* _member, const std::list<float>& _default) {
	std::list<float> ret;
	OT_JSON_getListFromObject(_value, _member, Float, ret, return _default);
}

std::list<float> ot::json::getFloatList(const ConstJsonObject& _value, const std::string& _member, const std::list<float>& _default) {
	std::list<float> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Float, ret, return _default);
}

std::list<double> ot::json::getDoubleList(const JsonValue& _value, const char* _member, const std::list<double>& _default) {
	std::list<double> ret;
	OT_JSON_getListFromObject(_value, _member, Double, ret, return _default);
}

std::list<double> ot::json::getDoubleList(const JsonValue& _value, const std::string& _member, const std::list<double>& _default) {
	std::list<double> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Double, ret, return _default);
}

std::list<double> ot::json::getDoubleList(const ConstJsonObject& _value, const char* _member, const std::list<double>& _default) {
	std::list<double> ret;
	OT_JSON_getListFromObject(_value, _member, Double, ret, return _default);
}

std::list<double> ot::json::getDoubleList(const ConstJsonObject& _value, const std::string& _member, const std::list<double>& _default) {
	std::list<double> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Double, ret, return _default);
}

std::list<std::string> ot::json::getStringList(const JsonValue& _value, const char* _member, const std::list<std::string>& _default) {
	std::list<std::string> ret;
	OT_JSON_getListFromObject(_value, _member, String, ret, return _default);
}

std::list<std::string> ot::json::getStringList(const JsonValue& _value, const std::string& _member, const std::list<std::string>& _default) {
	std::list<std::string> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), String, ret, return _default);
}

std::list<std::string> ot::json::getStringList(const ConstJsonObject& _value, const char* _member, const std::list<std::string>& _default) {
	std::list<std::string> ret;
	OT_JSON_getListFromObject(_value, _member, String, ret, return _default);
}

std::list<std::string> ot::json::getStringList(const ConstJsonObject& _value, const std::string& _member, const std::list<std::string>& _default) {
	std::list<std::string> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), String, ret, return _default);
}

std::list<ot::ConstJsonObject> ot::json::getObjectList(const JsonValue& _value, const char* _member) {
	std::list<ot::ConstJsonObject> ret;
	OT_JSON_getListFromObject(_value, _member, Object, ret, return ret);
}

std::list<ot::ConstJsonObject> ot::json::getObjectList(const JsonValue& _value, const std::string& _member) {
	std::list<ot::ConstJsonObject> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Object, ret, return ret);
}

std::list<ot::ConstJsonObject> ot::json::getObjectList(const ConstJsonObject& _value, const char* _member) {
	std::list<ot::ConstJsonObject> ret;
	OT_JSON_getListFromObject(_value, _member, Object, ret, return ret);
}

std::list<ot::ConstJsonObject> ot::json::getObjectList(const ConstJsonObject& _value, const std::string& _member) {
	std::list<ot::ConstJsonObject> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Object, ret, return ret);
}

std::list<ot::ConstJsonArray> ot::json::getArrayList(const JsonValue& _value, const char* _member) {
	std::list<ot::ConstJsonArray> ret;
	OT_JSON_getListFromObject(_value, _member, Array, ret, return ret);
}

std::list<ot::ConstJsonArray> ot::json::getArrayList(const JsonValue& _value, const std::string& _member) {
	std::list<ot::ConstJsonArray> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Array, ret, return ret);
}

std::list<ot::ConstJsonArray> ot::json::getArrayList(const ConstJsonObject& _value, const char* _member) {
	std::list<ot::ConstJsonArray> ret;
	OT_JSON_getListFromObject(_value, _member, Array, ret, return ret);
}

std::list<ot::ConstJsonArray> ot::json::getArrayList(const ConstJsonObject& _value, const std::string& _member) {
	std::list<ot::ConstJsonArray> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Array, ret, return ret);
}

std::vector<bool> ot::json::getBoolVector(const JsonValue& _value, const char* _member, const std::vector<bool>& _default) {
	std::vector<bool> ret;
	OT_JSON_getListFromObject(_value, _member, Bool, ret, return _default);
}

std::vector<bool> ot::json::getBoolVector(const JsonValue& _value, const std::string& _member, const std::vector<bool>& _default) {
	std::vector<bool> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Bool, ret, return _default);
}

std::vector<bool> ot::json::getBoolVector(const ConstJsonObject& _value, const char* _member, const std::vector<bool>& _default) {
	std::vector<bool> ret;
	OT_JSON_getListFromObject(_value, _member, Bool, ret, return _default);
}

std::vector<bool> ot::json::getBoolVector(const ConstJsonObject& _value, const std::string& _member, const std::vector<bool>& _default) {
	std::vector<bool> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Bool, ret, return _default);
}

std::vector<int32_t> ot::json::getIntVector(const JsonValue& _value, const char* _member, const std::vector<int32_t>& _default) {
	std::vector<int32_t> ret;
	OT_JSON_getListFromObject(_value, _member, Int, ret, return _default);
}

std::vector<int32_t> ot::json::getIntVector(const JsonValue& _value, const std::string& _member, const std::vector<int32_t>& _default) {
	std::vector<int32_t> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Int, ret, return _default);
}

std::vector<int32_t> ot::json::getIntVector(const ConstJsonObject& _value, const char* _member, const std::vector<int32_t>& _default) {
	std::vector<int32_t> ret;
	OT_JSON_getListFromObject(_value, _member, Int, ret, return _default);
}

std::vector<int32_t> ot::json::getIntVector(const ConstJsonObject& _value, const std::string& _member, const std::vector<int32_t>& _default) {
	std::vector<int32_t> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Int, ret, return _default);
}

std::vector<uint32_t> ot::json::getUIntVector(const JsonValue& _value, const char* _member, const std::vector<uint32_t>& _default) {
	std::vector<uint32_t> ret;
	OT_JSON_getListFromObject(_value, _member, Uint, ret, return _default);
}

std::vector<uint32_t> ot::json::getUIntVector(const JsonValue& _value, const std::string& _member, const std::vector<uint32_t>& _default) {
	std::vector<uint32_t> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Uint, ret, return _default);
}

std::vector<uint32_t> ot::json::getUIntVector(const ConstJsonObject& _value, const char* _member, const std::vector<uint32_t>& _default) {
	std::vector<uint32_t> ret;
	OT_JSON_getListFromObject(_value, _member, Uint, ret, return _default);
}

std::vector<uint32_t> ot::json::getUIntVector(const ConstJsonObject& _value, const std::string& _member, const std::vector<uint32_t>& _default) {
	std::vector<uint32_t> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Uint, ret, return _default);
}

std::vector<int64_t> ot::json::getInt64Vector(const JsonValue& _value, const char* _member, const std::vector<int64_t>& _default) {
	std::vector<int64_t> ret;
	OT_JSON_getListFromObject(_value, _member, Int64, ret, return _default);
}

std::vector<int64_t> ot::json::getInt64Vector(const JsonValue& _value, const std::string& _member, const std::vector<int64_t>& _default) {
	std::vector<int64_t> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Int64, ret, return _default);
}

std::vector<int64_t> ot::json::getInt64Vector(const ConstJsonObject& _value, const char* _member, const std::vector<int64_t>& _default) {
	std::vector<int64_t> ret;
	OT_JSON_getListFromObject(_value, _member, Int64, ret, return _default);
}

std::vector<int64_t> ot::json::getInt64Vector(const ConstJsonObject& _value, const std::string& _member, const std::vector<int64_t>& _default) {
	std::vector<int64_t> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Int64, ret, return _default);
}

std::vector<uint64_t> ot::json::getUInt64Vector(const JsonValue& _value, const char* _member, const std::vector<uint64_t>& _default) {
	std::vector<uint64_t> ret;
	OT_JSON_getListFromObject(_value, _member, Uint64, ret, return _default);
}

std::vector<uint64_t> ot::json::getUInt64Vector(const JsonValue& _value, const std::string& _member, const std::vector<uint64_t>& _default) {
	std::vector<uint64_t> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Uint64, ret, return _default);
}

std::vector<uint64_t> ot::json::getUInt64Vector(const ConstJsonObject& _value, const char* _member, const std::vector<uint64_t>& _default) {
	std::vector<uint64_t> ret;
	OT_JSON_getListFromObject(_value, _member, Uint64, ret, return _default);
}

std::vector<uint64_t> ot::json::getUInt64Vector(const ConstJsonObject& _value, const std::string& _member, const std::vector<uint64_t>& _default) {
	std::vector<uint64_t> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Uint64, ret, return _default);
}

std::vector<float> ot::json::getFloatVector(const JsonValue& _value, const char* _member, const std::vector<float>& _default) {
	std::vector<float> ret;
	OT_JSON_getListFromObject(_value, _member, Float, ret, return _default);
}

std::vector<float> ot::json::getFloatVector(const JsonValue& _value, const std::string& _member, const std::vector<float>& _default) {
	std::vector<float> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Float, ret, return _default);
}

std::vector<float> ot::json::getFloatVector(const ConstJsonObject& _value, const char* _member, const std::vector<float>& _default) {
	std::vector<float> ret;
	OT_JSON_getListFromObject(_value, _member, Float, ret, return _default);
}

std::vector<float> ot::json::getFloatVector(const ConstJsonObject& _value, const std::string& _member, const std::vector<float>& _default) {
	std::vector<float> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Float, ret, return _default);
}

std::vector<double> ot::json::getDoubleVector(const JsonValue& _value, const char* _member, const std::vector<double>& _default) {
	std::vector<double> ret;
	OT_JSON_getListFromObject(_value, _member, Double, ret, return _default);
}

std::vector<double> ot::json::getDoubleVector(const JsonValue& _value, const std::string& _member, const std::vector<double>& _default) {
	std::vector<double> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Double, ret, return _default);
}

std::vector<double> ot::json::getDoubleVector(const ConstJsonObject& _value, const char* _member, const std::vector<double>& _default) {
	std::vector<double> ret;
	OT_JSON_getListFromObject(_value, _member, Double, ret, return _default);
}

std::vector<double> ot::json::getDoubleVector(const ConstJsonObject& _value, const std::string& _member, const std::vector<double>& _default) {
	std::vector<double> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Double, ret, return _default);
}

std::vector<std::string> ot::json::getStringVector(const JsonValue& _value, const char* _member, const std::vector<std::string>& _default) {
	std::vector<std::string> ret;
	OT_JSON_getListFromObject(_value, _member, String, ret, return _default);
}

std::vector<std::string> ot::json::getStringVector(const JsonValue& _value, const std::string& _member, const std::vector<std::string>& _default) {
	std::vector<std::string> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), String, ret, return _default);
}

std::vector<std::string> ot::json::getStringVector(const ConstJsonObject& _value, const char* _member, const std::vector<std::string>& _default) {
	std::vector<std::string> ret;
	OT_JSON_getListFromObject(_value, _member, String, ret, return _default);
}

std::vector<std::string> ot::json::getStringVector(const ConstJsonObject& _value, const std::string& _member, const std::vector<std::string>& _default) {
	std::vector<std::string> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), String, ret, return _default);
}

std::vector<ot::ConstJsonObject> ot::json::getObjectVector(const JsonValue& _value, const char* _member) {
	std::vector<ot::ConstJsonObject> ret;
	OT_JSON_getListFromObject(_value, _member, Object, ret, return ret);
}

std::vector<ot::ConstJsonObject> ot::json::getObjectVector(const JsonValue& _value, const std::string& _member) {
	std::vector<ot::ConstJsonObject> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Object, ret, return ret);
}

std::vector<ot::ConstJsonObject> ot::json::getObjectVector(const ConstJsonObject& _value, const char* _member) {
	std::vector<ot::ConstJsonObject> ret;
	OT_JSON_getListFromObject(_value, _member, Object, ret, return ret);
}

std::vector<ot::ConstJsonObject> ot::json::getObjectVector(const ConstJsonObject& _value, const std::string& _member) {
	std::vector<ot::ConstJsonObject> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Object, ret, return ret);
}

std::vector<ot::ConstJsonArray> ot::json::getArrayVector(const JsonValue& _value, const char* _member) {
	std::vector<ot::ConstJsonArray> ret;
	OT_JSON_getListFromObject(_value, _member, Array, ret, return ret);
}

std::vector<ot::ConstJsonArray> ot::json::getArrayVector(const JsonValue& _value, const std::string& _member) {
	std::vector<ot::ConstJsonArray> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Array, ret, return ret);
}

std::vector<ot::ConstJsonArray> ot::json::getArrayVector(const ConstJsonObject& _value, const char* _member) {
	std::vector<ot::ConstJsonArray> ret;
	OT_JSON_getListFromObject(_value, _member, Array, ret, return ret);
}

std::vector<ot::ConstJsonArray> ot::json::getArrayVector(const ConstJsonObject& _value, const std::string& _member) {
	std::vector<ot::ConstJsonArray> ret;
	OT_JSON_getListFromObject(_value, _member.c_str(), Array, ret, return ret);
}

bool* ot::json::getBoolArray(const JsonValue& _value, const char* _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member, bool, Bool, _size);
}

bool* ot::json::getBoolArray(const JsonValue& _value, const std::string& _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member.c_str(), bool, Bool, _size);
}

bool* ot::json::getBoolArray(const ConstJsonObject& _value, const char* _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member, bool, Bool, _size);
}

bool* ot::json::getBoolArray(const ConstJsonObject& _value, const std::string& _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member.c_str(), bool, Bool, _size);
}

int32_t* ot::json::getIntArray(const JsonValue& _value, const char* _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member, int32_t, Int, _size);
}

int32_t* ot::json::getIntArray(const JsonValue& _value, const std::string& _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member.c_str(), int32_t, Int, _size);
}

int32_t* ot::json::getIntArray(const ConstJsonObject& _value, const char* _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member, int32_t, Int, _size);
}

int32_t* ot::json::getIntArray(const ConstJsonObject& _value, const std::string& _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member.c_str(), int32_t, Int, _size);
}

uint32_t* ot::json::getUIntArray(const JsonValue& _value, const char* _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member, uint32_t, Uint, _size);
}

uint32_t* ot::json::getUIntArray(const JsonValue& _value, const std::string& _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member.c_str(), uint32_t, Uint, _size);
}

uint32_t* ot::json::getUIntArray(const ConstJsonObject& _value, const char* _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member, uint32_t, Uint, _size);
}

uint32_t* ot::json::getUIntArray(const ConstJsonObject& _value, const std::string& _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member.c_str(), uint32_t, Uint, _size);
}

int64_t* ot::json::getInt64Array(const JsonValue& _value, const char* _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member, int64_t, Int64, _size);
}

int64_t* ot::json::getInt64Array(const JsonValue& _value, const std::string& _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member.c_str(), int64_t, Int64, _size);
}

int64_t* ot::json::getInt64Array(const ConstJsonObject& _value, const char* _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member, int64_t, Int64, _size);
}

int64_t* ot::json::getInt64Array(const ConstJsonObject& _value, const std::string& _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member.c_str(), int64_t, Int64, _size);
}

uint64_t* ot::json::getUInt64Array(const JsonValue& _value, const char* _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member, uint64_t, Uint64, _size);
}

uint64_t* ot::json::getUInt64Array(const JsonValue& _value, const std::string& _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member.c_str(), uint64_t, Uint64, _size);
}

uint64_t* ot::json::getUInt64Array(const ConstJsonObject& _value, const char* _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member, uint64_t, Uint64, _size);
}

uint64_t* ot::json::getUInt64Array(const ConstJsonObject& _value, const std::string& _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member.c_str(), uint64_t, Uint64, _size);
}

float* ot::json::getFloatArray(const JsonValue& _value, const char* _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member, float, Float, _size);
}

float* ot::json::getFloatArray(const JsonValue& _value, const std::string& _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member.c_str(), float, Float, _size);
}

float* ot::json::getFloatArray(const ConstJsonObject& _value, const char* _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member, float, Float, _size);
}

float* ot::json::getFloatArray(const ConstJsonObject& _value, const std::string& _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member.c_str(), float, Float, _size);
}

double* ot::json::getDoubleArray(const JsonValue& _value, const char* _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member, double, Double, _size);
}

double* ot::json::getDoubleArray(const JsonValue& _value, const std::string& _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member.c_str(), double, Double, _size);
}

double* ot::json::getDoubleArray(const ConstJsonObject& _value, const char* _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member, double, Double, _size);
}

double* ot::json::getDoubleArray(const ConstJsonObject& _value, const std::string& _member, JsonSizeType& _size) {
	OT_JSON_getArrayFromObject(_value, _member.c_str(), double, Double, _size);
}

// ###########################################################################################################################################################################################################################################################################################################################

// ###########################################################################################################################################################################################################################################################################################################################

// ###########################################################################################################################################################################################################################################################################################################################

bool ot::json::isNull(const JsonValue& _value, unsigned int _ix) {
	if (_ix >= _value.Size()) return false;
	return _value[_ix].IsNull();
}

bool ot::json::isNull(const ConstJsonArray& _value, unsigned int _ix) {
	if (_ix >= _value.Size()) return false;
	return _value[_ix].IsNull();
}

bool ot::json::isBool(const JsonValue& _value, unsigned int _ix) {
	if (_ix >= _value.Size()) return false;
	return _value[_ix].IsBool();
}

bool ot::json::isBool(const ConstJsonArray& _value, unsigned int _ix) {
	if (_ix >= _value.Size()) return false;
	return _value[_ix].IsBool();
}

bool ot::json::isInt(const JsonValue& _value, unsigned int _ix) {
	if (_ix >= _value.Size()) return false;
	return _value[_ix].IsInt();
}

bool ot::json::isInt(const ConstJsonArray& _value, unsigned int _ix) {
	if (_ix >= _value.Size()) return false;
	return _value[_ix].IsInt();
}

bool ot::json::isUInt(const JsonValue& _value, unsigned int _ix) {
	if (_ix >= _value.Size()) return false;
	return _value[_ix].IsUint();
}

bool ot::json::isUInt(const ConstJsonArray& _value, unsigned int _ix) {
	if (_ix >= _value.Size()) return false;
	return _value[_ix].IsUint();
}

bool ot::json::isInt64(const JsonValue& _value, unsigned int _ix) {
	if (_ix >= _value.Size()) return false;
	return _value[_ix].IsInt64();
}

bool ot::json::isInt64(const ConstJsonArray& _value, unsigned int _ix) {
	if (_ix >= _value.Size()) return false;
	return _value[_ix].IsInt64();
}

bool ot::json::isUInt64(const JsonValue& _value, unsigned int _ix) {
	if (_ix >= _value.Size()) return false;
	return _value[_ix].IsUint64();
}

bool ot::json::isUInt64(const ConstJsonArray& _value, unsigned int _ix) {
	if (_ix >= _value.Size()) return false;
	return _value[_ix].IsUint64();
}

bool ot::json::isFloat(const JsonValue& _value, unsigned int _ix) {
	if (_ix >= _value.Size()) return false;
	return _value[_ix].IsFloat();
}

bool ot::json::isFloat(const ConstJsonArray& _value, unsigned int _ix) {
	if (_ix >= _value.Size()) return false;
	return _value[_ix].IsFloat();
}

bool ot::json::isDouble(const JsonValue& _value, unsigned int _ix) {
	if (_ix >= _value.Size()) return false;
	return _value[_ix].IsDouble();
}

bool ot::json::isDouble(const ConstJsonArray& _value, unsigned int _ix) {
	if (_ix >= _value.Size()) return false;
	return _value[_ix].IsDouble();
}

bool ot::json::isString(const JsonValue& _value, unsigned int _ix) {
	if (_ix >= _value.Size()) return false;
	return _value[_ix].IsString();
}

bool ot::json::isString(const ConstJsonArray& _value, unsigned int _ix) {
	if (_ix >= _value.Size()) return false;
	return _value[_ix].IsString();
}

bool ot::json::isObject(const JsonValue& _value, unsigned int _ix) {
	if (_ix >= _value.Size()) return false;
	return _value[_ix].IsObject();
}

bool ot::json::isObject(const ConstJsonArray& _value, unsigned int _ix) {
	if (_ix >= _value.Size()) return false;
	return _value[_ix].IsObject();
}

bool ot::json::isArray(const JsonValue& _value, unsigned int _ix) {
	if (_ix >= _value.Size()) return false;
	return _value[_ix].IsArray();
}

bool ot::json::isArray(const ConstJsonArray& _value, unsigned int _ix) {
	if (_ix >= _value.Size()) return false;
	return _value[_ix].IsArray();
}

bool ot::json::getBool(const JsonValue& _value, unsigned int _ix, bool _default) {
	OT_JSON_getFromArray(_value, _ix, Bool, return _default);
}

bool ot::json::getBool(const ConstJsonArray& _value, unsigned int _ix, bool _default) {
	OT_JSON_getFromArray(_value, _ix, Bool, return _default);
}

int32_t ot::json::getInt(const JsonValue& _value, unsigned int _ix, int32_t _default) {
	OT_JSON_getFromArray(_value, _ix, Int, return _default);
}

int32_t ot::json::getInt(const ConstJsonArray& _value, unsigned int _ix, int32_t _default) {
	OT_JSON_getFromArray(_value, _ix, Int, return _default);
}

uint32_t ot::json::getUInt(const JsonValue& _value, unsigned int _ix, uint32_t _default) {
	OT_JSON_getFromArray(_value, _ix, Uint, return _default);
}

uint32_t ot::json::getUInt(const ConstJsonArray& _value, unsigned int _ix, uint32_t _default) {
	OT_JSON_getFromArray(_value, _ix, Uint, return _default);
}

int64_t ot::json::getInt64(const JsonValue& _value, unsigned int _ix, int64_t _default) {
	OT_JSON_getFromArray(_value, _ix, Int64, return _default);
}

int64_t ot::json::getInt64(const ConstJsonArray& _value, unsigned int _ix, int64_t _default) {
	OT_JSON_getFromArray(_value, _ix, Int64, return _default);
}

uint64_t ot::json::getUInt64(const JsonValue& _value, unsigned int _ix, uint64_t _default) {
	OT_JSON_getFromArray(_value, _ix, Uint64, return _default);
}

uint64_t ot::json::getUInt64(const ConstJsonArray& _value, unsigned int _ix, uint64_t _default) {
	OT_JSON_getFromArray(_value, _ix, Uint64, return _default);
}

float ot::json::getFloat(const JsonValue& _value, unsigned int _ix, float _default) {
	OT_JSON_getFromArray(_value, _ix, Float, return _default);
}

float ot::json::getFloat(const ConstJsonArray& _value, unsigned int _ix, float _default) {
	OT_JSON_getFromArray(_value, _ix, Float, return _default);
}

double ot::json::getDouble(const JsonValue& _value, unsigned int _ix, double _default) {
	OT_JSON_getFromArray(_value, _ix, Double, return _default);
}

double ot::json::getDouble(const ConstJsonArray& _value, unsigned int _ix, double _default) {
	OT_JSON_getFromArray(_value, _ix, Double, return _default);
}

std::string ot::json::getString(const JsonValue& _value, unsigned int _ix, const std::string& _default) {
	OT_JSON_getFromArray(_value, _ix, String, return _default);
}

std::string ot::json::getString(const ConstJsonArray& _value, unsigned int _ix, const std::string& _default) {
	OT_JSON_getFromArray(_value, _ix, String, return _default);
}

ot::ConstJsonObject ot::json::getObject(const JsonValue& _value, unsigned int _ix) {
	OT_JSON_getFromArray(_value, _ix, Object, return intern::JSONManager::getObject());
}

ot::ConstJsonObject ot::json::getObject(const ConstJsonArray& _value, unsigned int _ix) {
	OT_JSON_getFromArray(_value, _ix, Object, return intern::JSONManager::getObject());
}

ot::ConstJsonArray ot::json::getArray(const JsonValue& _value, unsigned int _ix) {
	OT_JSON_getFromArray(_value, _ix, Array, return intern::JSONManager::getArray());
}

ot::ConstJsonArray ot::json::getArray(const ConstJsonArray& _value, unsigned int _ix) {
	OT_JSON_getFromArray(_value, _ix, Array, return intern::JSONManager::getArray());
}

std::list<int32_t> ot::json::getIntList(const JsonValue& _value, unsigned int _ix, const std::list<int32_t>& _default) {
	std::list<int32_t> ret;
	OT_JSON_getListFromArray(_value, _ix, Int, ret, return _default);
}

std::list<int32_t> ot::json::getIntList(const ConstJsonArray& _value, unsigned int _ix, const std::list<int32_t>& _default) {
	std::list<int32_t> ret;
	OT_JSON_getListFromArray(_value, _ix, Int, ret, return _default);
}

std::list<uint32_t> ot::json::getUIntList(const JsonValue& _value, unsigned int _ix, const std::list<uint32_t>& _default) {
	std::list<uint32_t> ret;
	OT_JSON_getListFromArray(_value, _ix, Uint, ret, return _default);
}

std::list<uint32_t> ot::json::getUIntList(const ConstJsonArray& _value, unsigned int _ix, const std::list<uint32_t>& _default) {
	std::list<uint32_t> ret;
	OT_JSON_getListFromArray(_value, _ix, Uint, ret, return _default);
}

std::list<int64_t> ot::json::getInt64List(const JsonValue& _value, unsigned int _ix, const std::list<int64_t>& _default) {
	std::list<int64_t> ret;
	OT_JSON_getListFromArray(_value, _ix, Int64, ret, return _default);
}

std::list<int64_t> ot::json::getInt64List(const ConstJsonArray& _value, unsigned int _ix, const std::list<int64_t>& _default) {
	std::list<int64_t> ret;
	OT_JSON_getListFromArray(_value, _ix, Int64, ret, return _default);
}

std::list<uint64_t> ot::json::getUInt64List(const JsonValue& _value, unsigned int _ix, const std::list<uint64_t>& _default) {
	std::list<uint64_t> ret;
	OT_JSON_getListFromArray(_value, _ix, Uint64, ret, return _default);
}

std::list<uint64_t> ot::json::getUInt64List(const ConstJsonArray& _value, unsigned int _ix, const std::list<uint64_t>& _default) {
	std::list<uint64_t> ret;
	OT_JSON_getListFromArray(_value, _ix, Uint64, ret, return _default);
}

std::list<std::string> ot::json::getStringList(const JsonValue& _value, unsigned int _ix, const std::list<std::string>& _default) {
	std::list<std::string> ret;
	OT_JSON_getListFromArray(_value, _ix, String, ret, return _default);
}

std::list<std::string> ot::json::getStringList(const ConstJsonArray& _value, unsigned int _ix, const std::list<std::string>& _default) {
	std::list<std::string> ret;
	OT_JSON_getListFromArray(_value, _ix, String, ret, return _default);
}

std::list<ot::ConstJsonObject> ot::json::getObjectList(const JsonValue& _value, unsigned int _ix) {
	std::list<ot::ConstJsonObject> ret;
	OT_JSON_getListFromArray(_value, _ix, Object, ret, return ret);
}

std::list<ot::ConstJsonObject> ot::json::getObjectList(const ConstJsonArray& _value, unsigned int _ix) {
	std::list<ot::ConstJsonObject> ret;
	OT_JSON_getListFromArray(_value, _ix, Object, ret, return ret);
}

std::list<ot::ConstJsonArray> ot::json::getArrayList(const JsonValue& _value, unsigned int _ix) {
	std::list<ot::ConstJsonArray> ret;
	OT_JSON_getListFromArray(_value, _ix, Array, ret, return ret);
}

std::list<ot::ConstJsonArray> ot::json::getArrayList(const ConstJsonArray& _value, unsigned int _ix) {
	std::list<ot::ConstJsonArray> ret;
	OT_JSON_getListFromArray(_value, _ix, Array, ret, return ret);
}

std::vector<int32_t> ot::json::getIntVector(const JsonValue& _value, unsigned int _ix, const std::vector<int32_t>& _default) {
	std::vector<int32_t> ret;
	OT_JSON_getListFromArray(_value, _ix, Int, ret, return _default);
}

std::vector<int32_t> ot::json::getIntVector(const ConstJsonArray& _value, unsigned int _ix, const std::vector<int32_t>& _default) {
	std::vector<int32_t> ret;
	OT_JSON_getListFromArray(_value, _ix, Int, ret, return _default);
}

std::vector<uint32_t> ot::json::getUIntVector(const JsonValue& _value, unsigned int _ix, const std::vector<uint32_t>& _default) {
	std::vector<uint32_t> ret;
	OT_JSON_getListFromArray(_value, _ix, Uint, ret, return _default);
}

std::vector<uint32_t> ot::json::getUIntVector(const ConstJsonArray& _value, unsigned int _ix, const std::vector<uint32_t>& _default) {
	std::vector<uint32_t> ret;
	OT_JSON_getListFromArray(_value, _ix, Uint, ret, return _default);
}

std::vector<int64_t> ot::json::getInt64Vector(const JsonValue& _value, unsigned int _ix, const std::vector<int64_t>& _default) {
	std::vector<int64_t> ret;
	OT_JSON_getListFromArray(_value, _ix, Int64, ret, return _default);
}

std::vector<int64_t> ot::json::getInt64Vector(const ConstJsonArray& _value, unsigned int _ix, const std::vector<int64_t>& _default) {
	std::vector<int64_t> ret;
	OT_JSON_getListFromArray(_value, _ix, Int64, ret, return _default);
}

std::vector<uint64_t> ot::json::getUInt64Vector(const JsonValue& _value, unsigned int _ix, const std::vector<uint64_t>& _default) {
	std::vector<uint64_t> ret;
	OT_JSON_getListFromArray(_value, _ix, Uint64, ret, return _default);
}

std::vector<uint64_t> ot::json::getUInt64Vector(const ConstJsonArray& _value, unsigned int _ix, const std::vector<uint64_t>& _default) {
	std::vector<uint64_t> ret;
	OT_JSON_getListFromArray(_value, _ix, Uint64, ret, return _default);
}

std::vector<std::string> ot::json::getStringVector(const JsonValue& _value, unsigned int _ix, const std::vector<std::string>& _default) {
	std::vector<std::string> ret;
	OT_JSON_getListFromArray(_value, _ix, String, ret, return _default);
}

std::vector<std::string> ot::json::getStringVector(const ConstJsonArray& _value, unsigned int _ix, const std::vector<std::string>& _default) {
	std::vector<std::string> ret;
	OT_JSON_getListFromArray(_value, _ix, String, ret, return _default);
}

std::vector<ot::ConstJsonObject> ot::json::getObjectVector(const JsonValue& _value, unsigned int _ix) {
	std::vector<ot::ConstJsonObject> ret;
	OT_JSON_getListFromArray(_value, _ix, Object, ret, return ret);
}

std::vector<ot::ConstJsonObject> ot::json::getObjectVector(const ConstJsonArray& _value, unsigned int _ix) {
	std::vector<ot::ConstJsonObject> ret;
	OT_JSON_getListFromArray(_value, _ix, Object, ret, return ret);
}

std::vector<ot::ConstJsonArray> ot::json::getArrayVector(const JsonValue& _value, unsigned int _ix) {
	std::vector<ot::ConstJsonArray> ret;
	OT_JSON_getListFromArray(_value, _ix, Array, ret, return ret);
}

std::vector<ot::ConstJsonArray> ot::json::getArrayVector(const ConstJsonArray& _value, unsigned int _ix) {
	std::vector<ot::ConstJsonArray> ret;
	OT_JSON_getListFromArray(_value, _ix, Array, ret, return ret);
}

std::string ot::json::toJson(const JsonValue& _obj) {
	// Create a new JSON document
	JsonDocument doc;
	doc.CopyFrom(_obj, doc.GetAllocator());

	// Create string buffer and writer
	rapidjson::StringBuffer buffer;
	rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
	doc.Accept(writer);

	// Return JSON string
	return std::string(buffer.GetString());
}

std::string ot::json::toJson(const JsonObject& _obj) {
	// Create a new JSON document
	JsonDocument doc;

	// Copy key-value pairs from _obj into the document
	for (auto it = _obj.MemberBegin(); it != _obj.MemberEnd(); ++it) {
		// Copy key
		rapidjson::Value key(it->name, doc.GetAllocator());

		// Deep copy value
		rapidjson::Value value;
		value.CopyFrom(it->value, doc.GetAllocator());

		// Add to document
		doc.AddMember(key, value, doc.GetAllocator());
	}
	// Create string buffer and writer
	rapidjson::StringBuffer buffer;
	rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
	doc.Accept(writer);

	// Return JSON string
	return std::string(buffer.GetString());
}

std::string ot::json::toJson(const ConstJsonObject& _obj) {
	// Create a new JSON document
	JsonDocument doc;

	// Copy key-value pairs from _obj into the document
	for (auto it = _obj.MemberBegin(); it != _obj.MemberEnd(); ++it) {
		// Copy key
		rapidjson::Value key(it->name, doc.GetAllocator());

		// Deep copy value
		rapidjson::Value value;
		value.CopyFrom(it->value, doc.GetAllocator());

		// Add to document
		doc.AddMember(key, value, doc.GetAllocator());
	}
	// Create string buffer and writer
	rapidjson::StringBuffer buffer;
	rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
	doc.Accept(writer);

	// Return JSON string
	return std::string(buffer.GetString());
}

std::string ot::json::toJson(const JsonArray& _arr) {
	// Create a new JSON document
	JsonDocument doc(rapidjson::kArrayType);
	doc.Reserve(_arr.Size(), doc.GetAllocator());

	// Copy key-value pairs from _obj into the document
	for (JsonSizeType i = 0; i < _arr.Size(); i++) {
		// Deep copy value
		rapidjson::Value value;
		value.CopyFrom(_arr[i], doc.GetAllocator());

		// Add to document
		doc.PushBack(value, doc.GetAllocator());
	}
	// Create string buffer and writer
	rapidjson::StringBuffer buffer;
	rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
	doc.Accept(writer);

	// Return JSON string
	return std::string(buffer.GetString());
}

std::string ot::json::toJson(const ConstJsonArray& _arr) {
	// Create a new JSON document
	JsonDocument doc(rapidjson::kArrayType);
	doc.Reserve(_arr.Size(), doc.GetAllocator());

	// Copy key-value pairs from _obj into the document
	for (JsonSizeType i = 0; i < _arr.Size(); i++) {
		// Deep copy value
		rapidjson::Value value;
		value.CopyFrom(_arr[i], doc.GetAllocator());

		// Add to document
		doc.PushBack(value, doc.GetAllocator());
	}
	// Create string buffer and writer
	rapidjson::StringBuffer buffer;
	rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
	doc.Accept(writer);

	// Return JSON string
	return std::string(buffer.GetString());
}

std::string ot::json::toPrettyString(JsonValue& _value)
{
	return toPrettyString(static_cast<const JsonValue&>(_value));
}

std::string ot::json::toPrettyString(const JsonValue& _value)
{
	rapidjson::StringBuffer buffer;
	rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(buffer);  // PrettyWriter = indented JSON
	_value.Accept(writer);

	return std::string(buffer.GetString());
}

void ot::json::mergeObjects(rapidjson::Value& _dstObject, const rapidjson::Value& _srcObject, rapidjson::Document::AllocatorType& _allocator, bool _secureMerge)
{
	for (auto srcIt = _srcObject.MemberBegin(); srcIt != _srcObject.MemberEnd(); ++srcIt)
	{
		auto dstIt = _dstObject.FindMember(srcIt->name);
		if (dstIt != _dstObject.MemberEnd())
		{
			auto sourceType = ot::json::getNormaliseType(srcIt->value);
			auto destType = ot::json::getNormaliseType(dstIt->value);
			if (sourceType!= destType)
			{
				if (_secureMerge) {
					throw ot::GeneralException(("Type conflict in the field: " + std::string(srcIt->name.GetString())).c_str());
				}
				else
				{
					continue;
				}
			}
			if (srcIt->value.IsArray())
			{
				mergeArrays(dstIt->value, srcIt->value,_allocator, _secureMerge);
			}
			else if (srcIt->value.IsObject())
			{
				mergeObjects(dstIt->value, srcIt->value, _allocator);
			}
			else
			{
				dstIt->value.CopyFrom(srcIt->value, _allocator);
			}
		}
		else
		{
			ot::JsonValue value;
			value.CopyFrom(srcIt->value, _allocator);
			const std::string name = srcIt->name.GetString();
			_dstObject.AddMember(ot::JsonString(name,_allocator), value, _allocator);
		}
	}

}

void ot::json::mergeArrays(rapidjson::Value& _dstArray, const rapidjson::Value& _srcArray, rapidjson::Document::AllocatorType& _allocator, bool _secureMerge)
{
	if (_dstArray.GetType() != _srcArray.GetType()||!_dstArray.IsArray())
	{
		if (_secureMerge) {
			throw ot::GeneralException("Failed array merge");
		}
		else
		{
			return;
		}
	}
	auto destArray = _dstArray.GetArray();
	for (auto arrayIt = _srcArray.GetArray().Begin(); arrayIt != _srcArray.GetArray().End(); ++arrayIt)
	{
		ot::JsonValue arrayEntry;
		arrayEntry.CopyFrom(*arrayIt, _allocator);
		destArray.PushBack(arrayEntry, _allocator);
	}
}

rapidjson::Type ot::json::getNormaliseType(const rapidjson::Value& _v)
{
	return _v.IsBool() ? rapidjson::kTrueType : _v.GetType();
}

bool ot::json::isOfType(const JsonValue& _value, const std::string& _typeName)
{
	if (ot::TypeNames::getBoolTypeName() == _typeName)
	{
		return _value.IsBool();
	}
	else if (ot::TypeNames::getCharTypeName() == _typeName)
	{
		return _value.IsString() && _value.GetStringLength() == 1;
	}
	else if (ot::TypeNames::getDateTimeTypeName() == _typeName)
	{
		return _value.IsInt64();
	}
	else if (ot::TypeNames::getDoubleTypeName() == _typeName)
	{
		return _value.IsDouble();
	}
	else if (ot::TypeNames::getFloatTypeName() == _typeName)
	{
		return _value.IsFloat();
	}
	else if (ot::TypeNames::getInt32TypeName() == _typeName)
	{
		return _value.IsInt();
	}
	else if (ot::TypeNames::getInt64TypeName() == _typeName)
	{
		return _value.IsInt64();
	}
	else if (ot::TypeNames::getStringTypeName() == _typeName)
	{
		return _value.IsString();
	}
	else if (ot::ComplexNumbers::getTypeName() == _typeName)
	{
		return _value.IsArray() && _value.Size() == 2;
	}
	else
	{
		throw ot::GeneralException(("Unknown type name: " + _typeName).c_str());
	}
}


std::string ot::json::getTypeName(const JsonValue& _value)
{
	if(_value.IsBool())
	{
		return ot::TypeNames::getBoolTypeName();
	}
	else if(_value.IsString())
	{
		return ot::TypeNames::getStringTypeName();
	}
	else if(_value.IsInt())
	{
		return ot::TypeNames::getInt32TypeName();
	}
	else if(_value.IsInt64())
	{
		return ot::TypeNames::getInt64TypeName();
	}
	else if(_value.IsFloat())
	{
		return ot::TypeNames::getFloatTypeName();
	}
	else if(_value.IsDouble())
	{
		return ot::TypeNames::getDoubleTypeName();
	}
	else if(_value.IsObject())
	{
		return "Object";
	}
	else if(_value.IsArray())
	{
		return "Array";
	}
	else if(_value.IsNull())
	{
		return "Null";
	}
	else
	{
		throw ot::GeneralException("Unknown JSON value type");
	}
}

