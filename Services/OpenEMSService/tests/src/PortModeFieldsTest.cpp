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
#include "AdaptivePortProfiles.h"
#include "OTCADEntities/EntityGeneralWaveguidePort.h"
#include "OTCADEntities/MicrostripRegion.h"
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
	GeneralPort::Section guide(int w, bool positive, double position = 1., bool coax = false)
	{
		EntityMeshCartesianData mesh;
		std::vector<double>* lines[] = { &mesh.getMeshLinesX(), &mesh.getMeshLinesY(), &mesh.getMeshLinesZ() };
		const int u = (w + 1) % 3, v = (w + 2) % 3;
		*lines[w] = { position - 1., position, position + 1. };
		const int nu = coax ? 24 : 16, nv = coax ? 24 : 8;
		const double width = coax ? 6. : 22.86, height = coax ? 6. : 10.16;
		for (int i = 0; i <= nu; ++i) lines[u]->push_back(width * i / nu);
		for (int i = 0; i <= nv; ++i) lines[v]->push_back(height * i / nv);
		EntityFacetData facets;
		for (int corner : { 0, 1, 3, 2 })
		{
			double xyz[3];
			xyz[w] = position;
			xyz[u] = corner & 2 ? width : 0.;
			xyz[v] = corner & 1 ? height : 0.;
			facets.getNodeVector().emplace_back().setCoords(xyz[0], xyz[1], xyz[2]);
		}
		facets.getTriangleList().emplace_back(0, 1, 2, 1);
		facets.getTriangleList().emplace_back(0, 2, 3, 1);
		CartesianPortMask mask(mesh, { { &facets, { 1 } } }, w, 1, positive, !positive);
		std::vector<CartesianMeshFill::ItemIndex> cells(nu * nv, 1);
		if (coax)
			for (int j = 0; j < nv; ++j)
				for (int i = 0; i < nu; ++i)
				{
					const double r = std::hypot(i - 11.5, j - 11.5);
					if (r < 4. || r > 12.) cells[i + j * nu] = 0;
				}
		return { { w, position, positive }, std::move(mask), *lines[u], *lines[v],
			std::move(cells), { { true }, { false, coax ? 2.25 : 1. } } };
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

TEST(PortModeFields, MagneticWallsInLocalSectionCoordinates)
{
	for (int normal : { 0, 1, 2 })
	{
		auto section = guide(normal, true);
		EXPECT_EQ(GeneralPort::makeFit(section, .001).conductorLoops().rows(), 1u);
		section.pmc = GeneralPort::magneticWalls(section.mask, section.u.size() - 1, section.v.size() - 1,
			[normal](int axis, const std::string&) { return axis == (normal + 1) % 3 ? "PMC" : "PEC"; });
		const auto fit = GeneralPort::makeFit(section, .001);
		EXPECT_EQ(fit.conductorLoops().rows(), 2u);
		EXPECT_GE(fit.indices().ev.front(), 0);
		EXPECT_EQ(fit.indices().eu.front(), -1);
	}
}

TEST(PortModeFields, MicrostripOrientationAndDimensions)
{
	using namespace MicrostripRegion;
	EntityGeneralWaveguidePort port;
	auto& props = port.getProperties();
	auto* autoSize = EntityPropertiesBoolean::createProperty("Port Geometry", automatic, true, "Microstrip", props);
	for (int i = 0; i < 3; ++i)
		EntityPropertiesDouble::createProperty("Port Geometry", extensions[i], i + 1., "Microstrip", props);
	for (int w = 0; w < 3; ++w)
		for (int a : { (w + 1) % 3, (w + 2) % 3 })
			for (bool up : { false, true })
				for (bool positive : { false, true })
				{
					const int b = 3 - w - a;
					Face signal{ {}, {}, w, positive };
					signal.low[b] = -1.;
					signal.high[b] = 1.;
					signal.high[a] = 0.035;
					Face ground{ { -20., -20., -20. }, { 20., 20., 20. }, a, up };
					ground.low[a] = ground.high[a] = up ? -1. : 1.035;
					autoSize->setValue(true);
					const auto region = rectangle(signal, ground, props);
					EXPECT_NEAR(region.high[b] - region.low[b], 22., 1.e-10);
					EXPECT_NEAR(region.high[a] - region.low[a], 11.035, 1.e-10);
					EXPECT_DOUBLE_EQ(up ? region.low[a] : region.high[a], ground.low[a]);
					EntityFacetData data;
					facets(region, data);
					const auto plane = GeneralPort::determinePlane({ { &data, { 1 } } }, 0.01, false);
					EXPECT_EQ(plane.normal, w);
					EXPECT_EQ(plane.positive, !positive);
					autoSize->setValue(false);
					const auto manual = rectangle(signal, ground, props);
					EXPECT_NEAR(manual.high[b] - manual.low[b], 5., 1.e-10);
					EXPECT_NEAR(manual.high[a] - manual.low[a], 4.035, 1.e-10);
					EXPECT_THROW(height(signal, signal), std::invalid_argument);
					ground.low[a] = ground.high[a] = 0.;
					EXPECT_THROW(height(signal, ground), std::invalid_argument);
				}
}

TEST(PortModeFields, MicrostripFaceSelectionToQuasiTEM)
{
	using namespace MicrostripRegion;
	EntityGeneralWaveguidePort port;
	EntityFacetData signal, ground;
	facets({ { -1., 1., 0. }, { 1., 1.1, 0. }, 2, false }, signal);
	facets({ { -12., 0., 0. }, { 12., 0., 20. }, 1, false }, ground);
	const auto strip = readFace(signal, "Microstrip");
	const auto bottom = readFace(ground, "Microstrip");
	const auto region = rectangle(strip, bottom, port.getProperties());
	EntityMeshCartesianData mesh;
	auto& x = mesh.getMeshLinesX();
	auto& y = mesh.getMeshLinesY();
	for (int i = -48; i <= 48; ++i) x.push_back(i * 0.25);
	y = { -0.1, 0., 0.25, 0.5, 0.75, 1., 1.1 };
	for (int i = 1; i <= 22; ++i) y.push_back(1.1 + i * 0.5);
	mesh.getMeshLinesZ() = { 0., 1., 2. };
	CartesianPortMask mask(mesh, region.low, region.high, 2, 0, true);
	ASSERT_EQ(mask.getUBegin(), 4u);
	ASSERT_EQ(mask.getUEnd(), 92u);
	ASSERT_EQ(mask.getVBegin(), 1u);
	ASSERT_EQ(mask.getVEnd(), 26u);
	const auto cropped = GeneralPort::magneticWalls(mask, x.size() - 1, y.size() - 1,
		[](int, const std::string&) { return "PMC"; });
	EXPECT_FALSE(cropped.uMin || cropped.uMax || cropped.vMin || cropped.vMax);
	std::vector<double> u(x.begin() + 4, x.begin() + 93), v(y.begin() + 1, y.begin() + 27);
	GeneralPort::Cells cells;
	for (size_t j = 0; j + 1 < v.size(); ++j)
		for (size_t i = 0; i + 1 < u.size(); ++i)
			cells.push_back(v[j] < 1. ? 2 : (v[j] == 1. && u[i] >= -1. && u[i] < 1. ? 0 : 1));
	GeneralPort::Section section{ { 2, 0., true }, std::move(mask), u, v, cells, { { true }, {}, { false, 4.4 } } };
	const auto fit = GeneralPort::makeFit(section, 0.001);
	const auto mode = PortModeSolver::solve(fit, 1.e9, 1).front();
	const auto profiles = GeneralPort::adaptiveProfiles(fit, mode, 1.e9, 0., 18.e9);
	ASSERT_GT(profiles.points.size(), 2u);
	EXPECT_DOUBLE_EQ(profiles.points.front().frequency, 180.e6);
	EXPECT_DOUBLE_EQ(profiles.points.back().frequency, 18.e9);
	EXPECT_FALSE(profiles.limited);
	EXPECT_LE(profiles.error, 0.001);
	ASSERT_TRUE(mode.lineImpedance);
	EXPECT_NEAR(*mode.lineImpedance, 47., 5.);
}

TEST(PortModeFields, GradedMicrostripExtensionKeepsBothReferencePlanes)
{
	const std::vector<double> grid{ -2., -1.9625, 1.9625, 2. };
	for (int axis = 0; axis < 3; ++axis)
	{
		OpenEMSMeshFill::Extension extension;
		for (bool positive : { true, false })
		{
			extension.requestMicrostrip(axis, positive, .2, 1., 8);
			extension.requestMicrostrip(axis, positive, .1, 1.09733, positive ? 8 : 16);
		}
		extension.prepare(axis, grid);
		const auto lines = extension.lines(axis, grid);
		ASSERT_EQ(lines.size(), grid.size() + 26 + 30);
		for (bool positive : { true, false })
		{
			const auto face = 2 * axis + (positive ? 0 : 1);
			const auto& side = extension.grading[face];
			EXPECT_EQ(side.pml, positive ? 12u : 16u);
			auto section = guide(axis, positive);
			GeneralPort::positionPort(section, lines, extension.cells[face], side.pml + 2);
			EXPECT_DOUBLE_EQ(section.measurementPosition, positive ? -2. : 2.);
			EXPECT_NEAR(std::abs(*section.excitationPosition), 3.33723, 1.e-5);
			EXPECT_NEAR(side.offsets[0], .0375, 1.e-12);
			EXPECT_NEAR(side.offsets[1] - side.offsets[0], .0375 * 1.3, 1.e-12);
			EXPECT_LT(side.offsets[10], 1.2);
			EXPECT_GE(side.offsets[11], 1.2);
			for (size_t i = 12; i < side.offsets.size(); ++i)
				EXPECT_NEAR(side.offsets[i] - side.offsets[i-1], 2. * std::acos(-1.) / (40. * 1.09733), 1.e-12);
		}
	}
	EXPECT_EQ(GeneralPort::pmlLayers("PML_16"), 16u);
	EXPECT_EQ(GeneralPort::pmlLayers("PMC"), 0u);
	EXPECT_EQ(GeneralPort::pmlLayers("PML_12x"), 0u);
}

static void checkMicrostripProjection(bool localFeed)
{
	QTemporaryDir directory;
	ASSERT_TRUE(directory.isValid());
	const auto path = directory.path().toStdString();
	EntityMeshCartesianData mesh;
	auto& x = mesh.getMeshLinesX();
	auto& y = mesh.getMeshLinesY();
	for (int i = -10; i <= 10; ++i) x.push_back(i * 0.25);
	y = { 0., 0.25, 0.5, 0.75, 1., 1.1, 1.25, 1.5, 2., 2.5, 3. };
	mesh.getMeshLinesZ() = { 0., 3., 10. };
	CartesianPortMask mask(mesh, { -2.5, 0., 3. }, { 2.5, 3., 3. }, 2, 1, true);
	GeneralPort::Cells cells;
	for (size_t j = 0; j + 1 < y.size(); ++j)
		for (size_t i = 0; i + 1 < x.size(); ++i)
			cells.push_back(y[j] < 1. ? 2 : (y[j] == 1. && x[i] >= -1. && x[i] < 1. ? 0 : 1));
	GeneralPort::Section section{ { 2, 3., true }, std::move(mask), x, y, cells, { { true }, {}, { false, 4.4 } } };
	section.pmc = { true, true, false, true };
	section.measurementPosition = 4.;
	const auto fit = GeneralPort::makeFit(section, .001);
	const auto mode = PortModeSolver::solve(fit, 1.e9, 1).front();
	std::ostringstream command;
	command << std::setprecision(12) << R"PY(
from pathlib import Path
import numpy as np
from openEMS import openEMS
from CSXCAD import ContinuousStructure
Sim_Path = str(Path.cwd())
FDTD = openEMS(NrTS=1800, EndCriteria=0., OverSampling=4)
FDTD.SetGaussExcite(9e9,9e9)
FDTD.SetBoundaryCond(['PMC','PMC','PEC','PMC','PML_8','PML_8'])
CSX = ContinuousStructure()
FDTD.SetCSX(CSX)
grid = CSX.GetGrid()
grid.SetDeltaUnit(.001)
grid.AddLine('x', np.arange(-10,11)*.25)
grid.AddLine('y', np.array([0.,.25,.5,.75,1.,1.1,1.25,1.5,2.,2.5,3.]))
grid.AddLine('z', np.arange(41)*.25)
CSX.AddMaterial('substrate',epsilon=4.4).AddBox([-2.5,0,0],[2.5,1,10],priority=1)
CSX.AddMetal('strip').AddBox([-1,1,0],[1,1.1,10],priority=2)
ports = {}
)PY";
	GeneralPort::writePowerWaves(command);
	std::ostringstream manual;
	GeneralPort::writePort(section, fit, mode, 1.e9, 1, path, manual, 1.e8, 18.e9);
	EXPECT_EQ(manual.str().find("quasi-TEM excitation profile"), std::string::npos);
	if (localFeed) section.microstrip = GeneralPort::Microstrip{ 1, 0., 1., -1., 1. };
	GeneralPort::writePort(section, fit, mode, 1.e9, 1, path, command, 1.e8, 18.e9, true);
	if (localFeed)
	{
		ASSERT_EQ(command.str().find("quasi-TEM excitation profile"), std::string::npos);
		command << R"PY(
feed, = CSX.GetPropertiesByName('port_excite_1')
np.testing.assert_equal(feed.GetExcitation(), [0.,-1.,0.])
assert not (Path(Sim_Path)/'port_1_mode_1_source_E.h5').exists()
)PY";
	}
	else
	{
		ASSERT_NE(command.str().find("quasi-TEM excitation profile at 1800000000 Hz"), std::string::npos);
	}
	command << R"PY(
