// @otlicense
// File: test.cpp
//
// License:
// Copyright 2025 by OpenTwin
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
#include "SubprocessManager.h"

#include <QTemporaryDir>
#include <QDir>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <chrono>
#include <thread>

TEST(OpenEMSProcess, RetryLockedWorkingDirectory)
{
	QTemporaryDir work;
	ASSERT_TRUE(work.isValid());
	ASSERT_TRUE(QDir(work.path()).mkdir("run_1"));
	const auto path = work.filePath("run_1/port_ut_1").toStdWString();
	HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
	ASSERT_NE(file, INVALID_HANDLE_VALUE);
	const auto directory = work.path().toStdString();
	EXPECT_TRUE(SubprocessManager::removeWorkingDirectory(directory));
	EXPECT_TRUE(QDir(work.path()).exists());
	std::jthread release([file]() {
		std::this_thread::sleep_for(std::chrono::milliseconds(100));
		CloseHandle(file);
	});
	const auto result = SubprocessManager::removeWorkingDirectory(directory);
	EXPECT_FALSE(result) << result.message();
	EXPECT_FALSE(QDir(work.path()).exists());
	EXPECT_FALSE(SubprocessManager::removeWorkingDirectory(directory));
}
#endif

TEST(OpenEMSProcess, RunPrivateInterpreter)
{
	QTemporaryDir workDir(QDir::tempPath() + "/OpenEMS test XXXXXX");
	ASSERT_TRUE(workDir.isValid());
	const std::string solverDir = qEnvironmentVariable("OPENTWIN_DEV_ROOT").toStdString() + "/Deployment/openEMSSolver";
	int progress = 0;
	std::string output;
	SubprocessManager process(
		[&](int value) { progress = value; },
		[&](const std::string& text) { output += text; });
	const std::string script = R"PY(
import os, sys, pathlib, numpy, h5py, CSXCAD, openEMS
if sys.platform == 'win32':
    import ctypes, subprocess
    kernel32 = ctypes.windll.kernel32
    kernel32.GetCurrentProcess.restype = ctypes.c_void_p
    kernel32.GetPriorityClass.argtypes = [ctypes.c_void_p]
    priority = kernel32.GetPriorityClass(kernel32.GetCurrentProcess())
    assert priority == subprocess.ABOVE_NORMAL_PRIORITY_CLASS, hex(priority)
runtime = pathlib.Path(os.environ["OPENEMS_INSTALL_PATH"]) / "runtime"
for module in (numpy, h5py, CSXCAD, openEMS):
    assert pathlib.Path(module.__file__).is_relative_to(runtime)
print("Energy: 0.01 (-20 dB)")
print("stderr captured", file=sys.stderr)
fdtd = openEMS.openEMS(NrTS=100)
fdtd.SetGaussExcite(1e9, 5e8)
fdtd.SetBoundaryCond(['PEC'] * 6)
csx = CSXCAD.ContinuousStructure()
fdtd.SetCSX(csx)
grid = csx.GetGrid()
grid.SetDeltaUnit(0.001)
for axis in 'xyz':
    grid.AddLine(axis, numpy.arange(-10, 11, dtype=float))
port = fdtd.AddLumpedPort(1, 50, [0,0,-1], [0,0,1], 'z', 1)
assert len(csx.GetPropertiesByName('port_excite_1')) == 1
output = pathlib.Path.cwd().resolve() / 'run'
fdtd.Run(str(output), cleanup=False, verbose=0)
port.CalcPort(str(output), numpy.array([1e9]))
assert numpy.isfinite(port.uf_inc).all()
for name in ('port_ut_1', 'port_it_1'):
    samples = numpy.loadtxt(output / name, comments='%')
    assert samples.size and numpy.isfinite(samples).all()
)PY";
	try
	{
		process.execute(solverDir, workDir.path().toStdString(), script, 1.e-4);
	}
	catch (const std::exception& error)
	{
		FAIL() << error.what() << "\n" << process.getLogText();
	}
	EXPECT_GE(progress, 50);
	EXPECT_EQ(output, process.getLogText());
	EXPECT_NE(output.find("Energy: 0.01"), std::string::npos);
	EXPECT_NE(output.find("openEMS 64bit -- version"), std::string::npos);
	EXPECT_EQ(output.find("Used external libraries:"), std::string::npos);
	EXPECT_EQ(output.find("compiled against:"), std::string::npos);
	EXPECT_NE(output.find("Create FDTD operator"), std::string::npos);
	EXPECT_NE(output.find("FDTD simulation size:"), std::string::npos);
	EXPECT_NE(output.find("Time for 100 iterations:"), std::string::npos);
	EXPECT_NE(output.find(" MCells/s)"), std::string::npos) << output;
	EXPECT_NE(output.find("Running FDTD engine..."), std::string::npos);
	EXPECT_EQ(output.find("grab a cup of coffee"), std::string::npos);
	EXPECT_NE(process.getLogText().find("stderr captured"), std::string::npos);

	output.clear();
	process.execute(solverDir, workDir.path().toStdString(), R"PY(
import sys, time
for part in ['openEMS - dump simulation stat', "istics to 'openEMS_run_stats.txt' and 'openEMS_stats.txt'\r\n",
             'Energy estimate excludes Cart', 'esian PML cells.\r\nEnergy estimate excludes Cartesian PML cells.\n',
             '\tUsed external lib', 'raries:\r\n\t\tCSX', 'CAD\nRunning FDTD eng',
             'ine... this may take a while... grab a cup of coffee?!?\nReadHDF5: Rea',
             'ding "C:/Temp/OPENEMS_WORK8/meshfill.h5"\r\nReadHDF5: Error opening file\nWarning: keep\n',
             'Time for 5922 iterations with 1107600.00 ce', 'lls : 33.25 sec\n',
             'Spe', 'ed: 197.25 MCells/s \n\t\tkeep\nTime for 10 iterations: 0.1 sec\n']:
    sys.stdout.buffer.write(part.encode())
    sys.stdout.flush()
    time.sleep(.05)
)PY", 1.e-4);
	EXPECT_EQ(output, "Running FDTD engine...\nReadHDF5: Error opening file\nWarning: keep\n"
		"Time for 5922 iterations: 33.25 sec (197.25 MCells/s)\n\t\tkeep\nTime for 10 iterations: 0.1 sec\n");
	EXPECT_EQ(output, process.getLogText());

	output.clear();
	EXPECT_THROW(process.execute(solverDir, workDir.path().toStdString(), "raise ValueError('test error')", 1.e-4), std::runtime_error);
	EXPECT_EQ(output, process.getLogText());
	EXPECT_NE(process.getLogText().find("ValueError: test error"), std::string::npos);
	const auto cleanup = SubprocessManager::removeWorkingDirectory(workDir.path().toStdString());
	EXPECT_FALSE(cleanup) << cleanup.message();
	EXPECT_FALSE(QDir(workDir.path()).exists());
}
