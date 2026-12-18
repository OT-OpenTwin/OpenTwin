// @otlicense
// File: PythonClassMatchFinder.cpp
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

#include "Python classes/PythonClassMatchFinder.h"
#include "Python classes/PythonStructDatasetInfo.h"
#include "PythonObjectBuilder.h"
#include "PythonException.h"
#include "DataBuffer.h"
#include "OTCore/Variable/JSONToVariableConverter.h"

// -- Backend hook -----------------------------------------------------------
// Return: new reference to a dict if a match was found, Py_None (new ref) if not,
//         nullptr with a Python exception set on error.

static PyObject *findMatchingDataPoint(PythonClassMatchFinder *_self, PyObject *_dataPoint, bool _matchExactly)
{
	if(!_self->m_hasDatasetInfo)
	{
		throw PythonException("Dataset info has not been set. Call setDatasetInfo() first.");
	}
	if(_self->m_searchPort.empty())
	{
		throw PythonException("Search port has not been set. Call setSearchPort() first.");
	}
	
	const auto* payload = DataBuffer::instance().findPipelineData(_self->m_searchPort);
	if (!payload || payload->getType() != ot::PipelineData::ResultData || !payload->getData().IsArray())
	{
		throw PythonException("Search port '" + _self->m_searchPort + "' does not contain a datapoint array.");
	}

	PythonObjectBuilder builder;
	std::list<std::pair<std::string, ot::Variable>> parameters;
	PyObject *key, *fieldValue;
	Py_ssize_t pos = 0;
	while (PyDict_Next(_dataPoint, &pos, &key, &fieldValue))
	{
		const std::string name = builder.getStringValue(CPythonObjectBorrowed(key), "Datapoint dict key");
		if (name == "Quantity" || name == "Values" || name == "Series")
			continue;

		const auto parameter = builder.getVariable(CPythonObjectBorrowed(fieldValue));
		if (PyErr_Occurred())
			return nullptr;
		if (parameter)
			parameters.emplace_back(name, *parameter);
	}

	ot::JSONToVariableConverter converter;
	for (const ot::JsonValue &entry : payload->getData().GetArray())
	{
		if (!entry.IsObject() || !entry.HasMember("Values") ||
		    !entry.HasMember("Series") || !entry.HasMember("Quantity") ||
		    (_matchExactly && entry.MemberCount() != parameters.size() + 3))
			continue;

		bool match = true;
		for (const auto &[name, value] : parameters)
		{
			const auto member = entry.FindMember(name.c_str());
			if (member == entry.MemberEnd() || member->value.IsArray() || member->value.IsObject())
			{
				match = false;
				break;
			}

			const auto &field = member->value;
			// Python exposes integers as int64 and floats as double through getVariable.
			const ot::Variable candidate = field.IsInt64() ? ot::Variable(field.GetInt64()) :
			                               field.IsDouble() ? ot::Variable(field.GetDouble()) : converter(field);
			if (candidate != value)
			{
				match = false;
				break;
			}
		}

		if (match)
		{
			CPythonObjectNew jsonModule(PyImport_ImportModule("json"));
			if (!jsonModule)
				return nullptr;

			CPythonObjectNew row = builder.setString(ot::json::toJson(entry));
			if (!row)
				return nullptr;

			return PyObject_CallMethod(jsonModule, "loads", "O", static_cast<PyObject *>(row));
		}
	}

	Py_RETURN_NONE;
}

// -- Methods ----------------------------------------------------------------

static PyObject *PythonClassMatchFinder_setDatasetInfo(PythonClassMatchFinder *self, PyObject *arg)
{
	if (!PyObject_TypeCheck(arg, &PythonStructDatasetInfoType))
	{
		PyErr_SetString(PyExc_TypeError, "setDatasetInfo expects an OpenTwin.DatasetInfo object.");
		return nullptr;
	}
	try
	{
		self->m_datasetInfo = reinterpret_cast<PythonStructDatasetInfo *>(arg)->m_datasetInfo;
		self->m_hasDatasetInfo = true;
	}
	catch (const std::bad_alloc &)
	{
		return PyErr_NoMemory();
	}
	Py_RETURN_NONE;
}

static PyObject *PythonClassMatchFinder_setSearchPort(PythonClassMatchFinder *self, PyObject *arg)
{
	Py_ssize_t length = 0;
	const char *port = PyUnicode_AsUTF8AndSize(arg, &length);
	if (!port)
		return nullptr;

	try
	{
		self->m_searchPort.assign(port, static_cast<size_t>(length));
	}
	catch (const std::bad_alloc &)
	{
		return PyErr_NoMemory();
	}
	Py_RETURN_NONE;
}