for k,name in enumerate(('E','H')):
    dump = CSX.AddDump(name, dump_type=k, dump_mode=0, file_type=1)
    dump.AddBox([-2.5,0,3.749],[2.5,3,4.251])
folder = Path(Sim_Path) / 'run'
FDTD.Run(str(folder), cleanup=True, numThreads=2, exclude_pml_energy=True,
         energy_margin_zmin='16', energy_margin_zmax='10')
p = ports[1]
# Umin, Umax and Vmax are PMC. Vmin is the ground plane.
assert p.f0 == 1.e9
)PY";
	if (!localFeed) command << R"PY(
with h5py.File(Path(Sim_Path)/'port_1_mode_1_source_E.h5') as source, h5py.File(p.E_file) as selected:
    assert not np.any(source['Vx'][1,::2])
    assert not np.any(source['Vx'][-2,::2])
    assert not np.any(source['Vy'][::2,-2])
    assert np.any(source['Vy'][::2,1])
    assert np.any(selected['Vy'][::2,-2])
    with h5py.File(p.profiles[0][-1]+'_E.h5') as measured:
        assert np.any(measured['Vy'][::2,-2])
)PY";
	command << R"PY(
assert len(p.profiles) >= 2
p.CalcPort(str(folder), np.array([.1e9,1.e9,9.e9,18.e9]))
assert np.isfinite(p.uf_inc).all()
from openEMS.ports import UI_data
for j in range(len(p.knots)-1):
    f = np.sqrt(np.mean(p.knots[j:j+2]**2))
    p.CalcPort(str(folder), [f])
    u = [UI_data(files, str(folder), np.array([f]), 'pulse').ui_f_val[0][0]
         for files in p.sample_files[j:j+2]]
    norm = np.sqrt((1+p.profiles[j+1][4])/2)
    power = (sum(p.powers[j:j+2])+p.cross[j])/4
    np.testing.assert_allclose(p.a+p.b, np.mean(u)*norm/power, rtol=1e-8)
