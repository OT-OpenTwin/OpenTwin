// @otlicense
// File: AuthContext.h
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

// Auth header
#include "AccessToken/AccessTokenManager.h"
#include "SSO/SSOBuffer.h"
#include "Ticket/TicketManager.h"
#include "UserSession/UserSessionManager.h"

class AuthContext
{
	OT_DECL_NOCOPY(AuthContext)
	OT_DECL_NOMOVE(AuthContext)
public:
	explicit AuthContext();
	~AuthContext() = default;
	
	bool initialize();

	AccessTokenManager& getAccessTokenManager() { return m_accessTokenManager; };
	const AccessTokenManager& getAccessTokenManager() const { return m_accessTokenManager; };
	
	SSOBuffer& getSSOBuffer() { return m_ssoBuffer; };
	const SSOBuffer& getSSOBuffer() const { return m_ssoBuffer; };

	TicketManager& getTicketManager() { return m_ticketManager; };
	const TicketManager& getTicketManager() const { return m_ticketManager; };

	UserSessionManager& getUserSessionManager() { return m_userSessionManager; };
	const UserSessionManager& getUserSessionManager() const { return m_userSessionManager; };

private:
	AccessTokenManager m_accessTokenManager;
	SSOBuffer m_ssoBuffer;
	TicketManager m_ticketManager;
	UserSessionManager m_userSessionManager;
};