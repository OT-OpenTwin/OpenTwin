#pragma once
#include <Python.h>

typedef struct
{
	PyObject_HEAD int m_mass;
	int m_length;
	int m_time;
	int m_current;
	int m_temperature;
	int m_amount;
	int m_intensity;
	int m_angle;
} PythonStructUnitDimension;

extern PyTypeObject PythonStructUnitDimensionType;

bool PythonStructUnitDimension_registerType(PyObject *module);
PyObject *PythonStructUnitDimension_create(int _mass, int _length, int _time, int _current,
                                           int _temperature, int _amount, int _intensity, int _angle);