// @otlicense
// File: ExcitationTest.cpp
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

#include "BandLimitedExcitation.h"
#include "ExcitationMonitor.h"
#include "FDTDSolver.h"
#include <sstream>
#include "OTModelEntities/EntitySolverOpenEMS.h"
#include "FieldDumpArguments.h"
#include "SubprocessManager.h"

#include <QTemporaryDir>
#include <gtest/gtest.h>
#include <iostream>
#include <chrono>

TEST(Excitation, NewSolverDefaultsToAutomatic)
{
	EntitySolverOpenEMS solver;
	std::string folder = "Meshes", name = "Meshes/Test";
	ot::UID folderId = 1, meshId = 2;
	solver.createProperties(folder, folderId, name, meshId);
	auto type = dynamic_cast<EntityPropertiesSelection*>(solver.getProperties().getProperty("Type", "Excitation"));
	ASSERT_NE(type, nullptr);
	auto method = dynamic_cast<EntityPropertiesSelection*>(solver.getProperties().getProperty("Time step method", "Simulation"));
	ASSERT_NE(method, nullptr);
	EXPECT_EQ(method->getValue(), "Rennings");
	const auto methods = method->getOptionStrings();
	ASSERT_EQ(methods.size(), 2u);
	EXPECT_EQ(methods.front(), "Rennings");
	EXPECT_EQ(methods.back(), "CFL");
	EXPECT_EQ(type->getValue(), "Automatic");
}

TEST(Excitation, KaiserReportExcludesZeroTail)
{
	ExcitationMonitor monitor(QDir(), 1.e-5);
	auto send = [&](std::string line) { monitor.processLine(line); return line; };
	const std::string length = "Excitation signal length is: 400000 timesteps (2.63351e-07s)\r\n";
	const std::string limit = "Max. number of timesteps: 400000 ( --> 1 * Excitation signal length)\r\n";
	EXPECT_EQ(send(length), length);
	send("OT_KAISER 1 225e-9 400000\n");
	EXPECT_EQ(send("FDTD timestep is: 6.58377e-13 s;\n"),
		"FDTD timestep is: 6.58377e-13 s;\n"
		"Excitation signal length: 341750 timesteps (225.00 ns)\n"
		"Max. number of timesteps: 400000 (263.35 ns)\n"
		"Available decay time: 58250 timesteps (38.35 ns)\n"
		"WARNING: The remaining timesteps may be insufficient for the fields to decay.\n");
	EXPECT_TRUE(send(length).empty());
	EXPECT_TRUE(send(limit).empty());
	send("Time for 400000 iterations\n");
	EXPECT_EQ(send(limit), limit);
}

TEST(Excitation, GuardAndStepBudget)
{
	QTemporaryDir directory;
	ASSERT_TRUE(directory.isValid());
	QDir root(directory.path());
	ASSERT_TRUE(root.mkdir("run_1"));
	ASSERT_TRUE(root.mkdir("run_2"));
	ExcitationMonitor monitor(root, 1.e-5);
	auto send = [&](std::string line) { monitor.processLine(line); return line; };
	send("OT_KAISER 1 4e-9 10000\n");
	EXPECT_NE(send("FDTD timestep is: 1e-12 s;\n").find("WARNING"), std::string::npos);
	send("[@ 4s] Timestep: 3500 || Energy: ~1e-10 (-70.01dB)\n");
	send("[@ 8s] Timestep: 4500 || Energy: ~1e-10 (-49.99dB)\n");
	EXPECT_FALSE(root.exists("run_1/ABORT"));
	send("[@ 12s] Timestep: 4600 || Energy: ~1e-10 (-50.01dB)\n");
	EXPECT_TRUE(root.exists("run_1/ABORT"));
	EXPECT_TRUE(monitor.error().empty());
	send("Time for 4601 iterations\n");
	send("OT_KAISER 2 4e-9 4000\n");
	send("FDTD timestep is: 1e-12 s;\n");
	EXPECT_TRUE(root.exists("run_2/ABORT"));
	EXPECT_FALSE(monitor.error().empty());
}

