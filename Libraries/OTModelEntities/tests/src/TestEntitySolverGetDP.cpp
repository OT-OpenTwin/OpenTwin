// @otlicense
// File: TestEntitySolverGetDP.cpp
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

#include "OTModelEntities/EntitySolverGetDP.h"
#include "OTModelEntities/EntityUnits.h"

#include <bsoncxx/builder/basic/document.hpp>
#include <bsoncxx/builder/basic/kvp.hpp>
#include <bsoncxx/json.hpp>
#include <gtest/gtest.h>

TEST(EntitySolverGetDPTest, LegacySolverCanSwitchToStationaryThermal)
{
	using bsoncxx::builder::basic::kvp;
	EntitySolverGetDP legacy;
	std::string meshFolderName, meshName;
	ot::UID meshFolderID = 0, meshID = 0;
	legacy.createProperties(meshFolderName, meshFolderID, meshName, meshID);
	auto* legacyType = dynamic_cast<EntityPropertiesSelection*>(legacy.getProperties().getProperty("Problem type", "General"));
	ASSERT_NE(legacyType, nullptr);
	legacyType->resetOptions(std::list<std::string>{ "Electrostatics" });
	auto* legacyPotential = dynamic_cast<EntityPropertiesDouble*>(legacy.getProperties().getProperty("Boundary potential", "Electrostatics"));
	ASSERT_NE(legacyPotential, nullptr);
	legacyPotential->setValue(12.0);
	ASSERT_TRUE(legacy.getProperties().deleteProperty("Boundary Temperature", EntitySolverGetDP::ThermalStationary));
	EntityPropertiesDouble::createProperty(EntitySolverGetDP::ThermalStationary, "Meters per mesh unit", 0.001, "GetDPSolver", legacy.getProperties());

	auto stored = bsoncxx::builder::basic::make_document(
		kvp("SchemaVersion_EntitySolverGetDP", 1),
		kvp("EntityID", 10LL),
		kvp("Version", 1LL),
		kvp("Name", "Solvers/GetDP1"),
		kvp("initiallyHidden", false),
		kvp("Properties", bsoncxx::from_json(legacy.getProperties().createJSON(nullptr, false)))
	);

	EntitySolverGetDP solver;
	std::map<ot::UID, EntityBase*> entities;
	solver.restoreFromDataBase(nullptr, nullptr, nullptr, stored.view(), entities);
	auto* problemType = dynamic_cast<EntityPropertiesSelection*>(solver.getProperties().getProperty("Problem type", "General"));
	auto* potential = dynamic_cast<EntityPropertiesDouble*>(solver.getProperties().getProperty("Boundary potential", "Electrostatics"));
	auto* boundaryTemperature = dynamic_cast<EntityPropertiesDouble*>(solver.getProperties().getProperty("Boundary Temperature", EntitySolverGetDP::ThermalStationary));
	EXPECT_EQ(solver.getProperties().getProperty("Meters per mesh unit", EntitySolverGetDP::ThermalStationary), nullptr);
	ASSERT_NE(problemType, nullptr);
	ASSERT_NE(potential, nullptr);
	ASSERT_NE(boundaryTemperature, nullptr);
	EXPECT_EQ(problemType->getOptionStrings(), (std::vector<std::string>{ "Electrostatics", EntitySolverGetDP::ThermalStationary }));
	EXPECT_EQ(problemType->getValue(), "Electrostatics");
	EXPECT_DOUBLE_EQ(potential->getValue(), 12.0);
	EXPECT_TRUE(potential->getVisible());
	EXPECT_FALSE(boundaryTemperature->getVisible());
	EXPECT_DOUBLE_EQ(boundaryTemperature->getValue(), 0.0);
	EXPECT_FALSE(solver.getModified());

	ASSERT_TRUE(problemType->setValue(EntitySolverGetDP::ThermalStationary));
	solver.getProperties().checkWhetherUpdateNecessary();
	EXPECT_TRUE(solver.updateFromProperties());
	EXPECT_TRUE(boundaryTemperature->getVisible());
	EXPECT_FALSE(potential->getVisible());
}

TEST(EntityUnitsTest, ConvertsConfiguredTemperatureUnitsToKelvin)
{
	EntityUnits units;
	units.createProperties();
	auto* temperature = dynamic_cast<EntityPropertiesSelection*>(units.getProperties().getProperty("Temperature", "Units"));
	ASSERT_NE(temperature, nullptr);

	std::string unit;
	double value = -40.0;
	units.TurnToSITemperature(value, unit);
	EXPECT_EQ(unit, "degC");
	EXPECT_DOUBLE_EQ(value, 233.15);

	temperature->setValue("degF");
	value = 212.0;
	units.TurnToSITemperature(value, unit);
	EXPECT_EQ(unit, "degF");
	EXPECT_DOUBLE_EQ(value, 373.15);

	temperature->setValue("K");
	value = 300.0;
	units.TurnToSITemperature(value, unit);
	EXPECT_EQ(unit, "K");
	EXPECT_DOUBLE_EQ(value, 300.0);
}
