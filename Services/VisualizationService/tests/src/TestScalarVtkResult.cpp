// @otlicense
// File: TestScalarVtkResult.cpp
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

#include "DataSourceItemFactory.h"
#include "DataSourceVtkScalar.h"
#include "VtkDriver.h"
#include "VtkDriverFactory.h"

#include "OTCommunication/ActionTypes.h"
#include "OTModelEntities/EntityResultVtkScalar.h"
#include "OTModelEntities/EntityVisVtkScalarVolume.h"

#include <bsoncxx/builder/basic/document.hpp>
#include <bsoncxx/builder/basic/kvp.hpp>
#include <gtest/gtest.h>
#include <vtkCellData.h>
#include <vtkDoubleArray.h>
#include <vtkNew.h>
#include <vtkPointData.h>
#include <vtkRectilinearGrid.h>
#include <vtkXMLRectilinearGridWriter.h>
#include <osgDB/Registry>

#include <memory>
#include <sstream>
#include <tuple>

class ScalarVtkResultTest : public testing::TestWithParam<std::tuple<bool, bool>>
{
};

TEST_P(ScalarVtkResultTest, ReadsRawAppendedSarAndUsesScalarVolumeDriver)
{
	const auto [cellData, flatGrid] = GetParam();
	vtkNew<vtkDoubleArray> x;
	x->InsertNextValue(0.0);
	x->InsertNextValue(0.02);
	x->InsertNextValue(0.04);
	vtkNew<vtkDoubleArray> y;
	y->InsertNextValue(0.0);
	y->InsertNextValue(0.01);
	vtkNew<vtkDoubleArray> z;
	z->InsertNextValue(0.01);
	if (!flatGrid)
	{
		z->InsertNextValue(0.03);
	}

	vtkNew<vtkRectilinearGrid> grid;
	grid->SetDimensions(3, 2, flatGrid ? 1 : 2);
	grid->SetXCoordinates(x);
	grid->SetYCoordinates(y);
	grid->SetZCoordinates(z);

	vtkNew<vtkDoubleArray> sar;
	sar->SetName("SAR-local");
	const vtkIdType tuples = cellData ? grid->GetNumberOfCells() : grid->GetNumberOfPoints();
	for (vtkIdType i = 0; i < tuples; ++i)
	{
		sar->InsertNextValue(static_cast<double>(i + 1));
	}
	vtkDataSetAttributes* attributes = cellData
		? static_cast<vtkDataSetAttributes*>(grid->GetCellData())
		: static_cast<vtkDataSetAttributes*>(grid->GetPointData());
	attributes->AddArray(sar);

	vtkNew<vtkXMLRectilinearGridWriter> writer;
	writer->SetInputData(grid);
	writer->WriteToOutputStringOn();
	writer->SetDataModeToAppended();
	writer->EncodeAppendedDataOff();
	ASSERT_EQ(writer->Write(), 1);
	const std::string bytes = writer->GetOutputString();

	auto result = std::make_unique<EntityResultVtkScalar>();
	result->setData(bytes.data(), bytes.size());
	result->setScalarInfo("SAR-local", 1.0e9, 1000.0);

	std::unique_ptr<DataSourceManagerItem> source(DataSourceItemFactory::createSourceItem(result.get()));
	auto* scalarSource = dynamic_cast<DataSourceVtkScalar*>(source.get());
	ASSERT_NE(scalarSource, nullptr);
	ASSERT_TRUE(source->loadData(result.release(), nullptr));
	EXPECT_EQ(scalarSource->GetHasCellScalar(), cellData);

	auto* loadedGrid = scalarSource->GetVtkGrid();
	EXPECT_DOUBLE_EQ(loadedGrid->GetBounds()[1], 40.0);
	EXPECT_DOUBLE_EQ(loadedGrid->GetBounds()[4], 10.0);
	EXPECT_DOUBLE_EQ(loadedGrid->GetScalarRange()[0], 1.0);
	EXPECT_DOUBLE_EQ(loadedGrid->GetScalarRange()[1], static_cast<double>(tuples));

	EntityVisVtkScalarVolume topology;
	topology.setUnit("W/kg");
	topology.createProperties();
	std::unique_ptr<VtkDriver> driver(VtkDriverFactory::createDriver(&topology));
	ASSERT_NE(driver, nullptr);

	PropertiesVisUnstructuredScalar properties;
	auto* type = dynamic_cast<EntityPropertiesSelection*>(topology.getProperties().getProperty(properties.GetNameVisType()));
	ASSERT_NE(type, nullptr);
	auto* reader = osgDB::Registry::instance()->getReaderWriterForExtension("osgb");
	ASSERT_NE(reader, nullptr);

	std::vector<std::string> modes{ properties.GetValueContour2D(), properties.GetValuePoints() };
	if (!flatGrid)
	{
		modes.push_back(properties.GetValueIsosurface());
	}
	for (const auto& mode : modes)
	{
		SCOPED_TRACE(mode);
		type->setValue(mode);
		driver->setProperties(&topology);
		std::string colorRamp;
		std::istringstream input(driver->buildSceneNode(source.get(), colorRamp));
		EXPECT_NE(colorRamp.find("W/kg"), std::string::npos);
		auto rendered = reader->readNode(input);
		ASSERT_TRUE(rendered.validNode());
		EXPECT_TRUE(rendered.getNode()->getBound().valid());
	}
}

INSTANTIATE_TEST_SUITE_P(PointAndCellData, ScalarVtkResultTest, testing::Combine(testing::Bool(), testing::Bool()));

TEST(ScalarVtkTopologyTest, RestoresVisualizationPropertiesForAnExistingResult)
{
	using bsoncxx::builder::basic::kvp;
	auto legacy = bsoncxx::builder::basic::make_document(
		kvp("SchemaVersion_EntityVisVtkScalarVolume", 1),
		kvp("EntityID", 10LL),
		kvp("Version", 1LL),
		kvp("Name", "Solver/Results/3D Results/SAR"),
		kvp("initiallyHidden", true),
		kvp("Properties", bsoncxx::builder::basic::make_document()),
		kvp("sourceID", 11LL),
		kvp("sourceVersion", 2LL),
		kvp("unit", "W/kg")
	);

	EntityVisVtkScalarVolume topology;
	std::map<ot::UID, EntityBase*> entities;
	topology.restoreFromDataBase(nullptr, nullptr, nullptr, legacy.view(), entities);

	EXPECT_EQ(topology.getSourceID(), 11);
	EXPECT_EQ(topology.getSourceVersion(), 2);
	EXPECT_EQ(topology.getUnit(), "W/kg");
	PropertiesVisUnstructuredScalar properties;
	auto* type = dynamic_cast<EntityPropertiesSelection*>(topology.getProperties().getProperty(properties.GetNameVisType()));
	ASSERT_NE(type, nullptr);
	EXPECT_EQ(type->getValue(), properties.GetValueContour2D());
	EXPECT_TRUE(topology.getServiceCallbacks(OT_INFO_SERVICE_TYPE_VisualizationService) & EntityBase::Callback::DataNotify);
}
