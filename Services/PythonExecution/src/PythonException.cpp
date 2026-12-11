// @otlicense
// File: PythonException.cpp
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

#include "PythonException.h"
#include "PythonObjectWrapper/CPythonObjectNew.h"

PythonException::PythonException() 
	: PythonException("")
{

}

PythonException::PythonException(const std::string& _msg)
	: m_message(_msg)
{
	if (!Py_IsInitialized() || !PyErr_Occurred())
		return;

	PyObject *type = nullptr, *value = nullptr, *traceback = nullptr;
	PyErr_Fetch(&type, &value, &traceback);
	PyErr_NormalizeException(&type, &value, &traceback);
	CPythonObjectNew errorType(type);
	CPythonObjectNew errorValue(value);
	CPythonObjectNew errorTraceback(traceback);

	const char *typeName = type && PyExceptionClass_Check(type) ? PyExceptionClass_Name(type) : "Exception";
	m_message += "Python exception type ";
	m_message += typeName;
	m_message += " was thrown";

	CPythonObjectNew errorMessage(value ? PyObject_Str(value) : nullptr);
	const char *message = errorMessage ? PyUnicode_AsUTF8(errorMessage) : nullptr;
	if (message)
	{
		m_message += ": ";
		m_message += message;
	}
	PyErr_Clear();
}

const char* PythonException::what(void) const {
	return m_message.c_str();
}
