// @otlicense
// File: PythonStructUnitDimension.cpp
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

#include "Python classes/PythonStructUnitDimension.h"

// -- Getters ----------------------------------------------------------------

#define OT_UNITDIM_GETTER(field)                                                                    \
	static PyObject *PythonStructUnitDimension_get_##field(PythonStructUnitDimension *self, void *) \
	{                                                                                               \
		return PyLong_FromLong(self->m_##field);                                                    \
	}

OT_UNITDIM_GETTER(mass)
OT_UNITDIM_GETTER(length)
OT_UNITDIM_GETTER(time)
OT_UNITDIM_GETTER(current)
OT_UNITDIM_GETTER(temperature)
OT_UNITDIM_GETTER(amount)
OT_UNITDIM_GETTER(intensity)
OT_UNITDIM_GETTER(angle)

#undef OT_UNITDIM_GETTER

// -- GetSet table -----------------------------------------------------------

static PyGetSetDef PythonStructUnitDimension_getsetters[] = {
    {"mass", (getter)PythonStructUnitDimension_get_mass, nullptr, "Mass exponent", nullptr},
    {"length", (getter)PythonStructUnitDimension_get_length, nullptr, "Length exponent", nullptr},
    {"time", (getter)PythonStructUnitDimension_get_time, nullptr, "Time exponent", nullptr},
    {"current", (getter)PythonStructUnitDimension_get_current, nullptr, "Electric current exponent", nullptr},
    {"temperature", (getter)PythonStructUnitDimension_get_temperature, nullptr, "Temperature exponent", nullptr},
    {"amount", (getter)PythonStructUnitDimension_get_amount, nullptr, "Amount of substance exponent", nullptr},
    {"intensity", (getter)PythonStructUnitDimension_get_intensity, nullptr, "Luminous intensity exponent", nullptr},
    {"angle", (getter)PythonStructUnitDimension_get_angle, nullptr, "Angle exponent", nullptr},
    {nullptr}};

// -- Methods table ----------------------------------------------------------

static PyMethodDef PythonStructUnitDimension_methods[] = {
    {nullptr}};

// -- Lifecycle --------------------------------------------------------------

static void PythonStructUnitDimension_dealloc(PythonStructUnitDimension *self)
{
	Py_TYPE(self)->tp_free((PyObject *)self);
}

// Allows Python-side construction: UnitDimension(mass=1, length=2, ...)
static int PythonStructUnitDimension_init(PythonStructUnitDimension *self, PyObject *args, PyObject *kwargs)
{
	static const char *kwlist[] = {"mass", "length", "time", "current",
	                               "temperature", "amount", "intensity", "angle", nullptr};
	self->m_mass = self->m_length = self->m_time = self->m_current = 0;
	self->m_temperature = self->m_amount = self->m_intensity = self->m_angle = 0;

	return PyArg_ParseTupleAndKeywords(args, kwargs, "|iiiiiiii", const_cast<char **>(kwlist),
	                                   &self->m_mass, &self->m_length, &self->m_time, &self->m_current,
	                                   &self->m_temperature, &self->m_amount, &self->m_intensity, &self->m_angle)
	           ? 0
	           : -1;
}

static PyObject *PythonStructUnitDimension_repr(PythonStructUnitDimension *self)
{
	return PyUnicode_FromFormat(
	    "UnitDimension(mass=%d, length=%d, time=%d, current=%d, "
	    "temperature=%d, amount=%d, intensity=%d, angle=%d)",
	    self->m_mass, self->m_length, self->m_time, self->m_current,
	    self->m_temperature, self->m_amount, self->m_intensity, self->m_angle);
}

static PyObject *PythonStructUnitDimension_richcompare(PyObject *a, PyObject *b, int op)
{
	if ((op != Py_EQ && op != Py_NE) ||
	    !PyObject_TypeCheck(a, &PythonStructUnitDimensionType) ||
	    !PyObject_TypeCheck(b, &PythonStructUnitDimensionType))
	{
		Py_RETURN_NOTIMPLEMENTED;
	}
	auto *x = (PythonStructUnitDimension *)a;
	auto *y = (PythonStructUnitDimension *)b;
	bool eq = x->m_mass == y->m_mass && x->m_length == y->m_length && x->m_time == y->m_time &&
	          x->m_current == y->m_current && x->m_temperature == y->m_temperature &&
	          x->m_amount == y->m_amount && x->m_intensity == y->m_intensity &&
	          x->m_angle == y->m_angle;
	return PyBool_FromLong((op == Py_EQ) ? eq : !eq);
}

// -- Type object ------------------------------------------------------------

PyTypeObject PythonStructUnitDimensionType = {PyVarObject_HEAD_INIT(NULL, 0)};

// -- Registration -----------------------------------------------------------

bool PythonStructUnitDimension_registerType(PyObject *module)
{
	PythonStructUnitDimensionType.tp_name = "OpenTwin.UnitDimension";
	PythonStructUnitDimensionType.tp_doc = "Physical unit dimension as integer exponents: mass, length, time, current, "
	                                       "temperature, amount, intensity, angle.";
	PythonStructUnitDimensionType.tp_basicsize = sizeof(PythonStructUnitDimension);
	PythonStructUnitDimensionType.tp_itemsize = 0;
	PythonStructUnitDimensionType.tp_flags = Py_TPFLAGS_DEFAULT;
	PythonStructUnitDimensionType.tp_new = PyType_GenericNew;
	PythonStructUnitDimensionType.tp_init = (initproc)PythonStructUnitDimension_init;
	PythonStructUnitDimensionType.tp_dealloc = (destructor)PythonStructUnitDimension_dealloc;
	PythonStructUnitDimensionType.tp_repr = (reprfunc)PythonStructUnitDimension_repr;
	PythonStructUnitDimensionType.tp_richcompare = PythonStructUnitDimension_richcompare;
	PythonStructUnitDimensionType.tp_getset = PythonStructUnitDimension_getsetters;
	PythonStructUnitDimensionType.tp_methods = PythonStructUnitDimension_methods;

	if (PyType_Ready(&PythonStructUnitDimensionType) < 0)
		return false;

	if (PyModule_AddObjectRef(module, "UnitDimension", (PyObject *)&PythonStructUnitDimensionType) < 0)
		return false;
	return true;
}

PyObject *PythonStructUnitDimension_create(int _mass, int _length, int _time, int _current,
                                           int _temperature, int _amount, int _intensity, int _angle)
{
	if (!PythonStructUnitDimensionType.tp_alloc)
	{
		PyErr_SetString(PyExc_RuntimeError,
		                "PythonStructUnitDimensionType is not initialized - was registerType called?");
		return nullptr;
	}

	PythonStructUnitDimension *obj =
	    (PythonStructUnitDimension *)PythonStructUnitDimensionType.tp_alloc(&PythonStructUnitDimensionType, 0);
	if (!obj)
		return nullptr;

	obj->m_mass = _mass;
	obj->m_length = _length;
	obj->m_time = _time;
	obj->m_current = _current;
	obj->m_temperature = _temperature;
	obj->m_amount = _amount;
	obj->m_intensity = _intensity;
	obj->m_angle = _angle;

	return (PyObject *)obj;
}