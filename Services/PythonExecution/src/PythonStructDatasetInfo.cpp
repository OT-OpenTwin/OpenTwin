#include "Python classes/PythonStructDatasetInfo.h"

// ── Helpers ────────────────────────────────────────────────────────────────

static PyObject *toPyStr(const std::string &_s)
{
	return PyUnicode_FromStringAndSize(_s.data(), static_cast<Py_ssize_t>(_s.size()));
}

// Replaces *slot by a new strong reference to _value (NULL leaves slot unchanged).
static void replaceRef(PyObject **_slot, PyObject *_value)
{
	if (!_value)
		return;
	Py_INCREF(_value);
	Py_XSETREF(*_slot, _value);
}

// ── Getters ────────────────────────────────────────────────────────────────

#define OT_DATASETINFO_GETTER(member, name)                                                    \
	static PyObject *PythonStructDatasetInfo_get_##name(PythonStructDatasetInfo *self, void *) \
	{                                                                                          \
		Py_XINCREF(self->member);                                                              \
		return self->member;                                                                   \
	}

OT_DATASETINFO_GETTER(m_seriesName, series_name)
OT_DATASETINFO_GETTER(m_quantityName, quantity_name)
OT_DATASETINFO_GETTER(m_quantityUnit, quantity_unit)
OT_DATASETINFO_GETTER(m_dependingParameter, depending_parameter)
OT_DATASETINFO_GETTER(m_dependingParameterUnits, depending_parameter_units)

#undef OT_DATASETINFO_GETTER

// ── GetSet table ───────────────────────────────────────────────────────────

static PyGetSetDef PythonStructDatasetInfo_getsetters[] = {
    {"series_name", (getter)PythonStructDatasetInfo_get_series_name, nullptr, "Series name", nullptr},
    {"quantity_name", (getter)PythonStructDatasetInfo_get_quantity_name, nullptr, "Quantity name", nullptr},
    {"quantity_unit", (getter)PythonStructDatasetInfo_get_quantity_unit, nullptr, "Quantity unit", nullptr},
    {"depending_parameter", (getter)PythonStructDatasetInfo_get_depending_parameter, nullptr, "List of parameter names the quantity depends on", nullptr},
    {"depending_parameter_units", (getter)PythonStructDatasetInfo_get_depending_parameter_units, nullptr, "Mapping parameter name -> unit", nullptr},
    {nullptr}};

// ── Methods table ──────────────────────────────────────────────────────────

static PyMethodDef PythonStructDatasetInfo_methods[] = {
    {nullptr}};

// ── Lifecycle ──────────────────────────────────────────────────────────────

static void PythonStructDatasetInfo_dealloc(PythonStructDatasetInfo *self)
{
	Py_XDECREF(self->m_seriesName);
	Py_XDECREF(self->m_quantityName);
	Py_XDECREF(self->m_quantityUnit);
	Py_XDECREF(self->m_dependingParameter);
	Py_XDECREF(self->m_dependingParameterUnits);
	Py_TYPE(self)->tp_free((PyObject *)self);
}

// Allocates with defaults: "", "", "", [], {}
static PyObject *PythonStructDatasetInfo_new(PyTypeObject *type, PyObject *, PyObject *)
{
	PythonStructDatasetInfo *self = (PythonStructDatasetInfo *)type->tp_alloc(type, 0);
	if (!self)
		return nullptr;

	self->m_seriesName = PyUnicode_FromString("");
	self->m_quantityName = PyUnicode_FromString("");
	self->m_quantityUnit = PyUnicode_FromString("");
	self->m_dependingParameter = PyList_New(0);
	self->m_dependingParameterUnits = PyDict_New();

	if (!self->m_seriesName || !self->m_quantityName || !self->m_quantityUnit ||
	    !self->m_dependingParameter || !self->m_dependingParameterUnits)
	{
		Py_DECREF(self);
		return nullptr;
	}
	return (PyObject *)self;
}