static PyObject *PythonClassMatchFinder_getMatchingDataPoint(PythonClassMatchFinder *self, PyObject *args, PyObject *kwargs)
{
	static const char *kwlist[] = {"dataPoint", "matchExactly", nullptr};
	PyObject *dataPoint = nullptr;
	int matchExactly = 1;

	if (!PyArg_ParseTupleAndKeywords(args, kwargs, "O!|p", const_cast<char **>(kwlist),
	                                 &PyDict_Type, &dataPoint, &matchExactly))
		return nullptr;

	try
	{
		return findMatchingDataPoint(self, dataPoint, matchExactly != 0);
	}
	catch (const std::bad_alloc &)
	{
		return PyErr_NoMemory();
	}
	catch (const std::exception &error)
	{
		if (!PyErr_Occurred())
			PyErr_SetString(PyExc_RuntimeError, error.what());
		return nullptr;
	}
}

// -- Methods table ----------------------------------------------------------

static PyMethodDef PythonClassMatchFinder_methods[] = {
    {"setDatasetInfo", (PyCFunction)PythonClassMatchFinder_setDatasetInfo, METH_O,
     "setDatasetInfo(datasetInfo: DatasetInfo) -> None"},
    {"setSearchPort", (PyCFunction)PythonClassMatchFinder_setSearchPort, METH_O,
     "setSearchPort(portLabel: str) -> None"},
    {"getMatchingDataPoint", (PyCFunction)(void (*)(void))PythonClassMatchFinder_getMatchingDataPoint, METH_VARARGS | METH_KEYWORDS,
     "getMatchingDataPoint(dataPoint: dict, matchExactly: bool = True) -> dict | None"},
    {nullptr}};

// -- Lifecycle --------------------------------------------------------------

static void PythonClassMatchFinder_dealloc(PythonClassMatchFinder *self)
{
	// Python allocates and manages the memory for the self object. Thus we really have to call the destructors directly. 
	std::destroy_at(&self->m_searchPort);
	std::destroy_at(&self->m_datasetInfo);
	Py_TYPE(self)->tp_free(reinterpret_cast<PyObject *>(self));
}

static PyObject *PythonClassMatchFinder_repr(PythonClassMatchFinder *self)
{
	try
	{
		CPythonObjectNew port(PyUnicode_FromStringAndSize(self->m_searchPort.data(),
		                                                  static_cast<Py_ssize_t>(self->m_searchPort.size())));
		if (!port)
			return nullptr;
		return PyUnicode_FromFormat("MatchFinder(search_port=%R, dataset_set=%s)",
		                            static_cast<PyObject *>(port), self->m_hasDatasetInfo ? "True" : "False");
	}
	catch (const std::exception &e)
	{
		PyErr_SetString(PyExc_RuntimeError, e.what());
		return nullptr;
	}
}

// -- Type object ------------------------------------------------------------

PyTypeObject PythonClassMatchFinderType = {PyVarObject_HEAD_INIT(NULL, 0)};

// -- Registration -----------------------------------------------------------

static PyObject *PythonClassMatchFinder_new(PyTypeObject *type, PyObject *, PyObject *)
{
	auto *self = reinterpret_cast<PythonClassMatchFinder *>(type->tp_alloc(type, 0));
	if (!self)
		return nullptr;
	try
	{
		std::construct_at(&self->m_datasetInfo);
		std::construct_at(&self->m_searchPort);
	}
	catch (...)
	{
		// Members are not (fully) constructed: free the raw memory only, don't run dealloc.
		type->tp_free(reinterpret_cast<PyObject *>(self));
		PyErr_NoMemory();
		return nullptr;
	}
	self->m_hasDatasetInfo = false;
	return reinterpret_cast<PyObject *>(self);
}


bool PythonClassMatchFinder_registerType(PyObject *module)
{
	PythonClassMatchFinderType.tp_name = "OpenTwin.MatchFinder";
	PythonClassMatchFinderType.tp_doc = "Finds a data point matching a given data point within a dataset.";
	PythonClassMatchFinderType.tp_basicsize = sizeof(PythonClassMatchFinder);
	PythonClassMatchFinderType.tp_itemsize = 0;
	PythonClassMatchFinderType.tp_flags = Py_TPFLAGS_DEFAULT;
	PythonClassMatchFinderType.tp_new = PythonClassMatchFinder_new;
	PythonClassMatchFinderType.tp_dealloc = (destructor)PythonClassMatchFinder_dealloc;
	PythonClassMatchFinderType.tp_repr = (reprfunc)PythonClassMatchFinder_repr; // returns a string to represent a container
	PythonClassMatchFinderType.tp_methods = PythonClassMatchFinder_methods;

	if (PyType_Ready(&PythonClassMatchFinderType) < 0)
		return false;

	if (PyModule_AddObjectRef(module, "MatchFinder", (PyObject *)&PythonClassMatchFinderType) < 0)
		return false;
	return true;
}
