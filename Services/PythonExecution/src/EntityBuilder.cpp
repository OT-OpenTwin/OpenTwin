// @otlicense
// File: EntityBuilder.cpp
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
#include "EntityBuilder.h"

// -- Type object ------------------------------------------------------------

PyTypeObject EntityBuilderType = { PyVarObject_HEAD_INIT(NULL, 0) };


// -- Getters ----------------------------------------------------------------

static PyObject* EntityBuilder_get_name(EntityBuilder* self, void*)
{
    return Py_NewRef(self->m_name);
}

static PyObject* EntityBuilder_get_entityType(EntityBuilder* self, void*)
{
    return Py_NewRef(self->m_entityType);
}

static PyObject* EntityBuilder_get_data(EntityBuilder* self, void*)
{
    return Py_NewRef(self->m_data);
}

// -- Setters ----------------------------------------------------------------
// Builder pattern - setters return the object itself for chaining (see below)

static int EntityBuilder_set_name(EntityBuilder* self, PyObject* value, void*)
{
    if (!value || !PyUnicode_Check(value))
    {
        PyErr_SetString(PyExc_TypeError, "name must be a string");
        return -1;  // -1 signals failure for setters
    }
    Py_XSETREF(self->m_name, Py_NewRef(value));
    return 0;  // 0 signals success
}

static int EntityBuilder_set_entityType(EntityBuilder* self, PyObject* value, void*)
{
    if (!value || !PyUnicode_Check(value))
    {
        PyErr_SetString(PyExc_TypeError, "entityType must be a string");
        return -1;
    }
    Py_XSETREF(self->m_entityType, Py_NewRef(value));
    return 0;
}

static int EntityBuilder_set_data(EntityBuilder* self, PyObject* value, void*)
{
    // Accept dict or None - reject everything else
    if (!value || (value != Py_None && !PyDict_Check(value)))
    {
        PyErr_SetString(PyExc_TypeError, "data must be a dict or None");
        return -1;
    }
    Py_XSETREF(self->m_data, Py_NewRef(value));
    return 0;
}

// -- GetSet table -----------------------------------------------------------

static PyGetSetDef EntityBuilder_getsetters[] = {
    {"name",       (getter)EntityBuilder_get_name,       (setter)EntityBuilder_set_name,       "Entity name",       nullptr},
    {"entityType", (getter)EntityBuilder_get_entityType, (setter)EntityBuilder_set_entityType, "Entity type",       nullptr},
    {"data",       (getter)EntityBuilder_get_data,       (setter)EntityBuilder_set_data,       "Entity data",       nullptr},
    {NULL}
};

// -- Build method -----------------------------------------------------------

std::map<std::string, std::string> externalToInternalTypes = { {"Curve","EntityResult1DCurve"}, {"Plot","EntityResult1DPlot"}, {"3DResults","EntityResult3D"} };

static PyObject* EntityBuilder_build(EntityBuilder* self, PyObject* Py_UNUSED(ignored))
{
    const char* name = PyUnicode_AsUTF8(self->m_name);
    const char* entityType = PyUnicode_AsUTF8(self->m_entityType);

    if (!name || !entityType)
    {
        PyErr_SetString(PyExc_ValueError, "name and entityType must be set before calling build()");
        return nullptr;
    }

    // Extract individual keys from the data dict if present
    //const char* resolution = nullptr;
    //if (self->m_data && self->m_data != Py_None)
    //{
    //    PyObject* pyResolution = PyDict_GetItemString(self->m_data, "resolution");
    //    if (pyResolution)
    //        resolution = PyUnicode_AsUTF8(pyResolution);  // if stored as string
    //}

    //bool success = YourCppBuilder::build(name, entityType, resolution);
    //if (!success)
    //{
    //    PyErr_Format(PyExc_RuntimeError,
    //        "build() failed for entity '%s' of type '%s'", name, entityType);
    //    return nullptr;
    //}

    Py_RETURN_NONE;
}

// -- Methods table ----------------------------------------------------------

static PyMethodDef EntityBuilder_methods[] = {
    {"build", (PyCFunction)EntityBuilder_build, METH_NOARGS, "Build the entity in OpenTwin."},
    {NULL}
};

// -- Lifecycle --------------------------------------------------------------

static void EntityBuilder_dealloc(EntityBuilder* self)
{
    Py_CLEAR(self->m_name);
    Py_CLEAR(self->m_entityType);
    Py_CLEAR(self->m_data);
    Py_TYPE(self)->tp_free((PyObject*)self);
}

static PyObject* EntityBuilder_repr(EntityBuilder* self)
{
    return PyUnicode_FromFormat(
        "EntityDescription(name=%U, entityType=%U, data=%R)",
        self->m_name, self->m_entityType, self->m_data
    );
}



static int EntityBuilder_init(EntityBuilder* self, PyObject* args, PyObject* kwargs)
{
    const char* name = nullptr;
    const char* entityType = nullptr;
    PyObject* data = Py_None;  // PyObject* instead of const char*

    static const char* kwlist[] = { "name", "entityType", "data", nullptr };

    // "ss|O" - two required strings, one optional Python object
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ss|O",
        const_cast<char**>(kwlist),
        &name, &entityType, &data))
        return -1;

    // Validate the optional data argument
    if (data != Py_None && !PyDict_Check(data))
    {
        PyErr_SetString(PyExc_TypeError, "data must be a dict or None");
        return -1;
    }

    CPythonObjectNew pyName(PyUnicode_FromString(name));
    if (!pyName)
        return -1;
    CPythonObjectNew pyEntityType(PyUnicode_FromString(entityType));
    if (!pyEntityType)
        return -1;

    Py_XSETREF(self->m_name, pyName.release());
    Py_XSETREF(self->m_entityType, pyEntityType.release());
    Py_XSETREF(self->m_data, Py_NewRef(data));

    return 0;
}


// -- Registration -----------------------------------------------------------

bool EntityBuilder_registerType(PyObject* module)
{
    EntityBuilderType.tp_name = "OpenTwin.EntityBuilder";
    EntityBuilderType.tp_doc = "Builder for OpenTwin entities.";
    EntityBuilderType.tp_basicsize = sizeof(EntityBuilder);
    EntityBuilderType.tp_itemsize = 0;
    EntityBuilderType.tp_flags = Py_TPFLAGS_DEFAULT;
    EntityBuilderType.tp_new = PyType_GenericNew;
    EntityBuilderType.tp_dealloc = (destructor)EntityBuilder_dealloc;
    EntityBuilderType.tp_repr = (reprfunc)EntityBuilder_repr;
    EntityBuilderType.tp_getset = EntityBuilder_getsetters;
    EntityBuilderType.tp_methods = EntityBuilder_methods;
    EntityBuilderType.tp_init = (initproc)EntityBuilder_init;
    if (PyType_Ready(&EntityBuilderType) < 0)
        return false;

    if (PyModule_AddObjectRef(module, "EntityBuilder", (PyObject*)&EntityBuilderType) < 0)
        return false;
    return true;
}

