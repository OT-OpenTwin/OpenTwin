// @otlicense
// File: SystemInformationPrivate.h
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
#include "OTSystem/ArchitectureInfo.h"

#if defined(OT_OS_WINDOWS)
#include <pdh.h>
#endif

namespace ot
{
	class SystemInformation;

	class SystemInformationPrivate
	{
	public:
		~SystemInformationPrivate() = default;
	private:
		SystemInformationPrivate() = default;
		SystemInformationPrivate(const SystemInformationPrivate&) = default;
		SystemInformationPrivate(SystemInformationPrivate&&) noexcept = default;
		SystemInformationPrivate& operator=(const SystemInformationPrivate&) = default;
		SystemInformationPrivate& operator=(SystemInformationPrivate&&) noexcept = default;

		friend class SystemInformation;

		bool initialized = false;

#if defined(OT_OS_WINDOWS)
		PDH_HQUERY cpuQuery = 0;
		PDH_HCOUNTER cpuTotal = 0;
		ULARGE_INTEGER lastCPU = { 0 };
		ULARGE_INTEGER lastSysCPU = { 0 };
		ULARGE_INTEGER lastUserCPU = { 0 };
		int numProcessors = 0;
		HANDLE self = nullptr;

#elif defined(OT_OS_LINUX)
		unsigned long long lastTotalTicks = 0;
		unsigned long long lastIdleTicks = 0;
		long lastCPU = 0;
		long lastSysCPU = 0;
		long lastUserCPU = 0;
		int numProcessors = 0;
#endif
	};

}