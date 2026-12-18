// @otlicense
// File: PythonStructDatasetInfo.cpp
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

#include "Python classes/PythonStructDatasetInfo.h"
#include "PythonObjectBuilder.h"

// -- Getters ----------------------------------------------------------------
//OT_DATASETINFO_GETTER(m_quantityUnit, quantity_unit)
//OT_DATASETINFO_GETTER(m_dependingParameter, depending_parameter)
//OT_DATASETINFO_GETTER(m_dependingParameterUnits, depending_parameter_units)

#undef OT_DATASETINFO_GETTER

static PyObject *getSeriesName(PythonStructDatasetInfo *self, void *)
{
	PythonObjectBuilder builder;
	CPythonObjectNew seriesName = builder.setString(self->m_datasetInfo.m_seriesName);
	return seriesName.release();
}

static PyObject *getQuantityName(PythonStructDatasetInfo *self, void *)
{
	PythonObjectBuilder builder;
	CPythonObjectNew quantityName = builder.setString(self->m_datasetInfo.m_quantityName);
	return quantityName.release();
}

static PyObject *getQuantityUnit(PythonStructDatasetInfo *self, void *)
{
	PythonObjectBuilder builder;
	CPythonObjectNew quantityUnit = builder.setString(self->m_datasetInfo.m_quantityUnit);
	return quantityUnit.release();
}

static PyObject *getDependingParameter(PythonStructDatasetInfo *self, void *)
{
	PythonObjectBuilder builder;
	CPythonObjectNew dependingParameter = builder.setStringList(self->m_datasetInfo.m_dependingParameter);
	return dependingParameter.release();
}

static PyObject *toPyDict(const std::map<std::string, std::string> &_map)
{
	CPythonObjectNew result(PyDict_New());
	if (!result)
		return nullptr;
	PythonObjectBuilder builder;
	for (const auto &kv : _map)
	{
		CPythonObjectNew key = builder.setString(kv.first);
		CPythonObjectNew val = builder.setString(kv.second);
		int rc = (key && val) ? PyDict_SetItem(result, key, val) : -1;
		if (rc < 0)
		{
			return nullptr;
		}
	}
	return result.release();
}

static PyObject *getDependingParameterUnits(PythonStructDatasetInfo *self, void *)
{
	PyObject *parameterUnits = toPyDict(self->m_datasetInfo.m_dependingParameterUnits);
	return parameterUnits;
}


// -- GetSet table -----------------------------------------------------------

static PyGetSetDef PythonStructDatasetInfo_getsetters[] = {
    {"series_name", (getter)getSeriesName, nullptr, "Series name", nullptr},
    {"quantity_name", (getter)getQuantityName, nullptr, "Quantity name", nullptr},
    {"quantity_unit", (getter)getQuantityUnit, nullptr, "Quantity unit", nullptr},
    {"depending_parameter", (getter)getDependingParameter, nullptr, "List of parameter names the quantity depends on", nullptr},
    {"depending_parameter_units", (getter)getDependingParameterUnits, nullptr, "Mapping parameter name -> unit", nullptr},
    {nullptr}};

// -- Methods table ----------------------------------------------------------

static PyMethodDef PythonStructDatasetInfo_methods[] = {
    {nullptr}};

// -- Lifecycle --------------------------------------------------------------

static void PythonStructDatasetInfo_dealloc(PythonStructDatasetInfo *self)
{
	std::destroy_at(&self->m_datasetInfo);
	Py_TYPE(self)->tp_free(reinterpret_cast<PyObject *>(self));
}

// Allocates with defaults: "", "", "", [], {}
static PyObject *PythonStructDatasetInfo_new(PyTypeObject *type, PyObject *, PyObject *)
{
	PyObject *obj = type->tp_alloc(type, 0);
	if (!obj)
		return nullptr;

	auto *self = reinterpret_cast<PythonStructDatasetInfo *>(obj);
	try
	{
		new (&self->m_datasetInfo) DatasetInfoData(); // default construct
	}
	catch (...)
	{
		type->tp_free(obj);
		PyErr_NoMemory();
		return nullptr;
	}
	return obj;
}