TEST(Excitation, TimestepWarningIsOnlyHiddenOnUserAbort)
{
	QTemporaryDir directory;
	ASSERT_TRUE(directory.isValid());
	QDir root(directory.path());
	ASSERT_TRUE(root.mkdir("run_1"));
	ExcitationMonitor monitor(root, 1.e-5);
	auto send = [&](std::string line) { monitor.processLine(line); return line; };
	send("OT_GAUSS 1\n");
	const std::string warning = "RunFDTD: Warning: Max. number of timesteps was reached before the end-criteria of -50dB was reached... \r\n";
	const std::string advice = "\tYou may want to choose a higher number of max. timesteps... \r\n";
	EXPECT_EQ(send(warning), warning);
	EXPECT_EQ(send(advice), advice);
	monitor.requestUserStop();
	EXPECT_TRUE(send("openEMS::CheckAbortCond(): Found file \"ABORT\", aborting simulation gracefully...\r\n").empty());
	EXPECT_TRUE(send(warning).empty());
	EXPECT_TRUE(send(advice).empty());
	EXPECT_EQ(send("RunFDTD: Warning: other warning\n"), "RunFDTD: Warning: other warning\n");
}

static void checkUserAbortOutput(const std::string& log)
{
	EXPECT_EQ(log.find("openEMS::CheckAbortCond()"), std::string::npos) << log;
	EXPECT_EQ(log.find("Max. number of timesteps was reached"), std::string::npos) << log;
	EXPECT_EQ(log.find("higher number of max. timesteps"), std::string::npos) << log;
	EXPECT_NE(log.find(" iterations:"), std::string::npos) << log;
	EXPECT_EQ(log.find("Time for 1000000 iterations"), std::string::npos) << log;
}

// Allow the native engine to collect samples before requesting a stop.
static auto abortDuringFirstRun(const SubprocessManager& process)
{
	using Clock = std::chrono::steady_clock;
	return [&process, started = Clock::time_point{}]() mutable {
		if (process.getLogText().find("Running FDTD engine") == std::string::npos) return false;
		const auto now = Clock::now();
		if (started == Clock::time_point{}) started = now;
		return now - started >= std::chrono::milliseconds(250);
	};
}

TEST(Excitation, UserAbortKeepsPartialResults)
{
	for (const double duration : { 0., 1.e-6 })
	{
		QTemporaryDir directory;
		ASSERT_TRUE(directory.isValid());
		SubprocessManager process([](int) {}, [](const std::string&) {});
		const std::string script = std::string(bandLimitedExcitation) + R"PY(
from pathlib import Path
import numpy as np
from openEMS import openEMS
from CSXCAD import ContinuousStructure
fdtd = openEMS(NrTS=1000000, EndCriteria=1e-12)
fdtd.SetGaussExcite(1e9, 5e8)
fdtd.SetBoundaryCond(['PEC'] * 6)
csx = ContinuousStructure()
fdtd.SetCSX(csx)
grid = csx.GetGrid()
grid.SetDeltaUnit(.001)
for axis in 'xyz':
    grid.AddLine(axis, np.arange(-10, 11, dtype=float))
port = fdtd.AddLumpedPort(1, 50, [0,0,-1], [0,0,1], 'z', 1)
path = Path.cwd()/'run_1'
path.mkdir()
run_excitation(fdtd, str(path), 1, )PY" + (duration ? "1e-6" : "0") + R"PY(, 1000000, numThreads=1)
assert (path.parent/'ABORT').exists()
assert not (path/'ABORT').exists()
port.CalcPort(str(path), np.array([1e9]))
assert len(port.ut_tot) > 1 and np.isfinite(port.ut_tot).all()
assert np.isfinite(port.uf_inc).all()
print('postprocessing complete')
)PY";
		try
		{
			ASSERT_TRUE(process.execute(qEnvironmentVariable("OPENTWIN_DEV_ROOT").toStdString() + "/Deployment/openEMSSolver",
				directory.path().toStdString(), script, 1.e-12, abortDuringFirstRun(process)));
		}
		catch (const std::exception& error)
		{
			FAIL() << error.what() << "\n" << process.getLogText();
		}
		const auto& log = process.getLogText();
		checkUserAbortOutput(log);
		EXPECT_NE(log.find("postprocessing complete"), std::string::npos);
		EXPECT_EQ(log.find("Energy stop criterion reached"), std::string::npos);
	}
}

