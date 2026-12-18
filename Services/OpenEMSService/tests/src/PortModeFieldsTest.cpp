// @otlicense
// File: PortModeFieldsTest.cpp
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

#include "PortModeFields.h"
#include "SubprocessManager.h"
#include <QTemporaryDir>
#include <iomanip>
#include "OTModelEntities/EntityFacetData.h"
#include "OTModelEntities/EntityMeshCartesianData.h"
#include "OTModelEntities/EntityVisVtkVectorVolumeComplex.h"
#include "OTModelEntities/Properties/PlaneProperties.h"
#include "OTModelEntities/Properties/PropertiesVisCartesianVector.h"
#include <gtest/gtest.h>
#include <vtkCellData.h>
#include <vtkDataArray.h>
#include <vtkCellDataToPointData.h>
#include <vtkGeometryFilter.h>
#include <vtkPolyData.h>
#include <vtkTransform.h>
#include <vtkTransformFilter.h>
#include <vtkThreshold.h>
#include <vtkPointData.h>
#include <vtkMergeArrays.h>
#include <vtkArrayCalculator.h>
#include <vtkSmartPointer.h>
#include <vtkRectilinearGrid.h>
#include <vtkXMLRectilinearGridReader.h>
#include <vtkNew.h>
#include <cmath>

namespace
{
	GeneralPort::Section guide(int w, bool positive, double position = 1.)
	{
		EntityMeshCartesianData mesh;
		std::vector<double>* lines[] = { &mesh.getMeshLinesX(), &mesh.getMeshLinesY(), &mesh.getMeshLinesZ() };
		const int u = (w + 1) % 3, v = (w + 2) % 3;
		*lines[w] = { position - 1., position, position + 1. };
		for (int i = 0; i <= 16; ++i) lines[u]->push_back(22.86 * i / 16.);
		for (int i = 0; i <= 8; ++i) lines[v]->push_back(10.16 * i / 8.);
		EntityFacetData facets;
		for (int corner : { 0, 1, 3, 2 })
		{
			double xyz[3];
			xyz[w] = position;
			xyz[u] = corner & 2 ? 22.86 : 0.;
			xyz[v] = corner & 1 ? 10.16 : 0.;
			facets.getNodeVector().emplace_back().setCoords(xyz[0], xyz[1], xyz[2]);
		}
		facets.getTriangleList().emplace_back(0, 1, 2, 1);
		facets.getTriangleList().emplace_back(0, 2, 3, 1);
		CartesianPortMask mask(mesh, { { &facets, { 1 } } }, w, 1, positive, !positive);
		return { { w, position, positive }, std::move(mask), *lines[u], *lines[v],
			std::vector<CartesianMeshFill::ItemIndex>(128, 1), { { true }, {} } };
	}

	vtkSmartPointer<vtkRectilinearGrid> read(const std::string& xml)
	{
		vtkNew<vtkXMLRectilinearGridReader> reader;
		reader->ReadFromInputStringOn();
		reader->SetInputString(xml);
		reader->Update();
		return reader->GetOutput();
	}
}

TEST(PortModeFields, NumericalTE10AgainstRectangularPort)
{
	QTemporaryDir directory;
	ASSERT_TRUE(directory.isValid());
	const auto path = directory.path().toStdString();
	std::ostringstream command;
	command << std::setprecision(12);
	for (int number : { 1, 2 })
	{
		auto section = guide(2, number == 1, number == 1 ? 12. : 88.);
		section.measurementPosition = number == 1 ? 17.5 : 82.5;
		const auto fit = GeneralPort::makeFit(section, 0.001);
		EXPECT_THROW(GeneralPort::writePort(section, fit, 5.e9, number, path, command), std::runtime_error);
		GeneralPort::writePort(section, fit, 10.e9, number, path, command);
	}
	const std::string setup = R"PY(
from pathlib import Path
import numpy as np
from openEMS import openEMS
from CSXCAD import ContinuousStructure
Sim_Path = str(Path.cwd())
# Use identical Fourier windows regardless of when the energy check runs.
FDTD = openEMS(NrTS=5000, EndCriteria=0.)
FDTD.SetGaussExcite(10e9, 2e9)
FDTD.SetBoundaryCond(['PEC']*4 + ['PML_8']*2)
CSX = ContinuousStructure()
FDTD.SetCSX(CSX)
grid = CSX.GetGrid()
grid.SetDeltaUnit(.001)
grid.AddLine('x', np.linspace(0,22.86,17))
grid.AddLine('y', np.linspace(0,10.16,9))
grid.AddLine('z', np.arange(0.,100.5,.5))
ports = {}
)PY";
	const std::string run = R"PY(
