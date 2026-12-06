// @otlicense
// File: UserSession.cpp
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

// Auth header
#include "UserSession/UserSession.h"

// OpenTwin header
#include "OTSystem/DateTime.h"

UserSession::UserSession(const std::string& _sessionName, const std::string& _token, int64_t _validityInSeconds)
	: m_name(_sessionName), m_token(_token), m_expirationTime(ot::DateTime::msSinceEpoch() + (_validityInSeconds * 1000))
{}

bool UserSession::isExpired() const
{
	int64_t currentTime = ot::DateTime::msSinceEpoch();
	return currentTime >= m_expirationTime;
}

void UserSession::updateExpirationTime(int64_t _validityInSeconds)
{
	m_expirationTime = ot::DateTime::msSinceEpoch() + (_validityInSeconds * 1000);
}