TEST(Excitation, AbortFirstOfTwoPorts)
{
	QTemporaryDir directory;
	ASSERT_TRUE(directory.isValid());
	const auto solverDir = qEnvironmentVariable("OPENTWIN_DEV_ROOT").toStdString() + "/Deployment/openEMSSolver";
	const auto workDir = directory.path().toStdString();
	std::stringstream script;
	FDTDSolver::addPreparationData(script, solverDir, workDir);
	GeneralPort::writePowerWaves(script);
	script << bandLimitedExcitation << R"PY(
max_steps = 1000000
f_start, f_stop, f_samples = 5e8, 1.5e9, 11
excitation_type = 'Gaussian'
FDTD = openEMS(NrTS=max_steps, EndCriteria=1e-12)
FDTD.SetBoundaryCond(['PEC'] * 6)
CSX = ContinuousStructure()
FDTD.SetCSX(CSX)
grid = CSX.GetGrid()
grid.SetDeltaUnit(.001)
for axis in 'xyz':
    grid.AddLine(axis, np.arange(-10, 11, dtype=float))
ports = {i: FDTD.AddLumpedPort(i, 50, [x,0,-1], [x,0,1], 'z', 1)
         for i, x in [(1,-4), (2,4)]}
)PY";
	FDTDSolver::addSolverRun(script, { {{1, 1.}}, {{2, 1.}} }, {}, false);
	FDTDSolver::addSparameterPostprocessing(script);
	script << R"PY(
assert excitation_list == [{1: 1.}]
folder = Path(Sim_Path) / 'run_1'
for name, probe in [('et', 'port_u_1'), ('ht', 'port_i_1')]:
    raw = np.loadtxt(folder / name)
    plot = np.loadtxt(folder / (name + '_plot'))
    port_dt = np.diff(np.loadtxt(folder / probe, max_rows=2)[:,0])[0]
    stride = round(port_dt / (raw[1,0] - raw[0,0]))
    assert stride > 1
    expected = raw[::stride]
    np.testing.assert_array_equal(plot, expected[:np.flatnonzero(expected[:,1])[-1]+1])
    np.testing.assert_allclose(plot[1,0]-plot[0,0], port_dt, rtol=1e-5)

# Custom pulses have a long zero tail. Keep internal zeros and small values.
for name, offset in [('et', 0.), ('ht', .5)]:
    dt = np.diff(np.loadtxt(folder / 'port_u_1', max_rows=2)[:,0])[0] / 3
    np.savetxt(folder / name, np.column_stack(((np.arange(1000)+offset)*dt, [0.,1.,2.,3.,1.,2.,0.,1.,2.,1e-30]+[0.]*990)))
write_excitation_plots(folder, ports)
for name in ['et', 'ht']:
    np.testing.assert_array_equal(np.loadtxt(folder / (name + '_plot')), np.loadtxt(folder / name)[:10:3])
for name in ['s1,1', 's2,1']:
    data = np.loadtxt(Path(Sim_Path) / name)
    assert data.shape == (f_samples, 3) and np.isfinite(data).all(), name
    assert np.any(data[:,1:] != 0), name
)PY";

	SubprocessManager process([](int) {}, [](const std::string&) {});
	try
	{
		ASSERT_TRUE(process.execute(solverDir, workDir, script.str(), 1.e-12, abortDuringFirstRun(process)));
	}
	catch (const std::exception& error)
	{
		FAIL() << error.what() << "\n" << process.getLogText();
	}
	const auto& log = process.getLogText();
	EXPECT_NE(log.find("Starting solver run 1 of 2: excitation port 1"), std::string::npos) << log;
	checkUserAbortOutput(log);
	EXPECT_EQ(log.find("Starting solver run 2"), std::string::npos);
	QDir root(directory.path());
	EXPECT_TRUE(root.exists("run_1/port_u_1"));
	EXPECT_TRUE(root.exists("run_1/port_u_2"));
	EXPECT_FALSE(root.exists("run_2"));
	EXPECT_FALSE(root.exists("s1,2"));
	EXPECT_FALSE(root.exists("s2,2"));
}

