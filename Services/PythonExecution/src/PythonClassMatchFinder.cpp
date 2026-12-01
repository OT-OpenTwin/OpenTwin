#include "Python classes/PythonClassMatchFinder.h"
#include "Python classes/PythonStructDatasetInfo.h"

// ── Backend hook ───────────────────────────────────────────────────────────
// Return: new reference to a dict if a match was found, Py_None (new ref) if not,
//         nullptr with a Python exception set on error.

static PyObject *findMatchingDataPoint(PythonClassMatchFinder *_self, PyObject *_dataPoint, bool _matchExactly)
{
	(void)_self;
	(void)_dataPoint;
	(void)_matchExactly;
	// TODO: call into the C++ implementation using
	//   _self->m_datasetInfo (PythonStructDatasetInfo*), _self->m_searchPort (str),
	// build the result with PyDict_New() / PyDict_SetItemString(...).
	Py_RETURN_NONE;
}

// ── Methods ────────────────────────────────────────────────────────────────

static PyObject *PythonClassMatchFinder_setDatasetInfo(PythonClassMatchFinder *self, PyObject *arg)
{
	if (!PyObject_TypeCheck(arg, &PythonStructDatasetInfoType))
	{
		PyErr_SetString(PyExc_TypeError, "setDatasetInfo expects an OpenTwin.DatasetInfo object.");
		return nullptr;
	}
	Py_INCREF(arg);
	Py_XSETREF(self->m_datasetInfo, arg);
	Py_RETURN_NONE;
}

static PyObject *PythonClassMatchFinder_setSearchPort(PythonClassMatchFinder *self, PyObject *arg)
{
	if (!PyUnicode_Check(arg))
	{
		PyErr_SetString(PyExc_TypeError, "setSearchPort expects a str (port label).");
		return nullptr;
	}
	Py_INCREF(arg);
	Py_XSETREF(self->m_searchPort, arg);
	Py_RETURN_NONE;
}

static PyObject *PythonClassMatchFinder_getMatchingDataPoint(PythonClassMatchFinder *self, PyObject *args, PyObject *kwargs)
{
	static const char *kwlist[] = {"dataPoint", "matchExactly", nullptr};
	PyObject *dataPoint = nullptr;
	int matchExactly = 0;

	if (!PyArg_ParseTupleAndKeywords(args, kwargs, "O!p", const_cast<char **>(kwlist),
	                                 &PyDict_Type, &dataPoint, &matchExactly))
		return nullptr;

	if (!self->m_datasetInfo)
	{
		PyErr_SetString(PyExc_RuntimeError, "Dataset info not set. Call setDatasetInfo first.");
		return nullptr;
	}
	if (!self->m_searchPort)
	{
		PyErr_SetString(PyExc_RuntimeError, "Search port not set. Call setSearchPort first.");
		return nullptr;
	}

	return findMatchingDataPoint(self, dataPoint, matchExactly != 0);
}

// ── Methods table ──────────────────────────────────────────────────────────

static PyMethodDef PythonClassMatchFinder_methods[] = {
    {"setDatasetInfo", (PyCFunction)PythonClassMatchFinder_setDatasetInfo, METH_O,
     "setDatasetInfo(datasetInfo: DatasetInfo) -> None"},
    {"setSearchPort", (PyCFunction)PythonClassMatchFinder_setSearchPort, METH_O,
     "setSearchPort(portLabel: str) -> None"},
    {"getMatchingDataPoint", (PyCFunction)(void (*)(void))PythonClassMatchFinder_getMatchingDataPoint, METH_VARARGS | METH_KEYWORDS,
     "getMatchingDataPoint(dataPoint: dict, matchExactly: bool) -> dict | None"},
    {nullptr}};

// ── Lifecycle ──────────────────────────────────────────────────────────────

static void PythonClassMatchFinder_dealloc(PythonClassMatchFinder *self)
{
	Py_XDECREF(self->m_datasetInfo);
	Py_XDECREF(self->m_searchPort);
	Py_TYPE(self)->tp_free((PyObject *)self);
}

static PyObject *PythonClassMatchFinder_repr(PythonClassMatchFinder *self)
{
	return PyUnicode_FromFormat("MatchFinder(search_port=%R, dataset_info=%R)",
	                            self->m_searchPort ? self->m_searchPort : Py_None,
	                            self->m_datasetInfo ? self->m_datasetInfo : Py_None);
}

// ── Type object ────────────────────────────────────────────────────────────

PyTypeObject PythonClassMatchFinderType = {PyVarObject_HEAD_INIT(NULL, 0)};

// ── Registration ───────────────────────────────────────────────────────────

bool PythonClassMatchFinder_registerType(PyObject *module)
{
	PythonClassMatchFinderType.tp_name = "OpenTwin.MatchFinder";
	PythonClassMatchFinderType.tp_doc = "Finds a data point matching a given data point within a dataset.";
	PythonClassMatchFinderType.tp_basicsize = sizeof(PythonClassMatchFinder);
	PythonClassMatchFinderType.tp_itemsize = 0;
	PythonClassMatchFinderType.tp_flags = Py_TPFLAGS_DEFAULT;
	PythonClassMatchFinderType.tp_new = PyType_GenericNew;
	PythonClassMatchFinderType.tp_dealloc = (destructor)PythonClassMatchFinder_dealloc;
	PythonClassMatchFinderType.tp_repr = (reprfunc)PythonClassMatchFinder_repr;
	PythonClassMatchFinderType.tp_methods = PythonClassMatchFinder_methods;

	if (PyType_Ready(&PythonClassMatchFinderType) < 0)
		return false;

	Py_INCREF(&PythonClassMatchFinderType);
	if (PyModule_AddObject(module, "MatchFinder", (PyObject *)&PythonClassMatchFinderType) < 0)
	{
		Py_DECREF(&PythonClassMatchFinderType);
		return false;
	}
	return true;
}

PyObject *PythonClassMatchFinder_create()
{
	if (!PythonClassMatchFinderType.tp_alloc)
	{
		PyErr_SetString(PyExc_RuntimeError,
		                "PythonClassMatchFinderType is not initialized - was registerType called?");
		return nullptr;
	}
	// tp_alloc zero-initialises both members to nullptr.
	return PythonClassMatchFinderType.tp_alloc(&PythonClassMatchFinderType, 0);
}