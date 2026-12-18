// @otlicense
// File: ComplexArrowPlotTest.cpp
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

#include <gtest/gtest.h>
#include "OTModelEntities/EntityVisVtkVectorVolumeComplex.h"
#include "OTModelEntities/Properties/PropertiesVisCartesianVector.h"

TEST(ComplexArrowPlot, RestrictsQuantitiesOnlyForArrows)
{
	EntityVisVtkVectorVolumeComplex view;
	view.setResultType(EntityResultBase::CARTESIAN_NODE);
	view.createProperties();
	PropertiesVisCartesianVector vis;
	auto* type = dynamic_cast<EntityPropertiesSelection*>(view.getProperties().getProperty(vis.GetNameVisType()));
	auto* quantity = dynamic_cast<EntityPropertiesSelection*>(view.getProperties().getProperty(vis.GetNameVisQuantity()));
	ASSERT_NE(type, nullptr);
	ASSERT_NE(quantity, nullptr);
	EXPECT_EQ(quantity->getOptions().size(), 3u);

	for (const auto& arrows : { vis.GetValueArrows2D(), vis.GetValueArrows3D() })
	{
		for (const auto& scalar : { vis.GetValueQuantityMag(), vis.GetValueQuantityPhase() })
		{
			type->setValue(vis.GetValueContour2D());
			view.updatePropertyVisibilities();
			ASSERT_EQ(quantity->getOptions().size(), 5u);
			quantity->setValue(scalar);
			view.updatePropertyVisibilities();
			EXPECT_EQ(quantity->getValue(), scalar);

			type->setValue(arrows);
			view.updatePropertyVisibilities();
			EXPECT_EQ(quantity->getValue(), vis.GetValueQuantityPhaseProjected());
			const auto& options = quantity->getOptions();
			ASSERT_EQ(options.size(), 3u);
			EXPECT_EQ(options[0].first, vis.GetValueQuantityReal());
			EXPECT_EQ(options[1].first, vis.GetValueQuantityImag());
			EXPECT_EQ(options[2].first, vis.GetValueQuantityPhaseProjected());
		}
	}
}
