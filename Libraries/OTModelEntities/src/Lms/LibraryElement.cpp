// @otlicense
// File: LibraryElement.cpp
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

#include "OTModelEntities/Lms/LibraryElement.h"
#include "OTCore/Logging/Logger.h"

bool ot::LibraryElement::operator==(const LibraryElement& _other) const {
    return m_name == _other.m_name &&
           m_version == _other.m_version &&
           m_fileName == _other.m_fileName &&
           m_hash == _other.m_hash &&
           m_data == _other.m_data &&
           m_requestingEntityID == _other.m_requestingEntityID &&
           m_collectionName == _other.m_collectionName &&
           m_callBackService == _other.m_callBackService &&
           m_className == _other.m_className &&
           m_newEntityFolder == _other.m_newEntityFolder &&
           m_propertyName == _other.m_propertyName &&
           m_libraryElementID == _other.m_libraryElementID &&
           m_metaData == _other.m_metaData &&
           m_additionalInfos == _other.m_additionalInfos;
}

bool ot::LibraryElement::isSameContent(const LibraryElement& _other) const {
    return m_name == _other.m_name &&
        m_hash == _other.m_hash &&
        getMetaDataValue("Description") == _other.getMetaDataValue("Description");
}

bool ot::LibraryElement::isSameElement(const LibraryElement& _other) const {
    return isSameContent(_other) &&
        getAdditionalInfoValue("DependencyID") == _other.getAdditionalInfoValue("DependencyID");
}

std::string ot::LibraryElement::getMetaDataValue(const std::string& _key) const {
    auto it = m_metaData.find(_key);
    if (it != m_metaData.end()) {
        return it->second;
    }
    return "";
}

std::string ot::LibraryElement::getAdditionalInfoValue(const std::string& _key) const {
    auto it = m_additionalInfos.find(_key);
    if (it != m_additionalInfos.end()) {
        return it->second;
    }
    return "";
}

void ot::LibraryElement::addToJsonObject(ot::JsonValue& _object, ot::JsonAllocator& _allocator) const {
    // Basic information
    _object.AddMember("Name", ot::JsonString(m_name, _allocator), _allocator);
    _object.AddMember("Version", m_version, _allocator);

    // Origin information
    _object.AddMember("FileName", ot::JsonString(m_fileName, _allocator), _allocator);
    _object.AddMember("Hash", ot::JsonString(m_hash, _allocator), _allocator);

    // Model data
    _object.AddMember("Data", ot::JsonString(m_data, _allocator), _allocator);

    _object.AddMember("RequestingEntityID", m_requestingEntityID, _allocator);
    _object.AddMember("CollectionName", ot::JsonString(m_collectionName, _allocator), _allocator);

    _object.AddMember("EntityType", ot::JsonString(m_className, _allocator), _allocator);
    _object.AddMember("NewEntityFolder", ot::JsonString(m_newEntityFolder, _allocator), _allocator);
    _object.AddMember("CallbackService", ot::JsonString(m_callBackService, _allocator), _allocator);
    _object.AddMember("PropertyName", ot::JsonString(m_propertyName, _allocator), _allocator);

	_object.AddMember("LibraryElementID", m_libraryElementID, _allocator);

    // Serialize metadata
    ot::JsonObject metaDataObj;
    for (const auto& pair : m_metaData) {
        metaDataObj.AddMember(
            ot::JsonString(pair.first, _allocator),
            ot::JsonString(pair.second, _allocator),
            _allocator
        );
    }
    _object.AddMember("MetaData", metaDataObj, _allocator);

    // Serialize additional infos
    ot::JsonObject additionalInfosObj;
    for (const auto& pair : m_additionalInfos) {
        additionalInfosObj.AddMember(
            ot::JsonString(pair.first, _allocator),
            ot::JsonString(pair.second, _allocator),
            _allocator
        );
    }
    _object.AddMember("AdditionalInfos", additionalInfosObj, _allocator);
}

