#pragma once
#include <Python.h>
#include <string>
#include <vector>
#include <map>

typedef struct
{
	PyObject_HEAD PyObject *m_seriesName; // str
	PyObject *m_quantityName;             // str
	PyObject *m_quantityUnit;             // str
	PyObject *m_dependingParameter;       // list[str]
	PyObject *m_dependingParameterUnits;  // dict[str, str]
} PythonStructDatasetInfo;

extern PyTypeObject PythonStructDatasetInfoType;

bool PythonStructDatasetInfo_registerType(PyObject *module);
PyObject *PythonStructDatasetInfo_create(const std::string &_seriesName,
                                         const std::string &_quantityName,
                                         const std::string &_quantityUnit,
                                         const std::vector<std::string> &_dependingParameter,
                                         const std::map<std::string, std::string> &_dependingParameterUnits);