// @otlicense
// File: EntityWaveguidePort.h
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
#pragma warning(disable : 4251)

// OpenTwin header
#include "OTCADEntities/EntityFaceAnnotation.h"
#include "OTCADEntities/CADModelEntitiesAPIExport.h"

// std header
#include <string>

class OT_CADENTITIES_API_EXPORT EntityWaveguidePort : public EntityFaceAnnotation
{
public:
	EntityWaveguidePort();
	EntityWaveguidePort(ot::UID ID, EntityBase *parent, EntityObserver *obs, ModelState *ms);
	virtual ~EntityWaveguidePort();

	virtual bool updateFromProperties(void) override;

	virtual void storeToDataBase(void) override;

	static std::string className() { return "EntityWaveguidePort"; };
	virtual std::string getClassName(void) const override { return EntityWaveguidePort::className(); };

	virtual entityType getEntityType(void) const override { return TOPOLOGY; };

	virtual void postGeometryUpdates(void) override;
	virtual void setName(const std::string& _name) override;

protected:
	explicit EntityWaveguidePort(bool general);

private:
	void createProperties(bool general = false);
	virtual int getSchemaVersion(void) override { return 1; };
	virtual void addStorageData(bsoncxx::builder::basic::document &storage) override;
	virtual void readSpecificDataFromDataBase(const bsoncxx::document::view &doc_view, std::map<ot::UID, EntityBase *> &entityMap) override;
	void setTextStringFromName(void);
};

class OT_CADENTITIES_API_EXPORT EntityGeneralWaveguidePort : public EntityWaveguidePort
{
public:
	EntityGeneralWaveguidePort() : EntityWaveguidePort(true) {}
	static std::string className() { return "EntityGeneralWaveguidePort"; }
	std::string getClassName() const override { return className(); }
};

