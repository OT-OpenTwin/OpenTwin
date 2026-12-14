// @otlicense
// File: Application.cpp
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

#include "Application.h"
#include "ModelNotifier.h"
#include "UiNotifier.h"

#include "OTCommunication/ActionTypes.h"
#include "OTCore/Logging/Logger.h"
#include "OTServiceFoundation/UiComponent.h"

Application::Application()
	: ot::ApplicationBase(OT_INFO_SERVICE_TYPE_PALACE, OT_INFO_SERVICE_TYPE_PALACE, new UiNotifier(), new ModelNotifier())
{
	m_addSolverButton = ot::ToolBarButtonCfg("Palace", "Solver", "Create Solver", "Default/AddSolver");
	m_addSolverButton.setButtonLockFlags(ot::LockType::ModelWrite);
	connectToolBarButton(m_addSolverButton, this, &Application::handleAddSolver);

	m_runSolverButton = ot::ToolBarButtonCfg("Palace", "Solver", "Run Solver", "Default/RunSolver");
	m_runSolverButton.setButtonLockFlags(ot::LockType::ModelWrite);
	connectToolBarButton(m_runSolverButton, this, &Application::handleRunSolver);
}

void Application::uiConnected(ot::components::UiComponent* _ui)
{
	enableMessageQueuing(OT_INFO_SERVICE_TYPE_UI, true);

	_ui->addMenuPage("Palace");
	_ui->addMenuGroup("Palace", "Solver");
	_ui->addMenuButton(m_addSolverButton);
	_ui->addMenuButton(m_runSolverButton);

	enableMessageQueuing(OT_INFO_SERVICE_TYPE_UI, false);
}

void Application::modelSelectionChanged(void)
{
}

void Application::handleAddSolver(void)
{
	OT_LOG_I("PalaceService Create Solver triggered (Phase 3 implementation pending).");
}

void Application::handleRunSolver(void)
{
	OT_LOG_I("PalaceService Run Solver triggered (Phase 3 implementation pending).");
}
