// @otlicense
// File: MongoSessionFunctions.h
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
#include "Management/User.h"
#include "Management/Group.h"

// MongoDB header
#include <bsoncxx/json.hpp>
#include <bsoncxx/types.hpp>
#include <bsoncxx/builder/stream/array.hpp>
#include <bsoncxx/builder/stream/helpers.hpp>
#include <bsoncxx/builder/stream/document.hpp>
#include <mongocxx/uri.hpp>
#include <mongocxx/stdx.hpp>
#include <mongocxx/client.hpp>
#include <mongocxx/instance.hpp>

// std header
#include <vector>
#include <cstdint>
#include <iostream>

using bsoncxx::builder::stream::close_array;
using bsoncxx::builder::stream::close_document;
using bsoncxx::builder::stream::document;
using bsoncxx::builder::stream::finalize;
using bsoncxx::builder::stream::open_array;
using bsoncxx::builder::stream::open_document;
using bsoncxx::document::value;
using bsoncxx::document::view;
using bsoncxx::document::element;

class MongoSessionFunctions
{
	OT_DECL_STATICONLY(MongoSessionFunctions)
public:
	static std::string createSession(const std::string& _username, const std::string& _sessionToken, mongocxx::client& _adminClient);
	static std::string refreshSession(const std::string& _sessionName, mongocxx::client& _adminClient);
	static void removeOldSessionsInDatabase(mongocxx::client& _adminClient);
	static void removeSession(const std::string& _sessionName, mongocxx::client& _adminClient);

	static std::string generateUniqueSessionName(const std::string& _username, mongocxx::client& _adminClient);

};
