// @otlicense
// File: GroupInfos.h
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
namespace ot
{
    struct GroupInfo
    {
        std::string m_name;
        std::string m_domain;
        std::string m_sidType;
        bool m_mandatory = false;
        bool m_enabled = false;
        bool m_byDefault = false;
        bool m_owner = false;
        bool m_logonId = false;

        std::string fullyQualifiedName() const
        {
            return m_domain.empty() ? m_name : m_domain + "\\" + m_name;
        }
    };
}
