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
#include "OTModelEntities/EntitySolverOpenEMS.h"
#include "FieldDumpArguments.h"
#include "SubprocessManager.h"

#include <QTemporaryDir>
#include <gtest/gtest.h>
#include <iostream>

TEST(Excitation, NewSolverDefaultsToAutomatic)
{
	EntitySolverOpenEMS solver;
	std::string folder = "Meshes", name = "Meshes/Test";
	ot::UID folderId = 1, meshId = 2;
	solver.createProperties(folder, folderId, name, meshId);
	auto type = dynamic_cast<EntityPropertiesSelection*>(solver.getProperties().getProperty("Type", "Excitation"));
	ASSERT_NE(type, nullptr);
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
