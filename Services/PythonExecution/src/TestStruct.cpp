// @otlicense
// File: TestStruct.cpp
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

#include "PythonObjectWrapper/CPythonObjectNew.h"
#include "TestStruct.h"


// PyVarObject_HEAD_INIT(NULL, 0) is a macro that expands to the first few mandatory fields of any Python object - the reference count, the type pointer, 
// and the variable size.Every PyTypeObject must start with these three values, and they cannot be zero - initialized with a plain = {} 
// because PyType_Ready() uses them internally before it fills in the rest.
PyTypeObject TestStructType = { PyVarObject_HEAD_INIT(NULL, 0) };

// Getter
static PyObject* TestStruct_get_name(TestStruct* self, void*)
{
    return Py_NewRef(self->name);
}

static PyObject* TestStruct_get_value(TestStruct* self, void*)
{
    return PyFloat_FromDouble(self->value);
}

static PyObject* TestStruct_get_count(TestStruct* self, void*)
{
    return PyLong_FromLong(self->count);
}

static void TestStruct_dealloc(TestStruct* self)
{
    Py_CLEAR(self->name);
    Py_TYPE(self)->tp_free((PyObject*)self);      // Free the struct allocation
}

static PyGetSetDef TestStruct_getsetters[] = {
    {"name",  (getter)TestStruct_get_name,  nullptr, "Port name",  nullptr},
    {"value", (getter)TestStruct_get_value, nullptr, "Port value", nullptr},
    {"count", (getter)TestStruct_get_count, nullptr, "Port count", nullptr},
    {NULL}
};

static PyObject* TestStruct_repr(TestStruct* self)
{
    CPythonObjectNew pyValue(PyFloat_FromDouble(self->value));
    if (!pyValue) return nullptr;
    return PyUnicode_FromFormat(
        "TestStruct(name=%U, value=%R, count=%d)",
        self->name, static_cast<PyObject*>(pyValue), self->count
    );
}

static PyMethodDef TestStruct_methods[] = {
    // {"method_name", (PyCFunction)fn, METH_NOARGS, "docstring"},
    {NULL}   // Sentinel - required even when empty
};

PyObject* TestStruct_create(const char* name, double value, int count)
{
    CPythonObjectNew object(TestStructType.tp_alloc(&TestStructType, 0));
    if (!object) return nullptr;
    auto* obj = reinterpret_cast<TestStruct*>(static_cast<PyObject*>(object));

    obj->name = PyUnicode_FromString(name);
    if (!obj->name) return nullptr;
    obj->value = value;
    obj->count = count;
    return object.release();
}


bool TestStruct_registerType(PyObject* module)
{
    // Fill only the fields you care about
    TestStructType.tp_name = "OpenTwin.TestStruct";
    TestStructType.tp_doc = "A test struct.";
    TestStructType.tp_basicsize = sizeof(TestStruct);
    TestStructType.tp_flags = Py_TPFLAGS_DEFAULT;
    TestStructType.tp_new = PyType_GenericNew;
    TestStructType.tp_dealloc = (destructor)TestStruct_dealloc;
    TestStructType.tp_repr = (reprfunc)TestStruct_repr;
    TestStructType.tp_getset = TestStruct_getsetters;
    TestStructType.tp_methods = TestStruct_methods;

    if (PyType_Ready(&TestStructType) < 0)
        return false;

    if (PyModule_AddObjectRef(module, "TestStruct", (PyObject*)&TestStructType) < 0)
        return false;
    return true;
}