// DatasetInfo(series_name="", quantity_name="", quantity_unit="",
//             depending_parameter=[], depending_parameter_units={})
static int PythonStructDatasetInfo_init(PythonStructDatasetInfo *self, PyObject *args, PyObject *kwargs)
{
	static const char *kwlist[] = {"series_name", "quantity_name", "quantity_unit",
	                               "depending_parameter", "depending_parameter_units", nullptr};
	PyObject *sn = nullptr, *qn = nullptr, *qu = nullptr, *dp = nullptr, *dpu = nullptr;

	if (!PyArg_ParseTupleAndKeywords(args, kwargs, "|UUUO!O!", const_cast<char **>(kwlist),
	                                 &sn, &qn, &qu,
	                                 &PyList_Type, &dp,
	                                 &PyDict_Type, &dpu))
		return -1;

	replaceRef(&self->m_seriesName, sn);
	replaceRef(&self->m_quantityName, qn);
	replaceRef(&self->m_quantityUnit, qu);
	replaceRef(&self->m_dependingParameter, dp);
	replaceRef(&self->m_dependingParameterUnits, dpu);
	return 0;
}

static PyObject *PythonStructDatasetInfo_repr(PythonStructDatasetInfo *self)
{
	return PyUnicode_FromFormat(
	    "DatasetInfo(series_name=%R, quantity_name=%R, quantity_unit=%R, "
	    "depending_parameter=%R, depending_parameter_units=%R)",
	    self->m_seriesName, self->m_quantityName, self->m_quantityUnit,
	    self->m_dependingParameter, self->m_dependingParameterUnits);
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

PyObject *PythonStructDatasetInfo_create(const std::string &_seriesName,
                                         const std::string &_quantityName,
                                         const std::string &_quantityUnit,
                                         const std::vector<std::string> &_dependingParameter,
                                         const std::map<std::string, std::string> &_dependingParameterUnits)
{
	if (!PythonStructDatasetInfoType.tp_alloc)
	{
		PyErr_SetString(PyExc_RuntimeError,
		                "PythonStructDatasetInfoType is not initialized - was registerType called?");
		return nullptr;
	}

	// tp_alloc zero-initialises, so dealloc is safe on every error path below.
	PythonStructDatasetInfo *obj =
	    (PythonStructDatasetInfo *)PythonStructDatasetInfoType.tp_alloc(&PythonStructDatasetInfoType, 0);
	if (!obj)
		return nullptr;

	obj->m_seriesName = toPyStr(_seriesName);
	if (!obj->m_seriesName)
	{
		Py_DECREF(obj);
		return nullptr;
	}

	obj->m_quantityName = toPyStr(_quantityName);
	if (!obj->m_quantityName)
	{
		Py_DECREF(obj);
		return nullptr;
	}

	obj->m_quantityUnit = toPyStr(_quantityUnit);
	if (!obj->m_quantityUnit)
	{
		Py_DECREF(obj);
		return nullptr;
	}

	obj->m_dependingParameter = PyList_New(static_cast<Py_ssize_t>(_dependingParameter.size()));
	if (!obj->m_dependingParameter)
	{
		Py_DECREF(obj);
		return nullptr;
	}
	for (size_t i = 0; i < _dependingParameter.size(); ++i)
	{
		PyObject *item = toPyStr(_dependingParameter[i]);
		if (!item)
		{
			Py_DECREF(obj);
			return nullptr;
		}
		PyList_SET_ITEM(obj->m_dependingParameter, static_cast<Py_ssize_t>(i), item); // steals ref
	}

	obj->m_dependingParameterUnits = PyDict_New();
	if (!obj->m_dependingParameterUnits)
	{
		Py_DECREF(obj);
		return nullptr;
	}
	for (const auto &kv : _dependingParameterUnits)
	{
		PyObject *key = toPyStr(kv.first);
		PyObject *val = toPyStr(kv.second);
		int rc = (key && val) ? PyDict_SetItem(obj->m_dependingParameterUnits, key, val) : -1;
		Py_XDECREF(key);
		Py_XDECREF(val);
		if (rc < 0)
		{
			Py_DECREF(obj);
			return nullptr;
		}
	}

	return (PyObject *)obj;
}