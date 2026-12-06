// @otlicense
// File: TicketManager.h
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
#include "Ticket/Ticket.h"
#include "Management/User.h"

// std header
#include <map>
#include <unordered_map>

class TicketManager
{
public:
	explicit TicketManager();

	void setMaxTicketCount(Ticket::TicketType _ticketType, uint32_t _maxCount);

	// ###########################################################################################################################################################################################################################################################################################################################

	// Ticket generation

	void clearTicketsForUser(const User& _authenticatedUser);

	//! @brief Generates a ticket of the specified type for the authenticated user and returns the ticket string if successful, otherwise returns std::nullopt.
	std::optional<std::string> generateTicket(const User& _authenticatedUser, Ticket::TicketType _ticketType);

	//! @brief Consumes a ticket of the specified type and returns the corresponding Ticket object if valid, otherwise returns std::nullopt.
	std::optional<Ticket> consumeTicket(Ticket::TicketType _ticketType, const std::string& _ticket, const std::string& _username);

	// ###########################################################################################################################################################################################################################################################################################################################

private:
	typedef std::unordered_map<std::string, Ticket> TicketMap;
	typedef std::unordered_map<std::string, TicketMap> UserNameToTicketMap;
	typedef std::unordered_map<std::string, std::string> TicketToUserNameMap;

	UserNameToTicketMap m_tickets;
	TicketToUserNameMap m_ticketToUserMap;
	std::map<Ticket::TicketType, uint32_t> m_ticketTypeToMaxCountMap;
	std::map<Ticket::TicketType, uint32_t> m_ticketTypeToValiditySMap;

	// ###########################################################################################################################################################################################################################################################################################################################

	// Private: Ticket management

	TicketMap& getTicketMapForUser(const User& _authenticatedUser);
	uint32_t countGeneratedTickets(const TicketMap& _ticketMap, Ticket::TicketType _ticketType) const;

};