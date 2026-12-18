// @otlicense
// File: InstalledPackageChecker.cpp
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

#include "PythonObjectWrapper/CPythonObjectNew.h"
#include "InstalledPackageChecker.h"
#include <unordered_set>
#include <algorithm>
#include <sstream>
#include "PythonException.h"

bool InstalledPackageChecker::refreshPackageCaches()
{
    m_installedPackageVersionsByCanonicalName.clear();
    m_importToDistributionsByCanonicalImport.clear();

    CPythonObjectNew metadataMod(PyImport_ImportModule("importlib.metadata"));
    CPythonObjectNew packagingUtilsMod(PyImport_ImportModule("packaging.utils"));
    if (!metadataMod || !packagingUtilsMod)
    {
        throw PythonException();
        PyErr_Clear();
        return false;
    }

    // HEre we get the lookup from import name to package name
    CPythonObjectNew canonicalizeNameFunc(PyObject_GetAttrString(packagingUtilsMod, "canonicalize_name"));
    //  iterates over installed distributions
    CPythonObjectNew distributionsFunc(PyObject_GetAttrString(metadataMod, "distributions"));
    CPythonObjectNew packagesDistributionsFunc(PyObject_GetAttrString(metadataMod, "packages_distributions"));


    if (!canonicalizeNameFunc || !distributionsFunc || !packagesDistributionsFunc)
    {
        PyErr_Clear();
        return false;
    }

    // Here we iterate over all installed packages and get their key-information
    CPythonObjectNew distsIterObj(PyObject_CallObject(distributionsFunc, nullptr));
    if (!distsIterObj)
    {
        PyErr_Clear();
        return false;
    }

    CPythonObjectNew distsIter(PyObject_GetIter(distsIterObj));

    if (!distsIter)
    {
        PyErr_Clear();
        return false;
    }

    for (;;)
    {
        CPythonObjectNew dist(PyIter_Next(distsIter));
        if (!dist)
            break;

        CPythonObjectNew metadataObj(PyObject_GetAttrString(dist, "metadata"));
        CPythonObjectNew versionObj(PyObject_GetAttrString(dist, "version"));

        if (metadataObj && versionObj)
        {
            CPythonObjectNew keyObj(PyUnicode_FromString("Name"));
            CPythonObjectNew nameObj(keyObj ? PyObject_GetItem(metadataObj, keyObj) : nullptr);

            if (nameObj)
            {
                CPythonObjectNew canonArgs(PyTuple_Pack(1, static_cast<PyObject*>(nameObj)));
                CPythonObjectNew canonNameObj(canonArgs ? PyObject_CallObject(canonicalizeNameFunc, canonArgs) : nullptr);

                const char* canonicalName = canonNameObj ? PyUnicode_AsUTF8(canonNameObj) : nullptr;
                const char* version = PyUnicode_AsUTF8(versionObj);

                if (canonicalName && version)
                {
                    m_installedPackageVersionsByCanonicalName[canonicalName] = version;
                }

            }
        }

    }


    // Here we build up the package name loop-up.
    // It will contain entries like:
    // "numpy": ["numpy"] ,
    // "sklearn" : ["scikit-learn"] ,
    // "PIL" : ["Pillow"]
    CPythonObjectNew mappingObj(PyObject_CallObject(packagesDistributionsFunc, nullptr));
    if (mappingObj && PyDict_Check(mappingObj))
    {
        PyObject* key = nullptr;
        PyObject* value = nullptr;
        Py_ssize_t pos = 0;

        while (PyDict_Next(mappingObj, &pos, &key, &value))
        {
            const char* importName = PyUnicode_AsUTF8(key);
            if (!importName)
                continue;

            std::string normalizedImport = normalizeImportName(importName);
            auto distributions = pyListToStringVector(value);
            auto& out = m_importToDistributionsByCanonicalImport[normalizedImport];

            for (const auto& distName : distributions)
            {
                CPythonObjectNew distNameObj(PyUnicode_FromString(distName.c_str()));
                if (!distNameObj)
                    continue;

                CPythonObjectNew canonArgs(PyTuple_Pack(1, static_cast<PyObject*>(distNameObj)));

                CPythonObjectNew canonNameObj(canonArgs ? PyObject_CallObject(canonicalizeNameFunc, canonArgs) : nullptr);

                const char* canonicalDist = canonNameObj ? PyUnicode_AsUTF8(canonNameObj) : nullptr;
                if (canonicalDist)
                    out.emplace_back(canonicalDist);

            }
        }
    }


    return true;
}

