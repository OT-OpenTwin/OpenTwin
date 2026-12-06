// @otlicense
// File: UserInputSignalBlocker.h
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
#include "OTWidgets/WidgetTypes.h"

// Qt header
#include <QtCore/qobject.h>

// std header
#include <unordered_set>

namespace ot
{

	class OT_WIDGETS_API_EXPORT UserInputSignalBlocker : public QObject
	{
		OT_DECL_NOCOPY(UserInputSignalBlocker)
		OT_DECL_NOMOVE(UserInputSignalBlocker)
	public:
		UserInputSignalBlocker(QObject* _parent = (QObject*)nullptr);
		virtual ~UserInputSignalBlocker() = default;

		virtual bool eventFilter(QObject* _watched, QEvent* _event) override;

		void addToWhitelist(QObject* _object) { m_whitelist.insert(_object); };
		void removeFromWhitelist(QObject* _object) { m_whitelist.erase(_object); };
		bool isWhitelisted(QObject* _object) const { return m_whitelist.find(_object) != m_whitelist.end(); };

		static bool isUserInputEvent(QEvent* _event);

	private:
		std::unordered_set<QObject*> m_whitelist;
	};

}