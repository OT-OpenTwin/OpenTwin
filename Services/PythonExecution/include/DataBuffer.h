// @otlicense
// File: DataBuffer.h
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
#include <list>
#include <optional>
#include <map>

#include "OTCore/Variable/Variable.h"
#include "OTCore/ReturnValues.h"
#include "OTCore/Pipeline/PipelineData.h"
#include "PythonObjectWrapper/CPythonObject.h"

class DataBuffer {
public:
	static DataBuffer& instance(void);

	void addNewPortData(const std::string& _portName, const ot::ConstJsonObject& _payload);
	void overridePortData(const std::string& _portName, const std::string& _serialisedData, const std::optional<std::string>& _type = std::nullopt);
	void overridePortData(const std::string& _portName, ot::PipelineData&& _data);
	void overridePortMetaData(const std::string& _portName, const std::string& _serialisedMetaData);

	void clearData();
	PyObject* getPortData(const std::string& _portName);
	PyObject* getPortMetaData(const std::string& _portName);
	const ot::JsonValue* findPortMetadata(const std::string &_portName);
	const ot::JsonValue* findPortData(const std::string &_portName);
	const ot::PipelineData* findPipelineData(const std::string& _portName) const;


	void addModifiedPortDataToJson(ot::JsonDocument& _document) const;
	void addReturnData(const std::string& _scriptName,const std::string& _returnData);
	std::map<std::string, ot::JsonDocument>& getReturnDataByScriptName() { return m_returnDataByScriptName; }

private:
	struct PortData
	{
		ot::PipelineData m_data;
		bool m_modified = false;
	};

	std::map<std::string, PortData> m_portData;
	std::map<std::string,ot::JsonDocument> m_returnDataByScriptName;
};
