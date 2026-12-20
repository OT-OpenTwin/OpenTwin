// @otlicense
// File: CopyPasteHandler.h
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

#include <map>
#include <set>
#include <string>

#include "OTCore/Geometry/Point2D.h"
#include "OTCommunication/ActionTypes.h"
#include "OTCommunication/Handler/ActionHandler.h"
#include "OTServiceFoundation/BusinessLogicHandler.h"

namespace ot {
	class CopyInformation;
}

class CopyPasteHandler : public ot::ActionHandler
{
public:
	CopyPasteHandler();

	std::string selectedEntitiesSerialiseAction(ot::JsonDocument& _document);
	std::string pasteEntitiesAction(ot::JsonDocument& _document);

private:
	//! @brief Stores the pasted entities. For that new, unique names are created by adding a postfix "_" + str(counter). Pasted DataEntities must have their parent set!
	//! @param _newEntitiesByName Map of newly deserialised entities keyed by UID.
	//! @param _oldUidToNewEntity Mapping from original entity UIDs to newly created entity pointers.
	//! @param _positionDelta Translation offset applied to pasted block and connection positions.
	void storeEntities(std::map<ot::UID, EntityBase*>& _newEntitiesByName, const std::map<ot::UID, EntityBase*>& _oldUidToNewEntity, const ot::Point2DD& _positionDelta);

	//! @brief Adds hidden circuit junction connectors and internal connections belonging to copied blocks.
	//! @param _entitiesToCopy Set of entity UIDs to be serialised for copy; extended in place.
	void collectImplicitBlockAndConnectionEntities(std::set<ot::UID>& _entitiesToCopy) const;

	//! @brief Remaps origin/destination UIDs, connector names, and endpoint coordinates for pasted connections.
	//! @param _newEntitiesByName Map of newly deserialised entities keyed by UID.
	//! @param _oldUidToNewEntity Mapping from original entity UIDs to newly created entity pointers.
	//! @param _positionDelta Translation offset applied to pasted connection endpoint positions.
	void remapPastedConnections(std::map<ot::UID, EntityBase*>& _newEntitiesByName, const std::map<ot::UID, EntityBase*>& _oldUidToNewEntity, const ot::Point2DD& _positionDelta) const;

	//! @brief Retargets pasted block and connection entity paths to the destination graphics scene when pasting across compatible editors.
	//! @param _entityMap Map of newly deserialised entities keyed by UID.
	//! @param _copyInformation Copy/paste metadata containing origin and destination view information.
	void retargetPastedGraphicsEntities(std::map<ot::UID, EntityBase*>& _entityMap, const ot::CopyInformation& _copyInformation) const;

	std::map<ot::UID, EntityBase*> getParentEntities(std::map<ot::UID, EntityBase*>& _newEntitiesByName);
	void markAllChildren(EntityBase* entity, std::set<ot::UID> &childEntities);
	void recursivelyRenameChildren(const std::string& oldName, const std::string& newName, EntityBase* parentEntity);
};
