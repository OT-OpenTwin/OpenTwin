// @otlicense
// File: ContourPlotTest.cpp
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
#include "OTModelEntities/Properties/Items/EntityPropertiesSelection.h"
#include "OTModelEntities/Properties/PropertiesVisCartesianVector.h"
#include "OTModelEntities/EntityVisUnstructuredScalarSurface.h"
#include "OTModelEntities/EntityVisUnstructuredScalarVolume.h"
#include "OTModelEntities/EntityVisUnstructuredVectorVolume.h"
#include "OTModelEntities/EntityVisVtkScalarVolume.h"
#include "OTModelEntities/EntityVisVtkVectorVolumeComplex.h"
#include "OTModelEntities/EntityVisVtkVectorVolumeTime.h"

namespace
{
	template <class View>
	void checkIsolines(EntityResultBase::tResultType type)
	{
		View view;
		view.setResultType(type);
		view.createProperties();
		auto* show = dynamic_cast<EntityPropertiesBoolean*>(view.getProperties().getProperty("Show Isolines"));
		ASSERT_NE(show, nullptr);
		EXPECT_FALSE(show->getValue());
		show->setValue(true);
		view.updatePropertyVisibilities();
		EXPECT_TRUE(show->getValue());
	}
}

TEST(ContourPlot, IsolinesDefaultOffAndCanBeEnabled)
{
	checkIsolines<EntityVisUnstructuredScalarSurface>(EntityResultBase::UNSTRUCTURED_SCALAR);
	checkIsolines<EntityVisUnstructuredScalarVolume>(EntityResultBase::UNSTRUCTURED_SCALAR);
	checkIsolines<EntityVisUnstructuredVectorVolume>(EntityResultBase::UNSTRUCTURED_VECTOR);
	checkIsolines<EntityVisVtkScalarVolume>(EntityResultBase::CARTESIAN_NODE);
	checkIsolines<EntityVisVtkVectorVolumeComplex>(EntityResultBase::CARTESIAN_CELL);
	checkIsolines<EntityVisVtkVectorVolumeTime>(EntityResultBase::CARTESIAN_CELL);
}

TEST(ContourPlot, SmoothingOnlyForCartesianSurfaceContours)
{
	PropertiesVisCartesianVector names;
	auto check = [&](auto& view)
	{
		view.setResultType(EntityResultBase::CARTESIAN_NODE);
		view.createProperties();
		auto* mode = dynamic_cast<EntityPropertiesSelection*>(view.getProperties().getProperty(names.GetNameVisType()));
		auto* smoothing = dynamic_cast<EntityPropertiesSelection*>(view.getProperties().getProperty("Smoothing", "Contour"));
		ASSERT_NE(mode, nullptr);
		ASSERT_NE(smoothing, nullptr);
		EXPECT_EQ(smoothing->getOptions().size(), 4);
		EXPECT_EQ(smoothing->getValue(), "Low");
		mode->setValue(names.GetValueContour3D());
		view.updatePropertyVisibilities();
		EXPECT_TRUE(smoothing->getVisible());
		smoothing->setValue("High");
		mode->setValue(names.GetValueContour2D());
		view.updatePropertyVisibilities();
		EXPECT_FALSE(smoothing->getVisible());
		mode->setValue(names.GetValueContour3D());
		view.updatePropertyVisibilities();
		EXPECT_EQ(smoothing->getValue(), "High");
	};
	EntityVisVtkVectorVolumeTime time;
	check(time);
	EntityVisVtkVectorVolumeComplex field;
	check(field);
	auto* quantity = dynamic_cast<EntityPropertiesSelection*>(field.getProperties().getProperty(names.GetNameVisQuantity()));
	ASSERT_NE(quantity, nullptr);
	quantity->setValue(names.GetValueQuantityPhase());
	field.updatePropertyVisibilities();
	EXPECT_FALSE(field.getProperties().getProperty("Smoothing", "Contour")->getVisible());
}
