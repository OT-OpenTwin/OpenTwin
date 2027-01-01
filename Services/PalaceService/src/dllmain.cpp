// @otlicense
// File: dllmain.cpp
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

// OpenTwin header
#include "OTSystem/ArchitectureInfo.h"
#include "OTSystem/SystemAPIExport.h"
#include "OTServiceFoundation/Foundation.h"

// Service header
#include "Application.h"

#ifdef OT_OS_WINDOWS
#include <Windows.h>

BOOL APIENTRY DllMain( HMODULE hModule,
                       DWORD  ul_reason_for_call,
                       LPVOID lpReserved
                     )
{
    switch (ul_reason_for_call)
    {
    case DLL_PROCESS_ATTACH:
    case DLL_THREAD_ATTACH:
    case DLL_THREAD_DETACH:
    case DLL_PROCESS_DETACH:
        break;
    }
    return TRUE;
}
#endif // OT_OS_WINDOWS

extern "C"{

	OT_SERVICE_EXPORT const char *performAction(const char * _json, const char * _senderIP)
	{
		return ot::foundation::performAction(_json, _senderIP);
	};

	OT_SERVICE_EXPORT const char *queueAction(const char * _json, const char * _senderIP)
	{
		return ot::foundation::performAction(_json, _senderIP);
	};

	OT_SERVICE_EXPORT const char *getServiceURL(void)
	{
		return ot::foundation::getServiceURL();
	}

	OT_SERVICE_EXPORT void deallocateData(const char * _data)
	{
		if (_data != nullptr)
		{
			delete[] _data;
		}
	};

	// This function is called once upon startup of this service
	OT_SERVICE_EXPORT int init(const char* _ownUrl, const char* _ownName, const char* _unused1, const char* _unused2)
	{
		return ot::foundation::init(_ownUrl, _ownName, _unused1, _unused2, new Application(), false);
	}
}