bool InstalledPackageChecker::isRequirementSatisfied(const std::string& requirementLine) const
{
    const std::string line = trim(requirementLine);
    if (line.empty() || line[0] == '#')
        return true;

    // We are using the python class packaging.requirements.Requirement class to parse the import statements for its components
    CPythonObjectNew reqModule(PyImport_ImportModule("packaging.requirements"));
    CPythonObjectNew utilsModule(PyImport_ImportModule("packaging.utils"));
    if (!reqModule || !utilsModule)
    {
        PyErr_Clear();
        return false;
    }

    CPythonObjectNew requirementClass(PyObject_GetAttrString(reqModule, "Requirement"));
    CPythonObjectNew canonicalizeNameFunc(PyObject_GetAttrString(utilsModule, "canonicalize_name"));


    if (!requirementClass || !canonicalizeNameFunc)
    {
        PyErr_Clear();
        return false;
    }

    CPythonObjectNew lineObj(PyUnicode_FromString(line.c_str()));
    if (!lineObj)
    {
        PyErr_Clear();
        return false;
    }

    CPythonObjectNew reqArgs(PyTuple_Pack(1, static_cast<PyObject*>(lineObj)));

    //Now we get the components of the requirement line
    CPythonObjectNew reqObj(reqArgs ? PyObject_CallObject(requirementClass, reqArgs) : nullptr);

    if (!reqObj)
    {
        PyErr_Clear();
        return false;
    }

    CPythonObjectNew nameObj(PyObject_GetAttrString(reqObj, "name"));
    CPythonObjectNew specifierObj(PyObject_GetAttrString(reqObj, "specifier"));
    CPythonObjectNew urlObj(PyObject_GetAttrString(reqObj, "url"));

    if (!nameObj || !specifierObj || !urlObj)
    {
        PyErr_Clear();
        return false;
    }

    CPythonObjectNew canonArgs(PyTuple_Pack(1, static_cast<PyObject*>(nameObj)));
    CPythonObjectNew canonicalNameObj(canonArgs ? PyObject_CallObject(canonicalizeNameFunc, canonArgs) : nullptr);

    const char* canonicalName = canonicalNameObj ? PyUnicode_AsUTF8(canonicalNameObj) : nullptr;
    if (!canonicalName)
    {
        PyErr_Clear();
        return false;
    }
    
    //Finally we can check witch the cache if installed 
    auto installedIt = m_installedPackageVersionsByCanonicalName.find(canonicalName);
    const bool installed = installedIt != m_installedPackageVersionsByCanonicalName.end();

    if (!installed)
    {
        return false;
    }

    const char* urlText = (urlObj == Py_None) ? nullptr : PyUnicode_AsUTF8(urlObj);

    CPythonObjectNew specifierStrObj(PyObject_Str(specifierObj));
    const char* specifierText = specifierStrObj ? PyUnicode_AsUTF8(specifierStrObj) : nullptr;

    bool result = true;

    if (urlText && *urlText)
    {
        result = true;
    }
    else if (specifierText && *specifierText)
    {
        CPythonObjectNew containsFunc(PyObject_GetAttrString(specifierObj, "contains"));
        if (!containsFunc)
        {
            result = false;
            PyErr_Clear();
        }
        else
        {
            CPythonObjectNew versionObj(PyUnicode_FromString(installedIt->second.c_str()));
            CPythonObjectNew kwargs(PyDict_New());
            if (kwargs)
                PyDict_SetItemString(kwargs, "prereleases", Py_True);

            CPythonObjectNew containsArgs(versionObj ? PyTuple_Pack(1, static_cast<PyObject*>(versionObj)) : nullptr);

            CPythonObjectNew containsResult((containsArgs && kwargs)
                ? PyObject_Call(containsFunc, containsArgs, kwargs)
                : nullptr);


            if (!containsResult)
            {
                result = false;
                PyErr_Clear();
            }
            else
            {
                result = PyObject_IsTrue(containsResult) == 1;
            }
        }
    }


    return result;
}