TEST(FieldDump, OriginalCellCentresAtExtendedBoundaries)
{
	const std::vector<double> lines{ -4., -3.7037037037, 0., 22.8977037037, 23.194 };
	double low = lines.front(), high = lines.back();
	limitFieldDumpToCellCentres(lines, low, high);
	EXPECT_GT(low, -3.85185185185);
	EXPECT_LT(low, lines[1]);
	EXPECT_LT(high, 23.04585185185);
	EXPECT_GT(high, lines[3]);

	low = -2.;
	high = 10.;
	limitFieldDumpToCellCentres(lines, low, high);
	EXPECT_EQ(low, -2.);
	EXPECT_EQ(high, 10.);
	low = high = lines.back();
	limitFieldDumpToCellCentres(lines, low, high);
	EXPECT_EQ(low, high);
	EXPECT_NEAR(high, 23.04585185185, 1.e-12);
}

TEST(Excitation, FrequencyDumpOversampling)
{
	EXPECT_TRUE(fieldDumpFrequencyArguments("").empty());
	EXPECT_EQ(fieldDumpFrequencyArguments("8e9"), ", frequency=[8e9], over_sampling=2");
	double low = 0., high = 150.;
	limitFieldDumpToCellCentres({ 0., 1.25, 148.75, 150. }, low, high);
	QTemporaryDir directory;
	ASSERT_TRUE(directory.isValid());
	std::string output;
	SubprocessManager process([](int) {}, [&](const std::string& text) { output += text; });
	const std::string script = std::string(bandLimitedExcitation) + R"PY(
from pathlib import Path
import h5py
import numpy as np
from openEMS import openEMS
from CSXCAD import ContinuousStructure
fdtd = openEMS(NrTS=6000, EndCriteria=0, OverSampling=4)
configure_excitation(fdtd, {}, 'Gaussian', 0., 8e9)
fdtd.SetBoundaryCond(['PEC']*4+['PML_8']*2)
csx = ContinuousStructure()
fdtd.SetCSX(csx)
grid = csx.GetGrid()
grid.SetDeltaUnit(.001)
grid.AddLine('x', np.linspace(0,22.86,17))
grid.AddLine('y', np.linspace(0,10.16,5))
grid.AddLine('z', np.arange(-18.75,169.,1.25))
port = fdtd.AddRectWaveGuidePort(1,np.array([0.,0.,-6.25]),np.array([22.86,10.16,0.]),
                                'z',.02286,.01016,'TE10',1)
for name, kind in [('E',10), ('H',11)]:
    dump = csx.AddDump(name, dump_type=kind, dump_mode=2, file_type=1)PY" +
		fieldDumpFrequencyArguments("7.5e9,8e9") + R"PY()
    assert dump.GetOverSampling() == 2
    ref = csx.AddDump(name+'ref', dump_type=kind, dump_mode=2, file_type=1,
                      frequency=[7.5e9,8e9], over_sampling=8)
    for box in (dump,ref):
        box.AddBox([0.,5.08,)PY" + std::to_string(low) + "],[21.43125,5.08," + std::to_string(high) + R"PY(])
path = Path.cwd()/'run_1'
fdtd.Run(str(path), numThreads=1)
for name in ('E','H'):
    with h5py.File(path/(name+'.h5')) as actual, h5py.File(path/(name+'ref.h5')) as ref:
        np.testing.assert_allclose(actual['Mesh/z'][:]*1000, np.arange(.625,150.,1.25))
        for key in ('FieldData/FD/f0','FieldData/FD/f1'):
            v,w = actual[key][:],ref[key][:]
            assert np.linalg.norm(v-w) < .01*np.linalg.norm(w), (name,key)
)PY";
	try
	{
		process.execute(qEnvironmentVariable("OPENTWIN_DEV_ROOT").toStdString() + "/Deployment/openEMSSolver",
			directory.path().toStdString(), script, 1.e-7);
	}
	catch (const std::exception& error)
	{
		FAIL() << error.what() << "\n" << output;
	}
}

