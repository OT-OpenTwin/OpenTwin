// @otlicense
// File: DataBuffer.cpp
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

#include "DataBuffer.h"
#include "OTCore/Logging/Logger.h"
#include "PythonObjectBuilder.h"

DataBuffer& DataBuffer::instance(void) {
	static DataBuffer g_instance;
	return g_instance;
}

void DataBuffer::addNewPortData(const std::string& _portName, const ot::ConstJsonObject& _payload)
{
	ot::PipelineData data;
	data.setFromJsonObject(_payload);
	m_portData.emplace(_portName, PortData{std::move(data), false});
}

void DataBuffer::overridePortData(const std::string& _portName, const std::string& _serialisedData, const std::optional<std::string>& _type)
{
	ot::JsonDocument data;
	// Port data may be a JSON scalar as well as an object or array.
	data.Parse(_serialisedData.c_str());
	if (data.HasParseError())
		throw std::invalid_argument("Invalid JSON data on port " + _portName + ".");

	auto port = m_portData.find(_portName);
	if (port == m_portData.end())
	{
		ot::PipelineData payload;
		payload.setData(data, _type.value_or(ot::PipelineData::ResultData));
		overridePortData(_portName, std::move(payload));
	}
	else
	{
		port->second.m_data.setData(data, _type.value_or(port->second.m_data.getType()));
		port->second.m_modified = true;
	}
}

void DataBuffer::overridePortData(const std::string& _portName, ot::PipelineData&& _data)
{
	m_portData.insert_or_assign(_portName, PortData{std::move(_data), true});
}

void DataBuffer::overridePortMetaData(const std::string& _portName, const std::string& _serialisedMetaData)
{
	ot::JsonDocument metadata;
	if (!metadata.fromJson(_serialisedMetaData) || !metadata.IsObject())
		throw std::invalid_argument("Invalid JSON metadata on port " + _portName + ".");

	auto& port = m_portData[_portName];
	port.m_data.setMetadata(metadata);
	port.m_modified = true;
}

void DataBuffer::clearData()
{
	m_portData.clear();
}

PyObject* DataBuffer::getPortData(const std::string& _portName)
{
	
	PythonObjectBuilder builder;
	const ot::JsonValue *data = findPortData(_portName);
	if (data!= nullptr) 
	{
		CPythonObjectNew pObject = builder.setString(ot::json::toJson(*data));
		return pObject.release();
	}
	else {
		throw std::exception(("Python script tried to get data from a unknown port: " + _portName).c_str());
		return nullptr;
	}
}

PyObject* DataBuffer::getPortMetaData(const std::string& _portName)
{	
	PythonObjectBuilder builder;
	const ot::JsonValue* metadata = findPortMetadata(_portName);
	if (metadata != nullptr) 
	{
		CPythonObjectNew pObject = builder.setString(ot::json::toJson(*metadata));
		return pObject.release();
	}
	else {
		throw std::exception(("Python script tried to get metadata from a unknown port: " + _portName).c_str());
		return nullptr;
	}
}

const ot::PipelineData* DataBuffer::findPipelineData(const std::string& _portName) const
{
	auto port = m_portData.find(_portName);
	return port != m_portData.end() ? &port->second.m_data : nullptr;
}

const ot::JsonValue* DataBuffer::findPortMetadata(const std::string& _portName)
{
	const auto* payload = findPipelineData(_portName);
	return payload ? &payload->getMetadata() : nullptr;
}

const ot::JsonValue* DataBuffer::findPortData(const std::string& _portName)
{
	const auto* payload = findPipelineData(_portName);
	return payload ? &payload->getData() : nullptr;
}

void DataBuffer::addModifiedPortDataToJson(ot::JsonDocument& _document) const
{
	auto& allocator = _document.GetAllocator();
	for (const auto& [name, port] : m_portData)
	{
		if (port.m_modified)
		{
			ot::JsonObject payload;
			port.m_data.addToJsonObject(payload, allocator);
			_document.AddMember(ot::JsonString(name, allocator), payload, allocator);
		}
	}
}

void DataBuffer::addReturnData(const std::string& _scriptName, const std::string& _returnData)
{
	ot::JsonDocument doc;
	doc.fromJson(_returnData);
	m_returnDataByScriptName[_scriptName] =std::move(doc);
}