static bool fromPyDict(PyObject *_obj, std::map<std::string, std::string> &_out)
{
	if (!PyDict_Check(_obj))
	{
		PyErr_SetString(PyExc_TypeError, "Expected a dict of str -> str.");
		return false;
	}
	PyObject *key, *value;
	Py_ssize_t pos = 0;
	PythonObjectBuilder builder;

	while (PyDict_Next(_obj, &pos, &key, &value)) // borrowed references
	{
		if (!PyUnicode_Check(key) || !PyUnicode_Check(value))
		{
			PyErr_SetString(PyExc_TypeError, "Dict keys and values must be str.");
			return false;
		}
		std::string k, v;
		k =	builder.getStringValue(CPythonObjectBorrowed(key), "Dict key");
		v = builder.getStringValue(CPythonObjectBorrowed(value), "Dict value");
		_out[std::move(k)] = std::move(v);
	}
	return true;
}


// DatasetInfo(series_name="", quantity_name="", quantity_unit="",
//             depending_parameter=[], depending_parameter_units={})
static int PythonStructDatasetInfo_init(PythonStructDatasetInfo *self, PyObject *args, PyObject *kwargs)
{
	static const char *kwlist[] = {"series_name", "quantity_name", "quantity_unit",
	                               "depending_parameter", "depending_parameter_units", nullptr};
	PyObject *sn = nullptr, *qn = nullptr, *qu = nullptr, *dp = nullptr, *dpu = nullptr;

	if (!PyArg_ParseTupleAndKeywords(args, kwargs, "|UUUO!O!", const_cast<char **>(kwlist),
	                                 &sn, &qn, &qu, &PyList_Type, &dp, &PyDict_Type, &dpu))
		return -1;

	try
	{
		// Convert into temporaries first so a failure leaves the object unchanged.
		std::string seriesName = self->m_datasetInfo.m_seriesName;
		std::string quantityName = self->m_datasetInfo.m_quantityName;
		std::string quantityUnit = self->m_datasetInfo.m_quantityUnit;
		std::list<std::string> dependingParameter = self->m_datasetInfo.m_dependingParameter;
		std::map<std::string, std::string> dependingParameterUnits = self->m_datasetInfo.m_dependingParameterUnits;
		PythonObjectBuilder builder;
		if (sn)
		{
			seriesName = builder.getStringValue(CPythonObjectBorrowed(sn), "series_name");
		}
		else
		{
			return -1;
		}
		if (qn)
		{
			quantityName = builder.getStringValue(CPythonObjectBorrowed(qn), "quantity_name");
		}
		else
		{
			return -1;
		}
		if (qu)
		{
			quantityUnit = builder.getStringValue(CPythonObjectBorrowed(qu), "quantity_unit");
		}
		else
		{
			return -1;
		}	
		if (dp)
		{
			dependingParameter = builder.getStringList(CPythonObjectBorrowed(dp),"depending_parameter");
		}
		else
		{
			return -1;
		}	
		if (dpu)
		{
			fromPyDict(dpu, dependingParameterUnits);
		}

		self->m_datasetInfo.m_seriesName = std::move(seriesName);
		self->m_datasetInfo.m_quantityName = std::move(quantityName);
		self->m_datasetInfo.m_quantityUnit = std::move(quantityUnit);
		self->m_datasetInfo.m_dependingParameter = std::move(dependingParameter);
		self->m_datasetInfo.m_dependingParameterUnits = std::move(dependingParameterUnits);
	}
	catch (const std::bad_alloc &)
	{
		PyErr_NoMemory();
		return -1;
	}
	catch (const std::exception &e)
	{
		PyErr_SetString(PyExc_RuntimeError, e.what());
		return -1;
	}
	return 0;
}