std::vector<std::string> InstalledPackageChecker::findMissingDistributionsForScriptImports(const std::string& scriptText) const
{
    //Transforms:
    // import numpy as np
    // from sklearn.model_selection import train_test_split
    // import requests
    // into:
    // std::vector<std::string> = { "numpy", "scikit-learn", "requests" }
   
    std::vector<std::string> missingDistributions;
    std::unordered_set<std::string> seen;
    // The ast - Abstract syntax trees package (https://docs.python.org/3/library/ast.html) helps to process the python abstract syntax grammar
    CPythonObjectNew astModule(PyImport_ImportModule("ast"));
    if (!astModule)
    {
        PyErr_Clear();
        return missingDistributions;
    }

    CPythonObjectNew parseFunc(PyObject_GetAttrString(astModule, "parse"));

    if (!parseFunc)
    {
        PyErr_Clear();
        return missingDistributions;
    }

    CPythonObjectNew scriptObj(PyUnicode_FromStringAndSize(scriptText.c_str(),
        static_cast<Py_ssize_t>(scriptText.size())));
    if (!scriptObj)
    {
        PyErr_Clear();
        return missingDistributions;
    }

    CPythonObjectNew parseArgs(PyTuple_Pack(1, static_cast<PyObject*>(scriptObj)));

    CPythonObjectNew tree(parseArgs ? PyObject_CallObject(parseFunc, parseArgs) : nullptr);

    if (!tree)
    {
        PyErr_Clear();
        return missingDistributions;
    }

    const char* extractorCode =
        "def _extract_top_level_imports(tree):\n"
        "    import ast\n"
        "    result = set()\n"
        "    for node in ast.walk(tree):\n"
        "        if isinstance(node, ast.Import):\n"
        "            for alias in node.names:\n"
        "                result.add(alias.name.split('.')[0])\n"
        "        elif isinstance(node, ast.ImportFrom):\n"
        "            if node.level == 0 and node.module:\n"
        "                result.add(node.module.split('.')[0])\n"
        "    return sorted(result)\n";

    CPythonObjectNew globals(PyDict_New());
    CPythonObjectNew locals(PyDict_New());

    if (!globals || !locals)
    {
        PyErr_Clear();
        return missingDistributions;
    }

    PyDict_SetItemString(globals, "__builtins__", PyEval_GetBuiltins());

    CPythonObjectNew execObj(PyRun_String(extractorCode, Py_file_input, globals, locals));

    PyObject* extractorFunc = PyDict_GetItemString(locals, "_extract_top_level_imports");
    if (!extractorFunc)
    {
        PyErr_Clear();
        return missingDistributions;
    }

    CPythonObjectNew extractorArgs(PyTuple_Pack(1, static_cast<PyObject*>(tree)));

    CPythonObjectNew importListObj(extractorArgs ? PyObject_CallObject(extractorFunc, extractorArgs) : nullptr);

    if (!importListObj)
    {
        PyErr_Clear();
        return missingDistributions;
    }

    auto importNames = pyListToStringVector(importListObj);

    for (const auto& importName : importNames)
    {
        if (isImportableModule(importName))
            continue;

        const std::string normalizedImport = normalizeImportName(importName);
        auto it = m_importToDistributionsByCanonicalImport.find(normalizedImport);

        if (it != m_importToDistributionsByCanonicalImport.end() && !it->second.empty())
        {
            for (const auto& dist : it->second)
            {
                if (!isInstalledDistributionCanonical(dist) && seen.insert(dist).second)
                    missingDistributions.push_back(dist);
            }
        }
        else
        {
            if (seen.insert(normalizedImport).second)
                missingDistributions.push_back(normalizedImport);
        }
    }

    return missingDistributions;
}

