// @otlicense
// File: SingleSignOn_Server.cpp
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

#include "OTSystem/ArchitectureInfo.h"

#if defined(OT_OS_WINDOWS)
#include "OTSystem/SingleSignOn/SingleSignOn_Server.h"
#include <cassert>

ot::SingleSignOn_Server::SingleSignOn_Server(const std::wstring& _servicePrincipleName)
    : m_state(SECPKG_CRED_INBOUND, _servicePrincipleName)
{
    if (!m_state.stateOK())
    {
        throw std::exception("AcquireCredentialsHandle inbound failed");
    }
    m_state.setFirstCall(false);
}

std::string ot::SingleSignOn_Server::processToken(const std::string& _receivedEncodedToken)
{
    
    std::vector<unsigned char> receivedEncodedToken = SingleSignOn_State::decode(_receivedEncodedToken);
    std::vector<unsigned char> serverResponseToken;
     if (m_state.processToken(receivedEncodedToken, serverResponseToken))
     {
		 std::string encryptedToken = SingleSignOn_State::encode(serverResponseToken);
         std::vector<unsigned char> decryptedToken = SingleSignOn_State::decode(encryptedToken);
         assert(serverResponseToken == decryptedToken);
         return encryptedToken;
	 }
    return std::string();
}

ot::LogInInfos ot::SingleSignOn_Server::processLoggedInUserInfo()
{
    ot::LogInInfos logiInfos;
    m_state.readUserName(logiInfos);
    m_state.readUserGroups(logiInfos);
	m_state.readPackageInfo(logiInfos);
    return logiInfos;
}


#endif // OT_OS_WINDOWS
