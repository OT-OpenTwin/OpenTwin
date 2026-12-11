#include "Python classes/PythonStructDatasetInfo.h"
#include "PythonObjectBuilder.h"

// ── Getters ────────────────────────────────────────────────────────────────
//OT_DATASETINFO_GETTER(m_quantityUnit, quantity_unit)
//OT_DATASETINFO_GETTER(m_dependingParameter, depending_parameter)
//OT_DATASETINFO_GETTER(m_dependingParameterUnits, depending_parameter_units)

#undef OT_DATASETINFO_GETTER

static PyObject *getSeriesName(PythonStructDatasetInfo *self, void *)
{
	PythonObjectBuilder builder;
	CPythonObjectNew seriesName = builder.setString(self->m_datasetInfo.m_seriesName);
	seriesName.DropOwnership();
	return seriesName;
}

static PyObject *getQuantityName(PythonStructDatasetInfo *self, void *)
{
	PythonObjectBuilder builder;
	CPythonObjectNew quantityName = builder.setString(self->m_datasetInfo.m_quantityName);
	quantityName.DropOwnership();
	return quantityName;
}

static PyObject *getQuantityUnit(PythonStructDatasetInfo *self, void *)
{
	PythonObjectBuilder builder;
	CPythonObjectNew quantityUnit = builder.setString(self->m_datasetInfo.m_quantityUnit);
	quantityUnit.DropOwnership();
	return quantityUnit;
}

static PyObject *getDependingParameter(PythonStructDatasetInfo *self, void *)
{
	PythonObjectBuilder builder;
	CPythonObjectNew dependingParameter = builder.setStringList(self->m_datasetInfo.m_dependingParameter);
	dependingParameter.DropOwnership();
	return dependingParameter;
}

static PyObject *toPyDict(const std::map<std::string, std::string> &_map)
{
	PyObject *result = PyDict_New();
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
			Py_DECREF(result);
			return nullptr;
		}
	}
	return result;
}

static PyObject *getDependingParameterUnits(PythonStructDatasetInfo *self, void *)
{
	PyObject *parameterUnits = toPyDict(self->m_datasetInfo.m_dependingParameterUnits);
	return parameterUnits;
}


// ── GetSet table ───────────────────────────────────────────────────────────

static PyGetSetDef PythonStructDatasetInfo_getsetters[] = {
    {"series_name", (getter)getSeriesName, nullptr, "Series name", nullptr},
    {"quantity_name", (getter)getQuantityName, nullptr, "Quantity name", nullptr},
    {"quantity_unit", (getter)getQuantityUnit, nullptr, "Quantity unit", nullptr},
    {"depending_parameter", (getter)getDependingParameter, nullptr, "List of parameter names the quantity depends on", nullptr},
    {"depending_parameter_units", (getter)getDependingParameterUnits, nullptr, "Mapping parameter name -> unit", nullptr},
    {nullptr}};

// ── Methods table ──────────────────────────────────────────────────────────

static PyMethodDef PythonStructDatasetInfo_methods[] = {
    {nullptr}};

// ── Lifecycle ──────────────────────────────────────────────────────────────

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
		k =	builder.getStringValue(key, "Dict key");
		v = builder.getStringValue(value, "Dict value");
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
			seriesName = builder.getStringValue(sn, "series_name");
		}
		else
		{
			return -1;
		}
		if (qn)
		{
			quantityName = builder.getStringValue(qn, "quantity_name");
		}
		else
		{
			return -1;
		}
		if (qu)
		{
			quantityUnit = builder.getStringValue(qu, "quantity_unit");
		}
		else
		{
			return -1;
		}	
		if (dp)
		{
			dependingParameter = builder.getStringList(dp,"depending_parameter");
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

	PyObject *series = PyUnicode_FromStringAndSize(d.m_seriesName.data(), d.m_seriesName.size());
	PyObject *qName = PyUnicode_FromStringAndSize(d.m_quantityName.data(), d.m_quantityName.size());
	PyObject *qUnit = PyUnicode_FromStringAndSize(d.m_quantityUnit.data(), d.m_quantityUnit.size());

	PyObject *params = PyList_New(0);
	for (const auto &p : d.m_dependingParameter)
	{
		PyObject *s = PyUnicode_FromStringAndSize(p.data(), p.size());
		if (!s)
		{
			Py_DECREF(params);
			params = nullptr;
			break;
		}
		PyList_Append(params, s); // does not steal the reference
		Py_DECREF(s);
	}

	PyObject *units = PyDict_New();
	for (const auto &kv : d.m_dependingParameterUnits)
	{
		PyObject *k = PyUnicode_FromStringAndSize(kv.first.data(), kv.first.size());
		PyObject *v = PyUnicode_FromStringAndSize(kv.second.data(), kv.second.size());
		if (k && v)
			PyDict_SetItem(units, k, v); // does not steal references
		Py_XDECREF(k);
		Py_XDECREF(v);
	}

	PyObject *result = nullptr;
	if (series && qName && qUnit && params && units)
	{
		result = PyUnicode_FromFormat(
		    "DatasetInfo(series_name=%R, quantity_name=%R, quantity_unit=%R, "
		    "depending_parameter=%R, depending_parameter_units=%R)",
		    series, qName, qUnit, params, units);
	}
	Py_XDECREF(series);
	Py_XDECREF(qName);
	Py_XDECREF(qUnit);
	Py_XDECREF(params);
	Py_XDECREF(units);
	return result;
}

// ── Type object ────────────────────────────────────────────────────────────

PyTypeObject PythonStructDatasetInfoType = {PyVarObject_HEAD_INIT(NULL, 0)};

// ── Registration ───────────────────────────────────────────────────────────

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

	Py_INCREF(&PythonStructDatasetInfoType);
	if (PyModule_AddObject(module, "DatasetInfo", (PyObject *)&PythonStructDatasetInfoType) < 0)
	{
		Py_DECREF(&PythonStructDatasetInfoType);
		return false;
	}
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