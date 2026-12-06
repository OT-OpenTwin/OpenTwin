// @otlicense
// File: Ticket.cpp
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
#include "Ticket/Ticket.h"

// OpenTwin header
#include "OTSystem/DateTime.h"
#include "OTSystem/RandomNumber/RandomNumberProvider.h"
#include "OTCore/String.h"
#include "OTCore/Logging/Logger.h"
#include "OTCrypto/CryptoDefaults.h"
#include "OTCommunication/ActionTypes.h"

// ###########################################################################################################################################################################################################################################################################################################################

// Static functions

std::string Ticket::toString(TicketType _ticketType)
{
	switch (_ticketType)
	{
	case Ticket::Login: return OT_TICKET_TYPE_Login;
	case Ticket::Gateway: return OT_TICKET_TYPE_Gateway;
	case Ticket::Invalid:
		OTAssert(0, "Invalid ticket type should not be serialized.");
		OT_LOG_W("Invalid ticket type should not be serialized.");
		return "Invalid";
	default:
		OT_LOG_ES("Unknown ticket type (" << static_cast<uint32_t>(_ticketType) << ")");
		return "Invalid";
	}
}

Ticket::TicketType Ticket::stringToTicketType(const std::string& _ticketTypeString)
{
	if (_ticketTypeString == OT_TICKET_TYPE_Gateway)
	{
		return TicketType::Gateway;
	}
	else if (_ticketTypeString == OT_TICKET_TYPE_Login)
	{
		return TicketType::Login;
	}
	else
	{
		OT_LOG_E("Unknown ticket type \"" + _ticketTypeString + "\"");
	}

	return TicketType::Invalid;
}

// ###########################################################################################################################################################################################################################################################################################################################

// Constructor / Destructor

Ticket::Ticket()
	: m_type(TicketType::Invalid)
	, m_expirationTime(0)
{}

Ticket::Ticket(TicketType _type, uint32_t _validityDurationSeconds, const std::string& _userName)
	: m_type(_type)
	, m_userName(_userName)
	, m_expirationTime(ot::DateTime::msSinceEpoch() + static_cast<int64_t>((_validityDurationSeconds * 1000)))
{
	m_ticket = ot::String::toHexString(ot::RandomNumberProvider::createRandomBytes(ot::CryptoDefaults::ticketLength()));
}

bool Ticket::isValid(const std::string & _ticket, TicketType _ticketType) const
{
	return m_ticket == _ticket
		&& m_type == _ticketType
		&& ot::DateTime::msSinceEpoch() < m_expirationTime;
}
