// @otlicense
// File: PropertyPythonObjectConverter.h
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

#include "OTModelEntities/Properties/EntityPropertiesItems.h"
#include "PythonObjectWrapper/CPythonObjectNew.h"

//! @brief Class that converts a property value into a PythonObject and viceversa.
class PropertyPythonObjectConverter
{
public:
	PropertyPythonObjectConverter(EntityPropertiesBase* property);
	PyObject* GetValue();
	void SetValue(const CPythonObject& cpythonObject);

private:
	EntityPropertiesDouble* _propertyDouble = nullptr;
	EntityPropertiesInteger* _propertyInt32 = nullptr;
	EntityPropertiesBoolean* _propertyBool = nullptr;
	EntityPropertiesString* _propertyString = nullptr;
	EntityPropertiesSelection* _propertySelection = nullptr;
	EntityPropertiesEntityList* _propertyEntityList = nullptr;
};