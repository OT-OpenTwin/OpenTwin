// @otlicense
// File: TestStruct.h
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




// This is the Python object in memory
typedef struct {
    PyObject_HEAD          // Mandatory - ref count + type pointer (no semicolon!)
    PyObject* name;        // Python str object
    double    value;       // Plain C double - stored directly
    int       count;       // Plain C int
} TestStruct;

// Strings must be heap-allocated Python objects so the GC can track them. Scalars (int, double, float) can be stored as raw C types directly in the struct - Python wraps them on read via PyMemberDef

// -- Type object - defined in TestStruct.cpp, declared here for registration -
extern PyTypeObject TestStructType;
// -- Factory - declared here so OT_* functions in other .cpp files can call it
bool TestStruct_registerType(PyObject* module);
// Factory to create such an object
PyObject* TestStruct_create(const char* name, double value, int count);

