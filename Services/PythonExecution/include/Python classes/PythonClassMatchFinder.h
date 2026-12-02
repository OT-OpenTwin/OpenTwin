#pragma once
#include <Python.h>
#include "Python classes/DatasetInfoData.h"
struct PythonClassMatchFinder
{
	PyObject_HEAD
	DatasetInfoData m_datasetInfo;
	std::string m_searchPort;
	bool m_hasDatasetInfo;
};

extern PyTypeObject PythonClassMatchFinderType;

bool PythonClassMatchFinder_registerType(PyObject *module);