# Independently integrate the raw Yee samples from the HDF5 field dumps.
for electric,name,profile,signal in [(True,'E',p.profiles[0][-1]+'_H.h5','port_ut_1'),
                                     (False,'H',p.profiles[0][-1]+'_E.h5','port_it_1')]:
    with h5py.File(profile) as m, h5py.File(folder/(name+'.h5')) as dump:
        dx,dy = [np.diff(m[key][::2])*.001 for key in ('x','y')]
        wx = np.outer(dx,(dy[1:]+dy[:-1])*.5)
        wy = np.outer((dx[1:]+dx[:-1])*.5,dy)
        z = dump['Mesh/z'][:]
        planes = np.argsort(abs(z-.004))[:1 if electric else 2]
        raw = np.stack([a[:2].astype(float)[:,:,:,planes].mean(axis=-1)
                        for a in dump['FieldData/TD'].values()])
        x,y = raw[:,0],raw[:,1]
        if electric:
            u = x[:,:-1,1:-1]*m['Vy'][1::2,2:-2:2]
            v = y[:,1:-1,:-1]*m['Vx'][2:-2:2,1::2]
        else:
            u = y[:,:-1,1:-1]*m['Vx'][1::2,2:-2:2]
            v = x[:,1:-1,:-1]*m['Vy'][2:-2:2,1::2]
        expected = .5*((u*wx).sum(axis=(1,2))-(v*wy).sum(axis=(1,2)))
        actual = np.loadtxt(folder/signal,comments='%')[:,1]
        peak = np.max(abs(expected))
        assert peak > 0 and len(actual) > 10
        np.testing.assert_allclose(actual, expected, rtol=0, atol=peak*2e-6)
)PY";
	std::string output;
	SubprocessManager process([](int) {}, [&](const std::string& text) { output += text; });
	try
	{
		process.execute(qEnvironmentVariable("OPENTWIN_DEV_ROOT").toStdString() + "/Deployment/openEMSSolver",
			path, command.str(), 1.e-6);
	}
	catch (const std::exception& error)
	{
		FAIL() << error.what() << "\n" << output;
	}
}

