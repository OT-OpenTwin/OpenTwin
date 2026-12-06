// @otlicense
// File: GlobalUserInputSignalBlocker.h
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
#include "OTWidgets/BlockAndFilter/UserInputSignalBlocker.h"

namespace ot
{

	class OT_WIDGETS_API_EXPORT GlobalUserInputSignalBlocker
	{
		OT_DECL_NOCOPY(GlobalUserInputSignalBlocker)
		OT_DECL_NOMOVE(GlobalUserInputSignalBlocker)
	public:
		static GlobalUserInputSignalBlocker& instance();

		static void install();
		static void uninstall();

		UserInputSignalBlocker* getBlocker() const { return m_blocker; };
		UserInputSignalBlocker* operator->() const { return m_blocker; };

	private:
		bool m_installed;
		bool m_wasInstalled;
		UserInputSignalBlocker* m_blocker;

		GlobalUserInputSignalBlocker();
		~GlobalUserInputSignalBlocker();
	};

}