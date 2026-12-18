// @otlicense
// File: PythonStructUnitDimension.h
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

typedef struct
{
	PyObject_HEAD int m_mass;
	int m_length;
	int m_time;
	int m_current;
	int m_temperature;
	int m_amount;
	int m_intensity;
	int m_angle;
} PythonStructUnitDimension;

extern PyTypeObject PythonStructUnitDimensionType;

bool PythonStructUnitDimension_registerType(PyObject *module);
PyObject *PythonStructUnitDimension_create(int _mass, int _length, int _time, int _current,
                                           int _temperature, int _amount, int _intensity, int _angle);