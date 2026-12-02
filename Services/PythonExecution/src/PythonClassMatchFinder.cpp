#include "Python classes/PythonClassMatchFinder.h"
#include "Python classes/PythonStructDatasetInfo.h"
#include "PythonObjectBuilder.h"
#include "PythonException.h"
#include "DataBuffer.h"
#include "OTCore/Variable/JSONToVariableConverter.h"

// ── Backend hook ───────────────────────────────────────────────────────────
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
	
	std::list<std::pair<std::string, ot::Variable>> dataPointParameterFields;
	std::string quantityName, seriesName;
	ot::Variable quantityValue;

	PythonObjectBuilder builder;
	if (PyDict_Check(_dataPoint))
	{

		PyObject *key, *value; // borrowed
		Py_ssize_t pos = 0;
		while (PyDict_Next(_dataPoint, &pos, &key, &value))
		{
			const std::string fieldKey = builder.getStringValue(key, "Datapoint dict key");

			if (fieldKey == "Quantity")
			{
				quantityName = builder.getStringValue(value, "Datapoint Quantity field");
			}
			else if (fieldKey == "Values")
			{
				std::optional<ot::Variable> fieldValue = builder.getVariable(value);
				if (fieldValue.has_value())
				{
					quantityValue = fieldValue.value();
				}
			}
			else if (fieldKey == "Series")
			{
				seriesName = builder.getStringValue(value, "Datapoint series field");
			}
			else
			{
				std::optional<ot::Variable> fieldValue = builder.getVariable(value);
				if (fieldValue.has_value())
				{
					dataPointParameterFields.emplace_back(fieldKey, fieldValue.value());
				}
			}
		}
	}
	int numberOfEntriesExpected = dataPointParameterFields.size() + 3;

	
	const ot::JsonValue* data = DataBuffer::instance().findPortData(_self->m_searchPort);
	ot::ConstJsonArray dataArray = data->GetArray();
	ot::JSONToVariableConverter converter;
	std::list<ot::Variable> matchingDataPoints;

	for (size_t i = 0; i < dataArray.Size(); i++)
	{
		ot::ConstJsonObject entry = ot::json::getObject(dataArray, i);
		bool match = true;
		if (entry.MemberCount() == numberOfEntriesExpected)
		{
			for (auto& parameterWithValue : dataPointParameterFields)
			{
				if (!entry.HasMember(parameterWithValue.first.c_str()))
				{
					match = false;
					break;
				}
				const ot::JsonValue& jsonValue = entry[parameterWithValue.first.c_str()];
				std::optional<ot::Variable> entryValue = converter(jsonValue);
				if (entryValue.has_value())
				{
					bool entryMatches = entryValue.value() == parameterWithValue.second;
					if (!entryMatches)
					{
						match = false;
						break;
					}
				}
				else
				{
					match = false;
					break;
				}
			}
			if (match && entry.HasMember("Values"))
			{
				std::optional<ot::Variable> currentQuantityValue  = converter(entry["Values"]);
				if (currentQuantityValue.has_value())
				{
					matchingDataPoints.push_back(currentQuantityValue.value());
				}
			}
		}
		
	}

	CPythonObjectNew matchingDataPointsP = builder.setVariableList(matchingDataPoints);
	matchingDataPointsP.DropOwnership();
	return matchingDataPointsP;
}

// ── Methods ────────────────────────────────────────────────────────────────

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
	PythonObjectBuilder builder;
	self->m_searchPort = builder.getStringValue(arg, "Search port");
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
	// Python allocates and manages the memory for the self object. Thus we really have to call the destructors directly. 
	std::destroy_at(&self->m_searchPort);
	std::destroy_at(&self->m_datasetInfo);
	Py_TYPE(self)->tp_free(reinterpret_cast<PyObject *>(self));
}

static PyObject *PythonClassMatchFinder_repr(PythonClassMatchFinder *self)
{
	try
	{
		PyObject *port = PyUnicode_FromStringAndSize(self->m_searchPort.data(),
		                                             static_cast<Py_ssize_t>(self->m_searchPort.size()));
		if (!port)
			return nullptr;
		PyObject *result = PyUnicode_FromFormat("MatchFinder(search_port=%R, dataset_set=%s)",
		                                        port, self->m_hasDatasetInfo ? "True" : "False");
		Py_DECREF(port);
		return result;
	}
	catch (const std::exception &e)
	{
		PyErr_SetString(PyExc_RuntimeError, e.what());
		return nullptr;
	}
}

// ── Type object ────────────────────────────────────────────────────────────

PyTypeObject PythonClassMatchFinderType = {PyVarObject_HEAD_INIT(NULL, 0)};

// ── Registration ───────────────────────────────────────────────────────────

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

	Py_INCREF(&PythonClassMatchFinderType);
	if (PyModule_AddObject(module, "MatchFinder", (PyObject *)&PythonClassMatchFinderType) < 0)
	{
		Py_DECREF(&PythonClassMatchFinderType);
		return false;
	}
	return true;
}
