// @otlicense
// File: OpenEMSMeshFillTest.cpp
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

#include "gtest/gtest.h"
#include "OpenEMSMeshFill.h"
#include "GeneralPort.h"
#include "OTCADEntities/EntityWaveguidePort.h"
#include "OTModelEntities/EntityFactory.h"
#include "OTModelEntities/EntityFacetData.h"
#include "SubprocessManager.h"
#include "OTModelEntities/EntityMeshCartesianData.h"
#include "OTModelEntities/EntityMeshCartesianFaceList.h"
#include "OTModelEntities/EntityMeshCartesianFace.h"
#include "OTModelEntities/EntityMeshCartesianItem.h"
#include "OTModelEntities/EntitySolverOpenEMS.h"

#include <QTemporaryDir>
#include <QDir>
#include <bsoncxx/builder/basic/document.hpp>
#include <bsoncxx/builder/basic/kvp.hpp>
#include <bsoncxx/json.hpp>
#include <sstream>
#include <fstream>

TEST(GeneralPort, FactoryPreservesRectangularPortAndCreatesGeneralFaceAnnotation)
{
	EntityWaveguidePort original;
	EXPECT_NE(original.getProperties().getProperty("Mode"), nullptr);
	std::unique_ptr<EntityBase> created(EntityFactory::instance().create(EntityGeneralWaveguidePort::className()));
	auto port = dynamic_cast<EntityGeneralWaveguidePort*>(created.get());
	ASSERT_NE(port, nullptr);
	EXPECT_EQ(port->getProperties().getProperty("Mode"), nullptr);
	auto invert = dynamic_cast<EntityPropertiesBoolean*>(port->getProperties().getProperty("Invert direction"));
	ASSERT_NE(invert, nullptr);
	EXPECT_FALSE(invert->getValue());
	auto frequency = dynamic_cast<EntityPropertiesDouble*>(port->getProperties().getProperty("Mode frequency"));
	auto count = dynamic_cast<EntityPropertiesInteger*>(port->getProperties().getProperty("Number of modes"));
	ASSERT_NE(frequency, nullptr);
	ASSERT_NE(count, nullptr);
	EXPECT_DOUBLE_EQ(frequency->getValue(), 0.);
	EXPECT_EQ(count->getValue(), 1);
	EXPECT_EQ(original.getProperties().getProperty("Number of modes"), nullptr);
	EntityFaceAnnotationData pick;
	std::string name = "End";
	pick.setData("Geometry/Guide", 42, name);
	port->addFacePick(pick);
	EXPECT_NE(port->getProperties().getProperty("Face name (1)"), nullptr);
}

TEST(GeneralPort, DeterminesDirectionAndRejectsNonplanarFaces)
{
	EntityMeshCartesianData mesh;
	mesh.getMeshLinesX() = { 0, 1, 4 };
	mesh.getMeshLinesY() = { 0, 1 };
	mesh.getMeshLinesZ() = { 0, 1, 2 };
	EntityFacetData facets;
	auto& nodes = facets.getNodeVector();
	nodes.emplace_back().setCoords(0, 0, 0);
	nodes.emplace_back().setCoords(0, 1, 0);
	nodes.emplace_back().setCoords(4, 1, 0);
	nodes.emplace_back().setCoords(4, 0, 0);
	facets.getTriangleList().emplace_back(0, 1, 2, 1);
	facets.getTriangleList().emplace_back(0, 2, 3, 1);
	CartesianPortMask::Selection faces{ { &facets, { 1 } } };
	auto plane = GeneralPort::determinePlane(faces, 1., false);
	EXPECT_EQ(plane.normal, 2);
	EXPECT_TRUE(plane.positive);
	EXPECT_FALSE(GeneralPort::determinePlane(faces, 1., true).positive);
	CartesianPortMask mask(mesh, faces, plane.normal, 0, plane.positive);
	EXPECT_EQ(mask.getMask(), (std::vector<char>{ 1, 1 }));
	nodes[1].setCoords(0, 1, 0.1);
	EXPECT_THROW(GeneralPort::determinePlane(faces, 1., false), std::runtime_error);
}