TEST(PortModeFields, MicrostripCrossProjectionAgainstRawEdges)
{
	checkMicrostripProjection(false);
}

TEST(PortModeFields, LocalMicrostripFeedPreservesRawEdgeProjections)
{
	checkMicrostripProjection(true);
}

TEST(PortModeFields, ResultPathsGroupFieldsByPortAndMode)
{
	const std::string parent = "Solvers/OpenEMS1/Results/Port Modes";
	EXPECT_EQ(GeneralPort::fieldPath(parent, "1", 1, true, 4., "GHz"), parent + "/Port 1/Mode 1/E-Field (4 GHz)");
	EXPECT_EQ(GeneralPort::fieldPath(parent, "1", 1, false, 4., "GHz"), parent + "/Port 1/Mode 1/H-Field (4 GHz)");
	EXPECT_EQ(GeneralPort::fieldPath(parent, "3", 2, true, 1250.5, "MHz"), parent + "/Port 3/Mode 2/E-Field (1250.5 MHz)");
}

TEST(PortModeFields, MeasurementAtOriginalBoundaryWithExternalExcitation)
{
	const std::vector<double> grid{ 0., 1., 4., 6. };
	OpenEMSMeshFill::Extension extension;
	for (bool positive : { true, false })
	{
		// Ports sharing a boundary must not accumulate extensions.
		extension.request(2, positive, GeneralPort::extensionCells);
		extension.request(2, positive, GeneralPort::extensionCells);
	}
	const auto extended = extension.lines(2, grid);
	ASSERT_EQ(extended.size(), grid.size() + 30);
	for (bool positive : { true, false })
	{
		const double reference = positive ? grid.front() : grid.back();
		auto section = guide(2, positive, reference);
		GeneralPort::positionPort(section, extended);
		EXPECT_EQ(section.excitationPosition.value(), positive ? -5. : 16.);
		EXPECT_EQ(section.mask.getPlanePosition(), reference);
		EXPECT_EQ(section.measurementPosition, reference);
	}
}

