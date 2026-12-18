// @otlicense
// File: SSOUser.h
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
#include "OTSystem/SingleSignOn/LogInInfos.h"
#include "SSOSessionToken.h"
class SSOUser
{
public: 
	//! @brief Generates a session token for the user and stores the login information.
	SSOUser(const ot::LogInInfos& _logInInfos);
	SSOUser(const SSOUser& _user) = delete;
	SSOUser(SSOUser&& _user) = default;
	SSOUser& operator=(const SSOUser& _user) = delete;
	SSOUser& operator=(SSOUser&& _user) = default;

	ot::SSOSessionToken& getSessionToken() { return m_sessionToken; }
	std::string getUserName() const { return m_logInInfos.m_userName; }
private:
	ot::LogInInfos m_logInInfos;
	ot::SSOSessionToken m_sessionToken;
};