TEST(GeneralPort, BoundaryMustMatchFaceDirectionAndPML)
{
	const std::vector<double> lines{ -1., 0., 1. };
	for (int axis = 0; axis < 3; ++axis)
		for (bool positive : { false, true })
		{
			GeneralPort::Plane plane{ axis, positive ? -1. : 1., positive };
			EXPECT_NO_THROW(GeneralPort::validateBoundary("Port 1", plane, lines, "PML_8", 1.));
			for (auto boundary : { "PEC", "PMC", "MUR" })
				EXPECT_THROW(GeneralPort::validateBoundary("Port 1", plane, lines, boundary, 1.), std::runtime_error);
			plane.position *= -1.;
			EXPECT_THROW(GeneralPort::validateBoundary("Port 1", plane, lines, "PML_8", 1.), std::runtime_error);
			plane.position = 0.;
			EXPECT_THROW(GeneralPort::validateBoundary("Port 1", plane, lines, "PML_8", 1.), std::runtime_error);
		}
}

TEST(GeneralPort, CoaxBendMaterialTransition)
{
	// Reduced axial traces from the bend: two distinct material sequences
	// in the incident aperture, one in the outgoing aperture. Coordinates in mil.
	const std::vector<double> z{ -1020., -1012.26, -1004.75, -997.24, -992.09, -981.77, -966.29, -950.82,
		-940.50, -935.34, -927.6701038, -920., -909.53, -899.06, -888.59, -878.1252195, -871.15 };
	const std::vector<double> x{ 520., 527.7911284, 535.58, 540.81, 551.27, 566.97, 582.65884825, 598.35,
		614.04, 629.74, 645.43, 661.12, 671.58, 676.81, 684.48, 692.15, 700. };
	const std::vector<OpenEMSMeshFill::Material> materials{ { true }, {}, { false, 2.04 }, {} };
	const GeneralPort::Plane input{ 2, -1020., true }, output{ 0, 700., false };
	GeneralPort::validateBoundary("Port 1", input, z, "PML_8", 1.);
	GeneralPort::validateBoundary("Port 2", output, x, "PML_8", 1.);
	auto bend = [](size_t layer, GeneralPort::Cells& cells) {
		cells = { 1, layer >= 11 ? 2u : 1u };
	};
	EXPECT_EQ(GeneralPort::requiredExtension(true, z.size()-1, { 1, 1 }, { 1, 1 }, materials, bend), 5u);
	EXPECT_EQ(GeneralPort::requiredExtension(true, z.size()-1, { 1, 0 }, { 1, 1 }, materials, bend), 0u);
	try
	{
		GeneralPort::validateHomogeneity("Port 1", input, z, 10, 15, { 1, 1 }, { 1, 1 }, materials, bend);
		FAIL() << "Dielectric step between excitation and measurement was missed";
	}
	catch (const std::runtime_error& error)
	{
		const std::string message = error.what();
		EXPECT_NE(message.find("Port 1"), std::string::npos);
		EXPECT_NE(message.find("Z = -920 after 1"), std::string::npos);
	}
	EXPECT_NO_THROW(GeneralPort::validateHomogeneity("Port 1", input, z, 10, 15, { 1, 0 }, { 1, 1 }, materials, bend));
	auto uniform = [](size_t, GeneralPort::Cells& cells) { cells = { 3, 1 }; };
	EXPECT_EQ(GeneralPort::requiredExtension(false, x.size()-1, { 1, 1 }, { 1, 1 }, materials, uniform), 0u);
	EXPECT_EQ(GeneralPort::requiredExtension(false, 4, { 1, 1 }, { 1, 1 }, materials, uniform), 12u);
	EXPECT_NO_THROW(GeneralPort::validateHomogeneity("Port 1", input, z, 10, 15, { 1, 1 }, { 1, 1 }, materials, uniform));
	EXPECT_NO_THROW(GeneralPort::validateHomogeneity("Port 2", output, x, 6, 1, { 1, 1 }, { 1, 1 }, materials, uniform));
	// The negative-direction H sample uses cell zero beyond measurement line one.
	auto metal = [](size_t layer, GeneralPort::Cells& cells) { cells = { layer == 0 ? 0u : 1u, 1 }; };
	EXPECT_EQ(GeneralPort::requiredExtension(false, x.size()-1, { 1, 1 }, { 1, 1 }, materials, metal), 1u);
	EXPECT_THROW(GeneralPort::validateHomogeneity("Port 2", output, x, 6, 1, { 1, 1 }, { 1, 1 }, materials, metal), std::runtime_error);
}