TEST(PortModeFields, NumericalTE10AgainstRectangularPort)
{
	QTemporaryDir directory;
	ASSERT_TRUE(directory.isValid());
	const auto path = directory.path().toStdString();
	std::ostringstream command;
	command << std::setprecision(12);
	GeneralPort::writePowerWaves(command);
	for (int number : { 1, 2 })
	{
		auto section = guide(2, number == 1, number == 1 ? 12. : 88.);
		section.measurementPosition = number == 1 ? 17.5 : 82.5;
		const auto fit = GeneralPort::makeFit(section, 0.001);
		const auto belowCutoff = PortModeSolver::solve(fit, 5.e9, 1);
		EXPECT_THROW(GeneralPort::writePort(section, fit, belowCutoff.front(), 5.e9, number, path, command), std::runtime_error);
		const auto modes = PortModeSolver::solve(fit, 10.e9, 2);
		GeneralPort::writePort(section, fit, modes.front(), 10.e9, number, path, command, 8.e9, 12.e9);
		const auto fields = GeneralPort::resultFields("Port Modes", std::to_string(number), 10., "GHz", section, fit, modes);
		ASSERT_EQ(fields.size(), 4u);
		EXPECT_EQ(fields[0].path, "Port Modes/Port " + std::to_string(number) + "/Mode 1/E-Field (10 GHz)");
		EXPECT_EQ(fields[3].path, "Port Modes/Port " + std::to_string(number) + "/Mode 2/H-Field (10 GHz)");
		for (const auto& field : fields)
		{
			EXPECT_FALSE(field.data.magnitude.empty());
			EXPECT_FALSE(field.data.phase.empty());
		}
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
s = np.array([power_wave(ports[i],False) / power_wave(ports[1],True) for i in (1,2)])
)PY";
	const auto solver = qEnvironmentVariable("OPENTWIN_DEV_ROOT").toStdString() + "/Deployment/openEMSSolver";
	std::string output;
	SubprocessManager process([](int) {}, [&](const std::string& text) { output += text; });
	try
	{
		std::ostringstream helpers;
		GeneralPort::writePowerWaves(helpers);
		process.execute(solver, path, setup + helpers.str() + R"PY(
for i,z,t in [(1,12,17.5),(2,88,82.5)]:
    ports[i] = FDTD.AddRectWaveGuidePort(i,np.array([0,0,z],dtype=float),np.array([22.86,10.16,t],dtype=float),'z',.02286,.01016,'TE10',1)
)PY" + run + "np.save(Path(Sim_Path) / 'reference.npy', s)\n", 1.e-6);
		process.execute(solver, path, setup + command.str() + R"PY(
# Retain the stock mode match side by side for the common-cutoff check.
legacy = {}
for i,port in ports.items():
    legacy[i] = WaveguidePort(CSX, i+2, port.start, port.stop, 'z', None, None, np.pi/.02286,
                              E_WG_file=port.E_file, H_WG_file=port.H_file)
    assert [prop.GetProbeType() for prop in port.port_props[-2:]] == [12,13]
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
# Compare the numerical mode with the old openEMS projection on the same files.
for port in ports.values():
    assert port.kind == 'TE'
    # All TE10 primal v intervals contribute to the cross power.
    np.testing.assert_allclose(port.projection_power, 1., atol=1e-10)
    np.testing.assert_allclose(port.i_time-port.u_time, port.dt/2, atol=1e-18)
    np.testing.assert_allclose(port.P_inc, abs(port.uf_inc)**2/(2*port.Z_ref))
    omega = 2*np.sin(np.pi*freq*port.dt)/port.dt
    np.testing.assert_allclose(port.Z_ref, omega*1.256637061e-6/port.beta_tilde, rtol=1e-6)
for port in legacy.values():
    port.CalcPort(folder, freq, ref_plane_shift=-12.)
common_kc = np.array([legacy[i].uf_ref / legacy[1].uf_inc for i in (1,2)])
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

static void checkCoaxPowerWaves(bool step)
{
	QTemporaryDir directory;
	ASSERT_TRUE(directory.isValid());
	const auto path = directory.path().toStdString();
	std::ostringstream command;
	command << std::setprecision(12) << "eps_left = " << (step ? 1. : 2.25) << "\n" << R"PY(
from pathlib import Path
import numpy as np
from openEMS import openEMS
from CSXCAD import ContinuousStructure
Sim_Path = str(Path.cwd())
FDTD = openEMS(NrTS=6500, EndCriteria=0.)
FDTD.SetGaussExcite(4e9, 2e9)
FDTD.SetBoundaryCond(['PEC']*4 + ['PML_8']*2)
CSX = ContinuousStructure()
FDTD.SetCSX(CSX)
grid = CSX.GetGrid()
grid.SetDeltaUnit(.001)
for axis in ('x','y'):
    grid.AddLine(axis, np.arange(25)*.25)
grid.AddLine('z', np.arange(101)*.5)
CSX.AddMaterial('dielectric',epsilon=2.25).AddBox([0,0,0 if eps_left == 2.25 else 25],[6,6,50],priority=1)
pec = CSX.AddMetal('conductors')
for i in range(24):
    for j in range(24):
        if not 4 <= np.hypot(i-11.5,j-11.5) <= 12:
            pec.AddBox([i*.25,j*.25,0],[(i+1)*.25,(j+1)*.25,50],priority=2)
ports = {}
)PY";
	GeneralPort::writePowerWaves(command);
	for (int number : { 1, 2 })
	{
		auto section = guide(2, number == 1, number == 1 ? 6. : 44., true);
		if (step && number == 1) section.materials[1].epsilon = 1.;
		section.measurementPosition = number == 1 ? 10. : 40.;
		const auto fit = GeneralPort::makeFit(section, 0.001);
		const auto modes = PortModeSolver::solve(fit, 4.e9, 1);
		GeneralPort::writePort(section, fit, modes.front(), 4.e9, number, path, command);
	}
	command << R"PY(
CSX.GetPropertiesByName('port_excite_2')[0].SetExcitation(np.zeros(3))
folder = str(Path(Sim_Path) / 'run')
FDTD.Run(folder, cleanup=True, numThreads=2)
freq = np.array([3e9,4e9,5e9])
k0 = 2*np.pi*freq/299792458.
for port, index in [(ports[1],np.sqrt(eps_left)), (ports[2],1.5)]:
    assert port.kind == 'TEM'
    port.CalcPort(folder, freq, ref_plane_shift=-6.)
    np.testing.assert_allclose(port.beta_tilde,k0*index*np.sinc(freq*port.dt),rtol=1e-7)
    np.testing.assert_allclose(port.wave_impedance,376.730313/index,rtol=1e-6)
    np.testing.assert_allclose(port.Z_ref,376.730313*np.log(3)/(2*np.pi*index),rtol=.12)
    np.testing.assert_allclose(port.P_inc,abs(port.if_inc)**2*port.Z_ref/2)
s11 = power_wave(ports[1],False)/power_wave(ports[1],True)
s21 = power_wave(ports[2],False)/power_wave(ports[1],True)
n = np.sqrt(eps_left)
gamma = (n-1.5)/(n+1.5)
r = gamma*np.exp(-1j*k0*n*.05)
t = np.sqrt(1-gamma**2)*np.exp(-1j*k0*(n+1.5)*.025)
balance = abs(s11)**2+abs(s21)**2
print(f'Coax errors: {max(abs(s11-r))}, {max(abs(s21-t))}, power: {max(abs(balance-1))}',flush=True)
np.testing.assert_allclose(s11,r,atol=.01)
np.testing.assert_allclose(s21,t,atol=.01)
np.testing.assert_allclose(balance,1,atol=.01)
)PY";
	std::string output;
	SubprocessManager process([](int) {}, [&](const std::string& text) { output += text; });
	const auto solver = qEnvironmentVariable("OPENTWIN_DEV_ROOT").toStdString() + "/Deployment/openEMSSolver";
	try
	{
		process.execute(solver, path, command.str(), 1.e-6);
		const auto pos = output.find("Coax errors:");
		if (pos != std::string::npos) std::cout << output.substr(pos, output.find('\n', pos) - pos) << std::endl;
	}
	catch (const std::exception& error)
	{
		FAIL() << error.what() << "\n" << output;
	}
}

TEST(PortModeFields, DielectricCoaxPowerWaves)
{
	checkCoaxPowerWaves(false);
}

TEST(PortModeFields, CoaxDielectricStepPowerWaves)
{
	checkCoaxPowerWaves(true);
}

static void checkCoarseDispersion(bool coax)
{
	QTemporaryDir directory;
	ASSERT_TRUE(directory.isValid());
	const auto path = directory.path().toStdString();
	const double dz = coax ? 4. : 3.;
	std::ostringstream command;
	command << std::setprecision(12) << "coax = " << (coax ? "True" : "False") << "\ndz = " << dz << R"PY(
from pathlib import Path
import numpy as np
from openEMS import openEMS
from CSXCAD import ContinuousStructure
Sim_Path = str(Path.cwd())
FDTD = openEMS(NrTS=13000 if coax else 3000, EndCriteria=0., OverSampling=4)
FDTD.SetGaussExcite(4e9 if coax else 10e9, 2e9)
FDTD.SetBoundaryCond(['PEC']*4 + ['PML_8']*2)
CSX = ContinuousStructure()
FDTD.SetCSX(CSX)
grid = CSX.GetGrid()
grid.SetDeltaUnit(.001)
grid.AddLine('z',np.arange(57)*dz)
if coax:
    for axis in ('x','y'):
        grid.AddLine(axis,np.arange(25)*.25)
    CSX.AddMaterial('dielectric',epsilon=2.25).AddBox([0,0,0],[6,6,56*dz],priority=1)
    pec = CSX.AddMetal('conductors')
    for i in range(24):
        for j in range(24):
            if not 4 <= np.hypot(i-11.5,j-11.5) <= 12:
                pec.AddBox([i*.25,j*.25,0],[(i+1)*.25,(j+1)*.25,56*dz],priority=2)
else:
    grid.AddLine('x',np.linspace(0,22.86,17))
    grid.AddLine('y',np.linspace(0,10.16,9))
ports = {}
)PY";
	GeneralPort::writePowerWaves(command);
	for (int number : { 1, 2 })
	{
		auto section = guide(2, number == 1, dz * (number == 1 ? 12 : 44), coax);
		section.measurementPosition = dz * (number == 1 ? 17 : 39);
		const auto fit = GeneralPort::makeFit(section, 0.001);
		const double frequency = coax ? 4.e9 : 10.e9;
		const auto modes = PortModeSolver::solve(fit, frequency, 1);
		GeneralPort::writePort(section, fit, modes.front(), frequency, number, path, command);
	}
	command << R"PY(
CSX.GetPropertiesByName('port_excite_2')[0].SetExcitation(np.zeros(3))
folder = str(Path(Sim_Path) / 'run')
FDTD.Run(folder, cleanup=True, numThreads=2)
freq = np.array([3e9,4e9,5e9] if coax else [9e9,10e9,11e9])
p,q = ports[1],ports[2]
for port in (p,q):
    port.CalcPort(folder,freq,ref_plane_shift=-12*dz)
    assert port.u_time[1]-port.u_time[0] > 1.5*port.dt
# Compare the raw electric probe spectra before separation or plane shifting.
measured = q.u_data.ui_f_val[0]/p.u_data.ui_f_val[0]
length = q.measurement-p.measurement
k = 2*np.pi*freq*(1.5 if coax else 1.)/299792458.
analytic = length*np.sqrt(k**2-(0 if coax else np.pi/.02286)**2)
fit = length*np.sqrt(k**2-p.kc**2)
corrected = p.phase_between(p.measurement,q.measurement)
def error(prediction, signal):
    return np.max(abs(np.angle(signal*np.exp(1j*prediction),deg=True)))
errors = [error(phi,measured) for phi in (analytic,fit,corrected)]
full = error(p.phase_between(0,p.axis[-1]),q.b/p.a)
print('Phase errors (deg): ' + str([float(e) for e in errors+[full]]),flush=True)
assert errors[2] < .3 and errors[2] < errors[1]*.1
assert full < .3
np.testing.assert_allclose(p.beta*length,corrected,rtol=1e-10)
# Check partial intervals and both signs independently of the uniform run.
graded = GeneralWaveguidePort.__new__(GeneralWaveguidePort)
graded.number = 3
graded.axis = np.array([0., .001, .003, .006])
graded.beta_tilde = p.beta_tilde
expected = sum(2*frac*np.arcsin(width*p.beta_tilde/2)
               for width,frac in [(.001,.5),(.002,1.),(.003,.25)])
np.testing.assert_allclose(graded.phase_between(.0005,.00375),expected)
np.testing.assert_allclose(graded.phase_between(.00375,.0005),-expected)
with np.testing.assert_raises(ValueError):
    graded._half_phase(1.)
)PY";
	std::string output;
	SubprocessManager process([](int) {}, [&](const std::string& text) { output += text; });
	const auto solver = qEnvironmentVariable("OPENTWIN_DEV_ROOT").toStdString() + "/Deployment/openEMSSolver";
	try
	{
		process.execute(solver, path, command.str(), 1.e-6);
		const auto pos = output.find("Phase errors");
		if (pos != std::string::npos) std::cout << output.substr(pos, output.find('\n', pos) - pos) << std::endl;
	}
	catch (const std::exception& error)
	{
		FAIL() << error.what() << "\n" << output;
	}
}

