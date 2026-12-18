// @otlicense
// File: ContextActionHandler.h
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
#include "OTGuiAPI/MenuHandler.h"

namespace ot {
	class NavigationMenuRequestData;
	class GraphicsMenuRequestData;
	class PlotMenuRequestData;
	class TableMenuRequestData;
	class TextEditorMenuRequestData;
	class View3DMenuRequestData;
}

class ContextActionHandler : public ot::MenuHandler
{
	OT_DECL_NOCOPY(ContextActionHandler)
	OT_DECL_NOMOVE(ContextActionHandler)
public:
	ContextActionHandler() = default;
	virtual ~ContextActionHandler() = default;

protected:
	OT_DECL_NODISCARD virtual ot::MenuCfg menuRequested(const ot::MenuRequestEvent& _event) override;

};