static PyObject *PythonStructDatasetInfo_repr(PythonStructDatasetInfo *self)
{
	const DatasetInfoData &d = self->m_datasetInfo;

	PythonObjectBuilder builder;
	CPythonObjectNew series = builder.setString(d.m_seriesName);
	CPythonObjectNew qName = builder.setString(d.m_quantityName);
	CPythonObjectNew qUnit = builder.setString(d.m_quantityUnit);
	CPythonObjectNew params = builder.setStringList(d.m_dependingParameter);
	CPythonObjectNew units(toPyDict(d.m_dependingParameterUnits));
	if (!series || !qName || !qUnit || !params || !units)
		return nullptr;

	return PyUnicode_FromFormat(
	    "DatasetInfo(series_name=%R, quantity_name=%R, quantity_unit=%R, "
	    "depending_parameter=%R, depending_parameter_units=%R)",
	    static_cast<PyObject *>(series), static_cast<PyObject *>(qName),
	    static_cast<PyObject *>(qUnit), static_cast<PyObject *>(params), static_cast<PyObject *>(units));
}

// -- Type object ------------------------------------------------------------

PyTypeObject PythonStructDatasetInfoType = {PyVarObject_HEAD_INIT(NULL, 0)};

// -- Registration -----------------------------------------------------------

bool PythonStructDatasetInfo_registerType(PyObject *module)
{
	PythonStructDatasetInfoType.tp_name = "OpenTwin.DatasetInfo";
	PythonStructDatasetInfoType.tp_doc = "Describes a dataset: series name, quantity name, quantity unit, "
	                                     "depending parameters and their units.";
	PythonStructDatasetInfoType.tp_basicsize = sizeof(PythonStructDatasetInfo);
	PythonStructDatasetInfoType.tp_itemsize = 0;
	PythonStructDatasetInfoType.tp_flags = Py_TPFLAGS_DEFAULT;
	PythonStructDatasetInfoType.tp_new = PythonStructDatasetInfo_new;
	PythonStructDatasetInfoType.tp_init = (initproc)PythonStructDatasetInfo_init;
	PythonStructDatasetInfoType.tp_dealloc = (destructor)PythonStructDatasetInfo_dealloc;
	PythonStructDatasetInfoType.tp_repr = (reprfunc)PythonStructDatasetInfo_repr;
	PythonStructDatasetInfoType.tp_getset = PythonStructDatasetInfo_getsetters;
	PythonStructDatasetInfoType.tp_methods = PythonStructDatasetInfo_methods;

	if (PyType_Ready(&PythonStructDatasetInfoType) < 0)
		return false;

	if (PyModule_AddObjectRef(module, "DatasetInfo", (PyObject *)&PythonStructDatasetInfoType) < 0)
		return false;
	return true;
}

PyObject *PythonStructDatasetInfo_create(const DatasetInfoData &_datasetInfoData)
{
	PyObject *obj = PythonStructDatasetInfoType.tp_alloc(&PythonStructDatasetInfoType, 0);
	if (!obj)
		return nullptr;
	auto *self = reinterpret_cast<PythonStructDatasetInfo *>(obj);
	try
	{
		new (&self->m_datasetInfo) DatasetInfoData(_datasetInfoData); // copy from the argument
	}
	catch (...)
	{
		PythonStructDatasetInfoType.tp_free(obj);
		PyErr_NoMemory();
		return nullptr;
	}
	return obj;
}


DatasetInfoData *PythonStructDatasetInfo_getData(PyObject *_obj)
{
	if (!_obj || !PyObject_TypeCheck(_obj, &PythonStructDatasetInfoType))
	{
		PyErr_SetString(PyExc_TypeError, "Expected an OpenTwin.DatasetInfo object.");
		return nullptr;
	}
	return &reinterpret_cast<PythonStructDatasetInfo *>(_obj)->m_datasetInfo;
}