TEST(PortModeFields, CoarseRectangularDispersion)
{
	checkCoarseDispersion(false);
}

TEST(PortModeFields, CoarseCoaxDispersion)
{
	checkCoarseDispersion(true);
}

TEST(PortModeFields, OnlyPlanarViewsWithArrowsByDefault)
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
			EXPECT_EQ(selection(vis.GetNameVisType()), vis.GetValueArrows2D());
			EXPECT_EQ(selection(vis.GetNameVisQuantity()), vis.GetValueQuantityPhaseProjected());
			auto phase = dynamic_cast<EntityPropertiesDouble*>(view.getProperties().getProperty(vis.GetNamePhase()));
			ASSERT_NE(phase, nullptr);
			EXPECT_DOUBLE_EQ(phase->getValue(), 0.);
			EXPECT_EQ(selection(plane.GetPropertyNameNormal()), std::string(1, "XYZ"[axis]));
			auto* type = dynamic_cast<EntityPropertiesSelection*>(view.getProperties().getProperty(vis.GetNameVisType()));
			ASSERT_NE(type, nullptr);
			for (const auto& value : { vis.GetValueContour2D(), vis.GetValueArrows2D() })
			{
				type->setValue(value);
				view.updatePropertyVisibilities();
				EXPECT_EQ(type->getValue(), value);
				ASSERT_EQ(type->getOptions().size(), 2u);
				EXPECT_EQ(type->getOptions()[0].first, vis.GetValueArrows2D());
				EXPECT_EQ(type->getOptions()[1].first, vis.GetValueContour2D());
			}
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