CSX.GetPropertiesByName('port_excite_2')[0].SetExcitation(np.zeros(3))
for i,plane in [(1,17.5),(2,82.5)]:
    for prop in ports[i].port_props[-2:]:
        box = prop.GetPrimitive(0)
        assert box.GetStart()[2] == box.GetStop()[2] == plane
folder = str(Path(Sim_Path) / 'run')
FDTD.Run(folder, cleanup=True, numThreads=2)
freq = np.array([9e9,10e9,11e9])
for port in ports.values():
    port.CalcPort(folder, freq, ref_plane_shift=-12.)
s = np.array([ports[i].uf_ref / ports[1].uf_inc for i in (1,2)])
)PY";
	const auto solver = qEnvironmentVariable("OPENTWIN_DEV_ROOT").toStdString() + "/Deployment/openEMSSolver";
	std::string output;
	SubprocessManager process([](int) {}, [&](const std::string& text) { output += text; });
	try
	{
		process.execute(solver, path, setup + R"PY(
for i,z,t in [(1,12,17.5),(2,88,82.5)]:
    ports[i] = FDTD.AddRectWaveGuidePort(i,np.array([0,0,z],dtype=float),np.array([22.86,10.16,t],dtype=float),'z',.02286,.01016,'TE10',1)
)PY" + run + "np.save(Path(Sim_Path) / 'reference.npy', s)\n", 1.e-6);
		process.execute(solver, path, setup + command.str() + R"PY(
for field,key,sign in [('E','Vy',-1),('H','Vx',1)]:
    with h5py.File('port_1_mode_1_' + field + '.h5') as f:
        values = f[key][::2,1::2]
        assert values.shape == (17,8)
        expected = np.sin(np.pi * np.arange(17)/16)[:,None]
        np.testing.assert_allclose(sign*values/np.max(abs(values)), expected*np.ones((1,8)), atol=1e-7)
)PY" + run + R"PY(
reference = np.load(Path(Sim_Path) / 'reference.npy')
assert np.all(np.isfinite(s)) and np.all(np.isfinite(reference))
assert np.all(abs(s[1]) > .98)
np.testing.assert_allclose(s, reference, atol=.01, rtol=0)
# Isolate the profile transfer from the FIT cutoff error in de-embedding.
for port in ports.values():
    port.kc = np.pi / .02286
    port.CalcPort(folder, freq, ref_plane_shift=-12.)
common_kc = np.array([ports[i].uf_ref / ports[1].uf_inc for i in (1,2)])
print(f'Complex S error: {np.max(abs(s-reference),axis=1)}, common kc: {np.max(abs(common_kc-reference),axis=1)}',flush=True)
np.testing.assert_allclose(common_kc, reference, atol=1e-5, rtol=0)
)PY", 1.e-6);
		const auto pos = output.find("Complex S error:");
		if (pos != std::string::npos) std::cout << output.substr(pos, output.find('\n', pos) - pos) << std::endl;
	}
	catch (const std::exception& error)
	{
		FAIL() << error.what() << "\n" << output;
	}
}

TEST(PortModeFields, StandardComplexContourOnPortPlane)
{
	PropertiesVisCartesianVector vis;
	PlaneProperties plane;
	for (int axis = 0; axis < 3; ++axis)
	{
		const auto section = guide(axis, true);
		for (bool electric : { true, false })
		{
			EntityVisVtkVectorVolumeComplex view;
			GeneralPort::configureView(view, section, electric);
			EXPECT_EQ(view.getUnit(), electric ? "V/m" : "A/m");
			auto selection = [&](const std::string& key) {
				auto prop = dynamic_cast<EntityPropertiesSelection*>(view.getProperties().getProperty(key));
				return prop ? prop->getValue() : std::string{};
			};
			EXPECT_EQ(selection(vis.GetNameVisType()), vis.GetValueContour2D());
			EXPECT_EQ(selection(vis.GetNameVisQuantity()), vis.GetValueQuantityPhaseProjected());
			auto phase = dynamic_cast<EntityPropertiesDouble*>(view.getProperties().getProperty(vis.GetNamePhase()));
			ASSERT_NE(phase, nullptr);
			EXPECT_DOUBLE_EQ(phase->getValue(), 0.);
			EXPECT_EQ(selection(plane.GetPropertyNameNormal()), std::string(1, "XYZ"[axis]));
		}
	}
}

