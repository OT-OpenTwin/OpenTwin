// @otlicense
// File: Application.h
// 
// License:
// Copyright 2026 by OpenTwin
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

// OpenTwin headers
#include "OTGuiAPI/ButtonHandler.h"
#include "OTServiceFoundation/ApplicationBase.h"

class Application : public ot::ApplicationBase, public ot::ButtonHandler
{
public:
	Application();
	virtual ~Application() = default;

	virtual void uiConnected(ot::components::UiComponent* _ui) override;
	virtual void modelSelectionChanged(void) override;

private:
	void handleAddSolver(void);
	void handleRunSolver(void);

	ot::ToolBarButtonCfg m_addSolverButton;
	ot::ToolBarButtonCfg m_runSolverButton;
};
