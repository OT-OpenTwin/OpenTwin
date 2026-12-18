// @otlicense
// File: SingleSignOn_Client.h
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
#include "OTSystem/SingleSignOn/SingleSignOn_State.h"

namespace ot {
    class OT_SYS_API_EXPORT SingleSignOn_Client
    {
    public:
        SingleSignOn_Client(const std::wstring& _servicePrincipleName = L"");
        static std::wstring getActiveUserName();

        // If the token is an empty string, we generate the initial token.
		std::string generateToken(const std::string& _receivedToken);
        std::string getStateString() const { return m_state.getStateString(); }
        bool stateOK() const { return m_state.stateOK(); }
        bool stateContinueNeeded() const { return m_state.stateContinueNeeded(); }
    private:
        SingleSignOn_State m_state;
    };
}