TEST(PortModeFields, RectangularGuideAllDirections)
{
	for (int w = 0; w < 3; ++w)
	{
		const int u = (w + 1) % 3, v = (w + 2) % 3;
		for (bool positive : { true, false })
		{
			SCOPED_TRACE(testing::Message() << w << " positive=" << positive);
			const auto section = guide(w, positive);
			const auto fit = GeneralPort::makeFit(section, 0.001);
			const auto mode = PortModeSolver::solve(fit, 10.e9, 1).front();
			ASSERT_GT(mode.betaSquared, 0.);
			const auto e = GeneralPort::makeField(section, fit, mode, true);
			const auto h = GeneralPort::makeField(section, fit, mode, false);
			auto em = read(e.magnitude), ep = read(e.phase), hm = read(h.magnitude), hp = read(h.phase);
			for (auto grid : { em, ep, hm, hp })
			{
				ASSERT_EQ(grid->GetDimensions()[w], 1);
				ASSERT_EQ(grid->GetDimensions()[u], 17);
				ASSERT_EQ(grid->GetDimensions()[v], 9);
				EXPECT_DOUBLE_EQ(grid->GetBounds()[2 * w], 1.);
				EXPECT_DOUBLE_EQ(grid->GetBounds()[2 * u + 1], 22.86);
				ASSERT_EQ(grid->GetNumberOfCells(), 128);
				ASSERT_NE(grid->GetCellData()->GetVectors(), nullptr);
			}
			auto values = [](vtkRectilinearGrid* grid) { return grid->GetCellData()->GetVectors(); };
			EXPECT_STREQ(values(em)->GetName(), "E");
			EXPECT_STREQ(values(hp)->GetName(), "H");
			double power = 0.;
			for (int i = 0; i < 16; ++i)
				for (int j = 0; j < 8; ++j)
				{
					const int cell = u < v ? i + 16 * j : j + 8 * i;
					const double ev = values(em)->GetComponent(cell, v);
					const double hu = values(hm)->GetComponent(cell, u);
					const double phase = values(ep)->GetComponent(cell, v) - values(hp)->GetComponent(cell, u);
					power -= 0.5 * ev * hu * std::cos(phase) * (0.02286 * 0.01016 / 128.);
					const double expected = 0.5 * (std::sin(i * std::acos(-1.) / 16.) + std::sin((i + 1) * std::acos(-1.) / 16.));
					EXPECT_NEAR(ev, expected * mode.e[fit.indices().ev[8]] / (0.01016 / 8.), 1.e-5);
					EXPECT_NEAR(std::abs(values(hp)->GetComponent(cell, w)), std::acos(-1.) / 2., 1.e-7);
				}
			// Linear interpolation to centres slightly reduces the integrated power.
			EXPECT_NEAR(power, (positive ? 1. : -1.) * std::pow(std::cos(std::acos(-1.) / 32.), 2), 1.e-7);
		}
	}
}

TEST(PortModeFields, InactiveCellsAreHidden)
{
	auto section = guide(2, true);
	section.cells[19] = 0;
	const auto fit = GeneralPort::makeFit(section, 0.001);
	const auto mode = PortModeSolver::solve(fit, 10.e9, 1).front();
	const auto field = GeneralPort::makeField(section, fit, mode, true);
	auto grid = read(field.magnitude);
	auto phase = read(field.phase);
	ASSERT_EQ(grid->GetNumberOfCells(), 128);
	auto mask = grid->GetCellData()->GetArray("otActiveCell");
	ASSERT_NE(mask, nullptr);
	EXPECT_EQ(mask->GetComponent(19, 0), 0.);
	EXPECT_EQ(mask->GetComponent(20, 0), 1.);
	grid->GetCellData()->GetVectors()->SetName("Magnitude");
	phase->GetCellData()->GetVectors()->SetName("Phase");
	vtkNew<vtkMergeArrays> merge;
	merge->AddInputData(grid);
	merge->AddInputData(phase);
	vtkNew<vtkTransform> transform;
	vtkNew<vtkTransformFilter> transformed;
	transformed->SetTransform(transform);
	transformed->SetInputConnection(merge->GetOutputPort());
	vtkNew<vtkArrayCalculator> calc;
	calc->SetInputConnection(transformed->GetOutputPort());
	calc->SetAttributeTypeToCellData();
	calc->AddVectorVariable("M", "Magnitude");
	calc->SetFunction("M");
	calc->SetResultArrayName("DisplayField");
	vtkNew<vtkThreshold> active;
	active->SetInputConnection(calc->GetOutputPort());
	active->SetInputArrayToProcess(0, 0, 0, vtkDataObject::FIELD_ASSOCIATION_CELLS, "otActiveCell");
	active->ThresholdByUpper(0.5);
	vtkNew<vtkCellDataToPointData> points;
	points->SetInputConnection(active->GetOutputPort());
	vtkNew<vtkGeometryFilter> surface;
	surface->SetInputConnection(points->GetOutputPort());
	surface->Update();
	EXPECT_EQ(surface->GetOutput()->GetNumberOfCells(), 127);
	EXPECT_NE(surface->GetOutput()->GetPointData()->GetArray("DisplayField"), nullptr);
}
