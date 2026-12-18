// @otlicense
// File: PythonStructDatasetInfo.h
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
#include <Python.h>
#include "Python classes/DatasetInfoData.h"
struct PythonStructDatasetInfo
{
	PyObject_HEAD
	DatasetInfoData m_datasetInfo;
};

extern PyTypeObject PythonStructDatasetInfoType;

bool PythonStructDatasetInfo_registerType(PyObject *module);
PyObject *PythonStructDatasetInfo_create(const DatasetInfoData& _datasetInfoData);
DatasetInfoData *PythonStructDatasetInfo_getData(PyObject *_obj);
