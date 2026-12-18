// @otlicense
// File: EntityBlockRefinement.h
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

#include "OTBlockEntities/Pipeline/EntityBlockPipelineBase.h"
class OT_BLOCKENTITIES_API_EXPORT EntityBlockRefinement : public ot::EntityBlockPipelineBase
{
public:
	EntityBlockRefinement() : EntityBlockRefinement(0, nullptr, nullptr, nullptr) {};
	EntityBlockRefinement(ot::UID ID, EntityBase* parent, EntityObserver* obs, ModelState* ms);

	static std::string className() { return "EntityBlockRefinement"; }
	virtual std::string getClassName(void) const override { return EntityBlockRefinement::className(); };
	virtual entityType getEntityType(void) const override { return TOPOLOGY; }
	
	virtual ot::GraphicsConnectionCfg::ConnectionShape getDefaultConnectionShape() const override { return ot::GraphicsConnectionCfg::ConnectionShape::SmoothLine; };
	
	static std::string getIconName() { return "Database_access.svg"; }
	ot::GraphicsItemCfg* createBlockCfg() override;

	void createProperties();

	std::string getSelectedZone();
	std::string getOutputConnectorName() { return m_outputConnector.getConnectorName(); }

private:	
	ot::Connector m_outputConnector;
};