TEST(OpenEMSMeshFill, MultipleExtensionsRepeatBoundaryCellsAndPreserveCorners)
{
	QTemporaryDir directory;
	ASSERT_TRUE(directory.isValid());
	EntityMeshCartesianData mesh;
	mesh.getMeshLinesX() = { 0., 1., 3. };
	mesh.getMeshLinesY() = { 0., 1., 2. };
	mesh.getMeshLinesZ() = { 0., 1., 2. };
	// One dielectric cell at the high XYZ corner, everything else field free.
	EntityMeshCartesianItem dielectric;
	auto face = new EntityMeshCartesianFace;
	face->setSurfaceId(1);
	face->setNumberCellFaces(0, 2);
	face->setCellFace(0, 0, 13);
	face->setCellFace(0, 1, -14);
	mesh.getMeshFaces()->setFace(1, face);
	dielectric.setNumberFaces(1);
	dielectric.setFace(0, -1);
	OpenEMSMeshFill::Extension ext;
	ext.request(0, true, 1);
	ext.request(0, false, 2);
	ext.request(0, false, 1);
	ext.request(1, false, 1);
	ext.request(2, false, 2);
	ext.request(2, true, 1);
	EXPECT_EQ(ext.lines(0, mesh.getMeshLinesX()), (std::vector<double>{ -1., 0., 1., 3., 5., 7. }));
	std::ostringstream command;
	const auto path = directory.path().toStdString();
	ext.report({ &mesh.getMeshLinesX(), &mesh.getMeshLinesY(), &mesh.getMeshLinesZ() }, "mil", command);
	EXPECT_NE(command.str().find("Xmax: 2 additional cells (4.00 mil)"), std::string::npos);
	EXPECT_NE(command.str().find("8 -> 75 (+837.50%)"), std::string::npos);
	OpenEMSMeshFill::writeGeometry(mesh, { &dielectric }, { {true}, {false, 2.04} }, path, command, ext);
	std::ifstream raw(path + "/meshfill.bin", std::ios::binary);
	for (int z = 0; z < 5; ++z)
		for (int y = 0; y < 3; ++y)
			for (int x = 0; x < 5; ++x)
				EXPECT_EQ(raw.get(), (x >= 2 && y >= 1 && z >= 2) ? 1 : 0);
	EXPECT_EQ(raw.get(), EOF);
	EXPECT_EQ(mesh.getMeshLinesX().size(), 3u);
	std::ifstream pec(path + "/pec_0.stl");
	std::string token;
	double maxX = 0.;
	while (pec >> token)
		if (token == "vertex")
		{
			double x, y, z;
			pec >> x >> y >> z;
			maxX = std::max(maxX, x);
		}
	EXPECT_NEAR(maxX, 7.001, 1.e-8);
}

TEST(OpenEMSMeshFill, NewSolversDefaultToMeshFillAndExistingSolversKeepTheirMode)
{
	EntitySolverOpenEMS solver;
	std::string folder = "Meshes", name = "Meshes/Test";
	ot::UID folderId = 1, meshId = 2;
	solver.createProperties(folder, folderId, name, meshId);
	EXPECT_TRUE(solver.useCartesianMeshFill());
	auto selection = dynamic_cast<EntityPropertiesSelection*>(solver.getProperties().getProperty("Material Discretization"));
	ASSERT_NE(selection, nullptr);

	using bsoncxx::builder::basic::kvp;
	for (const std::string mode : { "Cartesian MeshFill", "Geometry (STL)", "" })
	{
		if (mode.empty())
		{
			ASSERT_TRUE(solver.getProperties().deleteProperty("Material Discretization", "General"));
		}
		else
		{
			selection->setValue(mode);
		}
		auto stored = bsoncxx::builder::basic::make_document(
			kvp("SchemaVersion_EntitySolverOpenEMS", 1), kvp("EntityID", 10LL), kvp("Version", 1LL),
			kvp("Name", "Solvers/OpenEMS1"), kvp("initiallyHidden", false),
			kvp("Properties", bsoncxx::from_json(solver.getProperties().createJSON(nullptr, false))));
		EntitySolverOpenEMS restored;
		std::map<ot::UID, EntityBase*> entities;
		restored.restoreFromDataBase(nullptr, nullptr, nullptr, stored.view(), entities);
		EXPECT_NE(restored.getProperties().getProperty("Material Discretization"), nullptr);
		EXPECT_EQ(restored.useCartesianMeshFill(), mode == "Cartesian MeshFill");
	}
}

