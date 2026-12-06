// @otlicense
// File: CryptoDefaults.h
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
#include "OTCore/OTClassHelper.h"
#include "OTCrypto/CryptoAPIExport.h"

namespace ot
{

    class CryptoDefaults
    {
        OT_DECL_STATICONLY(CryptoDefaults)
    public:

        // Token Lenghts (bytes)

        static constexpr uint32_t accessTokenLength() { return 32; }

		// Ticket Lenghts (bytes)

        static constexpr uint32_t ticketIDLength() { return 16; }
		static constexpr uint32_t ticketLength() { return 32; }

		// User Session Lenghts (bytes)

        static constexpr uint32_t userSessionIDLength() { return 32; }
        static constexpr uint32_t userSessionTokenLength() { return 32; }
		static constexpr uint32_t userSessionPasswordLength() { return 32; }

		// Challenge Lenghts (bytes)

        static constexpr uint32_t challengeLength() { return 32; }
		static constexpr uint32_t challengeIDLength() { return 16; }

		// In Session Ticket Lenghts (bytes)

		static constexpr uint32_t inSessionTicketLength() { return 32; }

    };

}