TEST(Excitation, RectangularGuide)
{
	QTemporaryDir directory;
	ASSERT_TRUE(directory.isValid());
	std::string output;
	SubprocessManager process([](int) {}, [&](const std::string& text) { output += text; });
	const std::string script = std::string(bandLimitedExcitation) + R"PY(
from pathlib import Path
from types import SimpleNamespace
import h5py
import numpy as np
from openEMS import openEMS
from CSXCAD import ContinuousStructure
limit = 120000
fdtd = openEMS(NrTS=limit, EndCriteria=1e-7, OverSampling=100)
assert not configure_excitation(fdtd, {1:object(),2:SimpleNamespace(kc=0)}, 'Automatic', 0., 12e9)
mode = SimpleNamespace(kc=3., beta0=4., f0=11e9)
assert np.isclose(configure_excitation(fdtd, {1:mode}, 'Automatic', 6.7e9, 12e9)*1e9, 45.)
try:
    configure_excitation(fdtd, {1:mode}, 'Band Limited', 6.5e9, 12e9)
    assert False
except ValueError:
    pass
fdtd.SetBoundaryCond(['PEC']*4+['PML_8']*2)
csx = ContinuousStructure()
fdtd.SetCSX(csx)
g = csx.GetGrid()
g.SetDeltaUnit(.001)
g.AddLine('x',np.linspace(0,22.86,17))
g.AddLine('y',np.linspace(0,10.16,5))
g.AddLine('z',np.arange(0.,501,1.25))
# The default frequency dump samples at the excitation's Nyquist interval.
# Undersampling folds the upper passband into the 9 GHz travelling wave.
csx.AddDump('E9', dump_type=10, dump_mode=1, file_type=1, frequency=[9e9]).AddBox(
    [0.,5.08,50.], [22.86,5.08,450.])
ports = {i:fdtd.AddRectWaveGuidePort(i,np.array([0.,0.,z]),np.array([22.86,10.16,t]),
         'z',.02286,.01016,'TE10',int(i==1)) for i,z,t in [(1,15.,20.),(2,485.,480.)]}
duration = configure_excitation(fdtd, ports, 'Automatic', 6.6e9, 12e9)
fc = 299792458/.04572
assert abs(duration*(6.6e9-fc)-4.5)<1e-9
path = Path.cwd()/'run_1'
path.mkdir()
(path/'ABORT').touch()
run_excitation(fdtd,str(path),1,duration,limit,numThreads=1,energy_margin_zmin='16',energy_margin_zmax='16')
assert not (path/'ABORT').exists()
stats = np.loadtxt(path/'openEMS_stats.txt',comments='%')
assert stats[3] > duration
with h5py.File(path/'E9.h5','r') as dump:
    ey = abs(dump['FieldData/FD/f0'][1,8,0,:])
    assert ey.size == 321 and ey.min() > .98*ey.max(), (ey.shape, ey.min(), ey.max())
x = np.loadtxt(path/'et',usecols=1)
spectrum = abs(np.fft.rfft(x,1048576))
freq = np.fft.rfftfreq(1048576,stats[1])
atten = 20*np.log10(spectrum[freq<=fc].max()/spectrum.max())
assert atten < -60, atten
band = spectrum[(freq>=6.6e9)&(freq<=12e9)]
assert band.min() > .99*band.max()
for port in ports.values():
    port.CalcPort(str(path),np.array([6.6e9,8e9,10e9,12e9]))
s21 = 20*np.log10(abs(ports[2].uf_ref/ports[1].uf_inc))
print(f'WR90: stopband {atten:.2f} dB, time {stats[3]*1e9:.2f} ns, S21 dB {s21}')
assert abs(s21[0]-.09384)<.01 and np.max(abs(s21[1:]))<.01
)PY";
	try
	{
		process.execute(qEnvironmentVariable("OPENTWIN_DEV_ROOT").toStdString() + "/Deployment/openEMSSolver",
			directory.path().toStdString(), script, 1.e-7);
	}
	catch (const std::exception& error)
	{
		FAIL() << error.what() << "\n" << output;
	}
	EXPECT_NE(output.find("WARNING: Fmin"), std::string::npos);
	EXPECT_EQ(output.find("Energy estimate excludes Cartesian PML cells."), std::string::npos);
	EXPECT_NE(output.find("WARNING: The remaining"), std::string::npos);
	EXPECT_NE(output.find("Energy stop criterion reached after excitation."), std::string::npos) << output;
	EXPECT_EQ(output.find("OT_KAISER"), std::string::npos);
	EXPECT_EQ(output.find("openEMS - dump simulation statistics"), std::string::npos);
	EXPECT_EQ(output.find("aborting simulation gracefully"), std::string::npos);
	std::cout << output.substr(output.rfind("WR90:")) << std::endl;
}
