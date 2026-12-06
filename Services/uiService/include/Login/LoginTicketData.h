// @otlicense
// File: LoginTicketData.h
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

// OpenTwin header
#include "OTCore/Serializable.h"

class LoginTicketData : public ot::Serializable
{
	OT_DECL_DEFCOPY(LoginTicketData)
	OT_DECL_DEFMOVE(LoginTicketData)
public:
	explicit LoginTicketData() = default;
	~LoginTicketData() {};

	// ###########################################################################################################################################################################################################################################################################################################################

	// JSON serialization

	virtual void addToJsonObject(ot::JsonValue& _jsonObject, ot::JsonAllocator& _allocator) const override;
	virtual void setFromJsonObject(const ot::ConstJsonObject& _jsonObject) override;

	// ###########################################################################################################################################################################################################################################################################################################################

	// Setter / Getter

	void setGssHost(const std::string& _host) { m_gssHost = _host; };
	const std::string& getGssHost() const { return m_gssHost; };

	void setGssPort(const std::string& _port) { m_gssPort = _port; };
	const std::string& getGssPort() const { return m_gssPort; };

	void setLoginTicket(const std::string& _ticket) { m_loginTicket = _ticket; };
	const std::string& getLoginTicket() const { return m_loginTicket; };

	void setUsername(const std::string& _username) { m_username = _username; };
	const std::string& getUsername() const { return m_username; };

	bool isValid() const;

private:
	std::string m_gssHost;
	std::string m_gssPort;
	std::string m_loginTicket;
	std::string m_username;
};