std::string InstalledPackageChecker::buildRequirementsText() const
{
    std::vector<std::pair<std::string, std::string>> packages(
        m_installedPackageVersionsByCanonicalName.begin(),
        m_installedPackageVersionsByCanonicalName.end()
    );

    std::sort(packages.begin(), packages.end(),
        [](const auto& a, const auto& b) {
            return a.first < b.first;
        });

    std::ostringstream out;
    for (const auto& [name, version] : packages)
    {
        out << name << "==" << version << "\n";
    }

    return out.str();
}

uint64_t InstalledPackageChecker::getNumberOfInstalledPackages()
{
    return m_installedPackageVersionsByCanonicalName.size();
}

bool InstalledPackageChecker::isInstalledDistributionCanonical(const std::string& _canonicalName) const
{
    return m_installedPackageVersionsByCanonicalName.find(_canonicalName) !=
        m_installedPackageVersionsByCanonicalName.end();
}

bool InstalledPackageChecker::isImportableModule(const std::string& _moduleName) const
{
    CPythonObjectNew importlibUtil(PyImport_ImportModule("importlib.util"));
    if (!importlibUtil)
    {
        PyErr_Clear();
        return false;
    }

    CPythonObjectNew findSpec(PyObject_GetAttrString(importlibUtil, "find_spec"));

    if (!findSpec)
    {
        PyErr_Clear();
        return false;
    }

    CPythonObjectNew pyName(PyUnicode_FromString(_moduleName.c_str()));
    if (!pyName)
    {
        PyErr_Clear();
        return false;
    }

    CPythonObjectNew args(PyTuple_Pack(1, static_cast<PyObject*>(pyName)));

    if (!args)
    {
        PyErr_Clear();
        return false;
    }

    CPythonObjectNew spec(PyObject_CallObject(findSpec, args));

    if (!spec)
    {
        PyErr_Clear();
        return false;
    }

    const bool found = (spec != Py_None);
    return found;
}

std::string InstalledPackageChecker::canonicalizePackageName(const std::string& _s)
{
    std::string out;
    out.reserve(_s.size());

    for (char c : _s)
    {
        if (c == '_' || c == '.')
            out.push_back('-');
        else
            out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }

    return out;
}
std::vector<std::string> InstalledPackageChecker::pyListToStringVector(PyObject* _obj)
{
    std::vector<std::string> result;

    if (!_obj || !PyList_Check(_obj))
        return result;

    const Py_ssize_t size = PyList_Size(_obj);
    result.reserve(static_cast<size_t>(size));

    for (Py_ssize_t i = 0; i < size; ++i)
    {
        PyObject* item = PyList_GetItem(_obj, i);
        if (!item)
            continue;

        const char* text = PyUnicode_AsUTF8(item);
        if (text)
            result.emplace_back(text);
    }

    return result;
}

// Helper

std::string InstalledPackageChecker::trim(const std::string& _s)
{
    const auto begin = _s.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos)
        return "";

    const auto end = _s.find_last_not_of(" \t\r\n");
    return _s.substr(begin, end - begin + 1);
}

std::string InstalledPackageChecker::normalizeImportName(const std::string& _s)
{
    std::string out;
    out.reserve(_s.size());

    for (char c : _s)
    {
        if (c == '.')
            break;

        if (c == '-')
            out.push_back('_');
        else
            out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }

    return out;
}
