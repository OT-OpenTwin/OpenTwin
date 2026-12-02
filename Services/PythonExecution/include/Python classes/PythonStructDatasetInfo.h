#pragma once
#include <Python.h>
#include "Python classes/DatasetInfoData.h"
struct PythonStructDatasetInfo
{
	PyObject_HEAD
	DatasetInfoData m_datasetInfo;
};

extern PyTypeObject PythonStructDatasetInfoType;

bool PythonStructDatasetInfo_registerType(PyObject *module);
PyObject *PythonStructDatasetInfo_create(const DatasetInfoData& _datasetInfoData);
DatasetInfoData *PythonStructDatasetInfo_getData(PyObject *_obj);
