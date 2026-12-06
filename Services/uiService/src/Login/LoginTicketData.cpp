// @otlicense
// File: LoginTicketData.cpp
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

// Frontend header
#include "Login/LoginTicketData.h"

// OpenTwin header
#include "OTCore/JSON/JSON.h"
#include "OTCommunication/ActionTypes.h"

#include <QtCore/qurl.h>

void LoginTicketData::addToJsonObject(ot::JsonValue& _jsonObject, ot::JsonAllocator& _allocator) const
{
	_jsonObject.AddMember(OT_ACTION_PARAM_Ticket, ot::JsonString(m_loginTicket, _allocator), _allocator);
	_jsonObject.AddMember(OT_ACTION_PARAM_Username, ot::JsonString(m_gssPort, _allocator), _allocator);
	_jsonObject.AddMember(OT_ACTION_PARAM_SERVICE_GSS_Host, ot::JsonString(m_gssHost, _allocator), _allocator);
	_jsonObject.AddMember(OT_ACTION_PARAM_SERVICE_GSS_Port, ot::JsonString(m_gssPort, _allocator), _allocator);
}

void LoginTicketData::setFromJsonObject(const ot::ConstJsonObject& _jsonObject)
{
	m_loginTicket = ot::json::getString(_jsonObject, OT_ACTION_PARAM_Ticket);
	m_username = ot::json::getString(_jsonObject, OT_ACTION_PARAM_Username);

	if (_jsonObject.HasMember(OT_ACTION_PARAM_SERVICE_GSS_URL))
	{
		std::string url = ot::json::getString(_jsonObject, OT_ACTION_PARAM_SERVICE_GSS_URL);
		QUrl qurl(QString::fromStdString(url));
		m_gssHost = qurl.host().toStdString();
		m_gssPort = std::to_string(qurl.port());
	}
	else
	{
		m_gssHost = ot::json::getString(_jsonObject, OT_ACTION_PARAM_SERVICE_GSS_Host);
		m_gssPort = ot::json::getString(_jsonObject, OT_ACTION_PARAM_SERVICE_GSS_Port);
	}
}

bool LoginTicketData::isValid() const
{
	return !m_gssHost.empty()
		&& !m_gssPort.empty()
		&& !m_loginTicket.empty()
		&& !m_username.empty();
}