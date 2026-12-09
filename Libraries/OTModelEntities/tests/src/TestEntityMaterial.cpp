// @otlicense
// File: TestEntityMaterial.cpp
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

#include "OTModelEntities/EntityMaterial.h"

#include <bsoncxx/builder/basic/document.hpp>
#include <bsoncxx/builder/basic/kvp.hpp>
#include <bsoncxx/json.hpp>
#include <gtest/gtest.h>

TEST(EntityMaterialTest, LoadingLegacyMaterialDoesNotMarkItModified)
{
	using bsoncxx::builder::basic::kvp;
	EntityMaterial legacy;
	legacy.createProperties();
	ASSERT_TRUE(legacy.getProperties().deleteProperty("Mass density", "Structural"));
	ASSERT_TRUE(legacy.getProperties().deleteProperty("Thermal Conductivity", "Thermal"));
	auto stored = bsoncxx::builder::basic::make_document(
		kvp("SchemaVersion_EntityMaterial", 1),
		kvp("EntityID", 10LL),
		kvp("Version", 1LL),
		kvp("Name", "Materials/Legacy"),
		kvp("initiallyHidden", false),
		kvp("Properties", bsoncxx::from_json(legacy.getProperties().createJSON(nullptr, false)))
	);

	EntityMaterial material;
	std::map<ot::UID, EntityBase*> entities;
	material.restoreFromDataBase(nullptr, nullptr, nullptr, stored.view(), entities);

	EXPECT_NE(material.getProperties().getProperty("Mass density", "Structural"), nullptr);
	const auto* conductivity = dynamic_cast<const EntityPropertiesDouble*>(material.getProperties().getProperty("Thermal Conductivity", "Thermal"));
	ASSERT_NE(conductivity, nullptr);
	EXPECT_DOUBLE_EQ(conductivity->getValue(), 0.0);
	EXPECT_FALSE(material.getModified());
}

TEST(EntityMaterialTest, MovesStoredElectromagneticDensityToStructural)
{
	using bsoncxx::builder::basic::kvp;
	EntityMaterial legacy;
	legacy.createProperties();
	ASSERT_TRUE(legacy.getProperties().deleteProperty("Mass density", "Structural"));
	auto* oldDensity = EntityPropertiesDouble::createProperty("Electromagnetic", "Mass density", 7850.0, "Material Types", legacy.getProperties());
	oldDensity->setSuffix("kg/m^3");
	auto stored = bsoncxx::builder::basic::make_document(
		kvp("SchemaVersion_EntityMaterial", 1),
		kvp("EntityID", 10LL),
		kvp("Version", 1LL),
		kvp("Name", "Materials/Legacy"),
		kvp("initiallyHidden", false),
		kvp("Properties", bsoncxx::from_json(legacy.getProperties().createJSON(nullptr, false)))
	);

	EntityMaterial material;
	std::map<ot::UID, EntityBase*> entities;
	material.restoreFromDataBase(nullptr, nullptr, nullptr, stored.view(), entities);

	const auto* density = dynamic_cast<const EntityPropertiesDouble*>(material.getProperties().getProperty("Mass density", "Structural"));
	ASSERT_NE(density, nullptr);
	EXPECT_EQ(density->getSuffix(), "kg/m^3");
	EXPECT_DOUBLE_EQ(material.getMassDensity(), 7850.0);
	EXPECT_EQ(material.getProperties().getProperty("Mass density", "Electromagnetic"), nullptr);
	EXPECT_FALSE(material.getModified());
}

TEST(EntityMaterialTest, ProcessingDensityEditClearsPendingPropertyUpdate)
{
	EntityMaterial material;
	material.createProperties();
	material.resetModified();

	auto* density = dynamic_cast<EntityPropertiesDouble*>(material.getProperties().getProperty("Mass density", "Structural"));
	ASSERT_NE(density, nullptr);
	density->setValue(1000.0);
	material.updateFromProperties();

	EXPECT_DOUBLE_EQ(material.getMassDensity(), 1000.0);
	EXPECT_TRUE(material.getModified());
	EXPECT_FALSE(material.getProperties().anyPropertyNeedsUpdate());

	material.resetModified();
	EXPECT_FALSE(material.getModified());
}
