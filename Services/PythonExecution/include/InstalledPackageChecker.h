// @otlicense
// File: InstalledPackageChecker.h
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

#pragma once
#include <string>
#include <vector>
#include <unordered_map>
#include <Python.h>

class InstalledPackageChecker
{
public:
    bool refreshPackageCaches();

    bool isRequirementSatisfied(const std::string& _requirementLine) const;

    std::vector<std::string> findMissingDistributionsForScriptImports(const std::string& _scriptText) const;
    std::string buildRequirementsText() const;
    uint64_t getNumberOfInstalledPackages();
private:
    std::unordered_map<std::string, std::string> m_installedPackageVersionsByCanonicalName;
    //import names and distribution names are not guaranteed to be the same.
    std::unordered_map<std::string, std::vector<std::string>> m_importToDistributionsByCanonicalImport;

    static std::string trim(const std::string& _s);
    static std::string normalizeImportName(const std::string& _s);
    static std::vector<std::string> pyListToStringVector(PyObject* _obj);

    bool isInstalledDistributionCanonical(const std::string& _canonicalName) const;
    bool isImportableModule(const std::string& _moduleName) const;

    std::string canonicalizePackageName(const std::string& _s);
};

