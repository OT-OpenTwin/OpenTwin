// @otlicense
// File: Helper.h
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
    static size_t stringHeapSize(const std::string& s)
    {
        // If the string is using the SSO buffer, no heap allocation exists.
        // The threshold is implementation-defined but capacity() == sizeof(s)-1
        // is a reliable indicator on most platforms (MSVC: 15, libstdc++: 15).
        // A portable approach: only count heap bytes beyond what sizeof already covers.
        constexpr size_t ssoCapacity = sizeof(std::string) - 1;
        if (s.capacity() <= ssoCapacity)
            return 0;          // data lives inside the object, already counted
        return s.capacity();   // heap buffer, not yet counted
    }
}

