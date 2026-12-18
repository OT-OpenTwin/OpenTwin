// @otlicense
// File: Authentication.h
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

#include "Login/LoginData.h"
#include "OTCore/JSON/JSON.h"
namespace ot
{
	namespace Authentication
	{
		std::optional<std::string> loginSSO(LoginData& _loginData, std::string& _customTitle, std::string& _customMsg);
		std::optional<std::string> refreshToken(LoginData& _loginData);
		bool validateAndRefreshToken(LoginData& _loginData);
		void addAuthenticationData(const LoginData& _loginData, ot::JsonDocument& _doc);
	}
}
