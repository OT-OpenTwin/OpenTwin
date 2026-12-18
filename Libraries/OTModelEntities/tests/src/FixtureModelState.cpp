// @otlicense
// File: FixtureModelState.cpp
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

#include "FixtureModelState.h"

std::string FixtureModelState::getPrecedingVersion(const std::string& _currentVersion)
{
	ModelState state(0,0);
	return state.getPrecedingVersion(_currentVersion);
}

std::string FixtureModelState::getProceedingVersion(const std::string& _currentVersion, const std::string& _targetVersion)
{
	ModelState state(0, 0);
	return state.getProceedingVersion(_currentVersion, _targetVersion);
}
