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
#include "SubprocessManager.h"

#include <QTemporaryDir>
#include <gtest/gtest.h>
#include <iostream>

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

TEST(Excitation, RectangularGuide)
{
	QTemporaryDir directory;
	ASSERT_TRUE(directory.isValid());
	std::string output;
	SubprocessManager process([](int) {}, [&](const std::string& text) { output += text; });
	const std::string script = std::string(bandLimitedExcitation) + R"PY(
from pathlib import Path
from types import SimpleNamespace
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
ports = {i:fdtd.AddRectWaveGuidePort(i,np.array([0.,0.,z]),np.array([22.86,10.16,t]),
         'z',.02286,.01016,'TE10',int(i==1)) for i,z,t in [(1,15.,20.),(2,485.,480.)]}
duration = configure_excitation(fdtd, ports, 'Automatic', 6.6e9, 12e9)
fc = 299792458/.04572
assert abs(duration*(6.6e9-fc)-4.5)<1e-9
path = Path.cwd()/'run_1'
path.mkdir()
(path/'ABORT').touch()
run_excitation(fdtd,str(path),1,duration,limit,numThreads=1)
assert not (path/'ABORT').exists()
stats = np.loadtxt(path/'openEMS_stats.txt',comments='%')
assert stats[3] > duration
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
	EXPECT_NE(output.find("Energy estimate excludes Cartesian PML cells."), std::string::npos);
	EXPECT_NE(output.find("WARNING: The remaining"), std::string::npos);
	EXPECT_NE(output.find("Energy stop criterion reached after excitation."), std::string::npos) << output;
	EXPECT_EQ(output.find("OT_KAISER"), std::string::npos);
	EXPECT_EQ(output.find("aborting simulation gracefully"), std::string::npos);
	std::cout << output.substr(output.rfind("WR90:")) << std::endl;
}