namespace
{
	// Build signed X-normal patches as stored by the Cartesian mesher.
	void addPatch(EntityMeshCartesianData& data, EntityMeshCartesianItem& item, int id, const std::vector<long long>& indices)
	{
		auto face = new EntityMeshCartesianFace;
		face->setSurfaceId(id);
		face->setNumberCellFaces(0, indices.size());
		for (size_t i = 0; i < indices.size(); i++) face->setCellFace(0, i, indices[i]);
		data.getMeshFaces()->setFace(id, face);
		const size_t n = item.getNumberFaces();
		item.setNumberFaces(n + 1);
		item.setFace(n, -id);
	}

	enum class Model { Dielectric, Block, Contact, Cavity };

	void checkMesh(Model model)
	{
		const bool cavity = model == Model::Cavity;
		const bool contact = model == Model::Contact;
		const bool block = contact || model == Model::Block;
		QTemporaryDir work(QDir::tempPath() + "/MeshFill test XXXXXX");
		ASSERT_TRUE(work.isValid());
		const auto directory = work.path().toStdString();
		EntityMeshCartesianData data;
		for (int x = -6; x <= 7; x++) data.getMeshLinesX().push_back(x > 0 ? x + 0.5 : x);
		for (int y = -5; y <= 6; y++) data.getMeshLinesY().push_back(y);
		for (int z = -4; z <= 5; z++) data.getMeshLinesZ().push_back(z);

		EntityMeshCartesianItem dielectric, metal;
		std::vector<long long> outside, inside;
		for (int z = 0; z < 9; z++)
		{
			for (int y = 0; y < 11; y++)
			{
				const long long row = 14 * (y + 12 * z);
				if (cavity)
				{
					if (z >= 2 && z < 7 && y >= 2 && y < 8)
					{
						outside.push_back(row + 1);
						outside.push_back(-(row + 10));
					}
					continue;
				}
				outside.push_back(row);
				outside.push_back(-(row + 13));
				if (block && z >= 4 && z < 6 && y >= 4 && y < 7)
				{
					inside.push_back(row + 7);
					inside.push_back(-(row + 9));
				}
				if (contact && z >= 4 && z < 6 && y >= 7 && y < 9)
				{
					inside.push_back(row + 9);
					inside.push_back(-(row + 11));
				}
			}
		}

		addPatch(data, dielectric, 1, outside);
		if (block)
		{
			addPatch(data, metal, 2, inside);
			dielectric.setNumberFaces(2);
			dielectric.setFace(1, 2);
		}
		std::ostringstream command;
		command << R"PY(
import os, numpy as np
from pathlib import Path
from openEMS import openEMS
from CSXCAD import ContinuousStructure
Sim_Path = str(Path.cwd().resolve())
FDTD = openEMS(NrTS=100)
FDTD.SetGaussExcite(10e9, 5e9)
FDTD.SetBoundaryCond(['PEC']*6)
CSX = ContinuousStructure()
FDTD.SetCSX(CSX)
mesh = CSX.GetGrid()
mesh.SetDeltaUnit(.001)
mesh.SetLines('x', [-6,-5,-4,-3,-2,-1,0,1.5,2.5,3.5,4.5,5.5,6.5,7.5])
mesh.SetLines('y', np.arange(-5.,7.))
mesh.SetLines('z', np.arange(-4.,6.))
)PY";
		const auto setup = command.str();
		OpenEMSMeshFill::writeGeometry(data, { &dielectric, &metal }, { {true}, {false, 4., 1., .125, 500.}, {true} }, directory, command);
		command << "entries = " << (model == Model::Dielectric ? 1 : 2) << "\n";
		command << R"PY(
with h5py.File(mesh_path) as h:
    d = h['DiscData']
    assert d.shape == (9,11,13) and d.dtype == np.uint8
    assert d.attrs['DB_Size'] == entries
    assert d.attrs['epsR'][d[4,5,2]] == 4.
    assert d.attrs['density'][d[4,5,2]] == 500.
assert mesh_material.GetEpsilonWeighted(0, [-4., 0., 0.]) == 4.
assert mesh_material.GetKappaWeighted(0, [-4., 0., 0.]) == .125
)PY";
		const std::string run = R"PY(
