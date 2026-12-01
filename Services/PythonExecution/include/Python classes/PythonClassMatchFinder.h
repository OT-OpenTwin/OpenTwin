#pragma once
#include <Python.h>

typedef struct
{
	PyObject_HEAD PyObject *m_datasetInfo; // DatasetInfo or nullptr
	PyObject *m_searchPort;                // str or nullptr
} PythonClassMatchFinder;

extern PyTypeObject PythonClassMatchFinderType;

bool PythonClassMatchFinder_registerType(PyObject *module);
PyObject *PythonClassMatchFinder_create();