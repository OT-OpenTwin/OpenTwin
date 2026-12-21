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
		GeneralPort::writePort(section, fit, modes.front(), 10.e9, number, path, command);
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
    # TE10 E_v is constant in v. The two boundary nodes are excluded,
    # leaving 7 of 8 cell widths in the 1 W electric projection.
    np.testing.assert_allclose(port.e1**2, 2*port.z0*7/8, rtol=1e-6)
    np.testing.assert_allclose(port.P_inc, abs(port.uf_inc)**2/(2*port.Z_ref))
    omega = 2*np.sin(np.pi*freq*port.dt)/port.dt
    np.testing.assert_allclose(port.Z_ref, omega*1.256637061e-6/port.beta_tilde, rtol=1e-6)
    port.kc = np.pi / .02286
    WaveguidePort.CalcPort(port, folder, freq, ref_plane_shift=-12.)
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