void ot::LibraryElement::setFromJsonObject(const ot::ConstJsonObject& _object) {
    // Basic information
    if (_object.HasMember("Name")) {
        m_name = ot::json::getString(_object, "Name");
    } else {
        m_name = "";
    }

    if (_object.HasMember("Version")) {
        m_version = ot::json::getInt64(_object, "Version");
    }

    if(_object.HasMember("LibraryElementID")) {
        m_libraryElementID = ot::json::getUInt64(_object, "LibraryElementID");
    }
    else {
		m_libraryElementID = ot::invalidUID;
    }

    // Origin information
    if (_object.HasMember("FileName")) {
        m_fileName = ot::json::getString(_object, "FileName");
    } else {
        m_fileName = "";
    }

    if (_object.HasMember("Hash")) {
        m_hash = ot::json::getString(_object, "Hash");
    } else {
        m_hash = "";
    }

    // Model data
    if (_object.HasMember("Data")) {
        m_data = ot::json::getString(_object, "Data");
    } else {
        m_data = "";
    }

    // Import context
    if (_object.HasMember("RequestingEntityID")) {
        m_requestingEntityID = ot::json::getUInt64(_object, "RequestingEntityID");
    }
    else {
        m_requestingEntityID = ot::invalidUID;
    }

    if (_object.HasMember("CollectionName")) {
        m_collectionName = ot::json::getString(_object, "CollectionName");
    } else {
        m_collectionName = "";
    }

    if (_object.HasMember("CallbackService")) {
        m_callBackService = ot::json::getString(_object, "CallbackService");
    } else {
        m_callBackService = "";
    }

    if (_object.HasMember("EntityType")) {
        m_className = ot::json::getString(_object, "EntityType");
    } else {
        m_className = "";
    }

    if (_object.HasMember("NewEntityFolder")) {
        m_newEntityFolder = ot::json::getString(_object, "NewEntityFolder");
    } else {
        m_newEntityFolder = "";
    }

    if (_object.HasMember("PropertyName")) {
        m_propertyName = ot::json::getString(_object, "PropertyName");
    } else {
        m_propertyName = "";
    }


    m_metaData.clear();
    if (_object.HasMember("MetaData")) {    
        ot::ConstJsonObject metaDataObj = ot::json::getObject(_object, "MetaData");
        for (auto it = metaDataObj.MemberBegin(); it != metaDataObj.MemberEnd(); ++it) {
            if (it->name.IsString() && it->value.IsString()) {
                std::string key = it->name.GetString();
                std::string value = it->value.GetString();
                m_metaData[key] = value;
            }
        }
    }

    // Deserialize additional infos - with protection against invalid objects
    m_additionalInfos.clear();
    if (_object.HasMember("AdditionalInfos")) {
        ot::ConstJsonObject additionalInfosObj = ot::json::getObject(_object, "AdditionalInfos");
        for (auto it = additionalInfosObj.MemberBegin(); it != additionalInfosObj.MemberEnd(); ++it) {
            if (it->name.IsString() && it->value.IsString()) {
                std::string key = it->name.GetString();
                std::string value = it->value.GetString();
                m_additionalInfos[key] = value;
            }
        }
    }
}

bool ot::LibraryElement::deserializeCallbackInfoFromAdditionalInfo(const std::string& _additionalInfo) {
 

    if (_additionalInfo.empty()) {
        return false;
    }

    ot::JsonDocument doc;
    if (!doc.fromJson(_additionalInfo)) {
        return false;
    }

    if (!doc.HasMember("CallbackService") || !doc.HasMember("EntityType") || !doc.HasMember("NewEntityFolder")) {
        return false;
    }

    m_callBackService = ot::json::getString(doc, "CallbackService");
    m_className =ot::json::getString(doc, "EntityType");
    m_newEntityFolder = ot::json::getString(doc, "NewEntityFolder");

    return true;
   
}

ot::LibraryElement ot::LibraryElement::fromJson(const std::string& _jsonString) {
    ot::LibraryElement result;

    try {
        ot::JsonDocument doc;
        if (!doc.fromJson(_jsonString.c_str())) {
            return result;
        }

        // Support single object
        if (doc.IsObject()) {
            result.setFromJsonObject(doc.getConstObject());
        }
    }
    catch (const std::exception& _e) {
        OT_LOG_E("Failed to deserialize LibraryElement from JSON: " + std::string(_e.what()));
    }
    return result;
}