FDTD.AddLumpedPort(1,50,[-4,0,-1],[-4,0,1],'z',1,priority=5)
FDTD.Run(str(Path(Sim_Path)/folder), cleanup=False, verbose=1, debug_pec=True)
)PY";
		// Match the material underneath metal as well. It affects openEMS's automatic time step.
		std::string reference = setup + "medium = CSX.AddMaterial('ref', epsilon=4., kappa=.125, density=500.)\n";
		if (!cavity) reference += "medium.AddBox([-6,-5,-4],[7.5,6,5], priority=0)\n";
		if (block || cavity) reference += "pec = CSX.AddMetal('pec')\n";
		if (cavity)
		{
			reference += R"PY(
medium.AddBox([-5,-3,-2],[4.5,3,3],priority=1)
for i in range(3):
    low, high = [-6,-5,-4], [7.5,6,5]
    stop, start = high.copy(), low.copy()
    stop[i], start[i] = [-5,-3,-2][i], [4.5,3,3][i]
    pec.AddBox(low,stop,priority=2)
    pec.AddBox(start,high,priority=2)
)PY";
		}
		else if (block)
		{
			reference += R"PY(
vacuum = CSX.AddMaterial('vacuum', epsilon=1.)
def block(start, stop):
    vacuum.AddBox(start,stop,priority=1)
    pec.AddBox(start,stop,priority=2)
block([1.5,-1,0],[3.5,2,2])
)PY";
			if (contact) reference += "block([3.5,2,0],[5.5,4,2])\n";
		}
		SubprocessManager process([](int) {}, [](const std::string&) {});
		const auto solver = qEnvironmentVariable("OPENTWIN_DEV_ROOT").toStdString() + "/Deployment/openEMSSolver";
		try
		{
			process.execute(solver, directory, reference + "folder='reference'\n" + run, 1.e-4);
			process.execute(solver, directory, command.str() + "folder='actual'\n" + run + R"PY(
def dump(name):
    return (Path(Sim_Path) / name / 'PEC_dump.vtp').read_bytes()
assert dump('actual') == dump('reference')
for name in ('port_ut_1', 'port_it_1'):
    signals = [np.loadtxt(Path(Sim_Path) / case / name, comments='%') for case in ('reference', 'actual')]
    np.testing.assert_allclose(*signals, rtol=1e-5, atol=1e-12)
)PY", 1.e-4);
			const auto& log = process.getLogText();
			EXPECT_NE(log.find("Cartesian MeshFill:"), std::string::npos);
			EXPECT_EQ(log.find("FDTD simulation size:"), std::string::npos);
			EXPECT_NE(log.find("FDTD timestep is:"), std::string::npos);
			EXPECT_NE(log.find("Cells:       13 x 11 x 9 = 1,287"), std::string::npos);
			EXPECT_NE(log.find("Grid points: 14 x 12 x 10 = 1,680"), std::string::npos);
			EXPECT_NE(log.find(model == Model::Dielectric ? "Materials:   1" : "Materials:   2"), std::string::npos);
		}
		catch (const std::exception& error)
		{
			FAIL() << error.what() << '\n' << process.getLogText();
		}
	}
}

TEST(OpenEMSMeshFill, DielectricOnly) { checkMesh(Model::Dielectric); }
TEST(OpenEMSMeshFill, NonuniformGridAndPecBlock) { checkMesh(Model::Block); }
TEST(OpenEMSMeshFill, SeparateEdgeContacts) { checkMesh(Model::Contact); }
TEST(OpenEMSMeshFill, FieldFreeBackground) { checkMesh(Model::Cavity); }
