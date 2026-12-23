// @otlicense
// File: SubprocessManager.cpp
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

#include "SubprocessManager.h"
#include "ExcitationMonitor.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif
#include <cmath>
#include <chrono>
#include <filesystem>
#include <thread>
#include <stdexcept>

std::error_code SubprocessManager::removeWorkingDirectory(const std::string& directory)
{
	// A file can still be locked briefly after the solver exits. Retry only
	// transient failures on the solver thread, with no delay on success.
	std::error_code error;
	for (int delay : { 0, 25, 50, 100, 200, 400, 800 })
	{
		if (delay) std::this_thread::sleep_for(std::chrono::milliseconds(delay));
		std::filesystem::remove_all(directory, error);
		if (!error) break;
#ifdef Q_OS_WIN
		if (error.category() == std::system_category() &&
			(error.value() == ERROR_SHARING_VIOLATION || error.value() == ERROR_LOCK_VIOLATION ||
			 error.value() == ERROR_ACCESS_DENIED || error.value() == ERROR_DIR_NOT_EMPTY))
			continue;
#endif
		if (error != std::errc::device_or_resource_busy && error != std::errc::directory_not_empty &&
			error != std::errc::permission_denied) break;
	}
	return error;
}

bool SubprocessManager::execute(const std::string& _solverDir, const std::string& _workDir, const std::string& _script, double _energyStopLevel,
	const std::function<bool()>& _abortRequested)
{
	const QString solverDir = QString::fromStdString(_solverDir);
	const QString workDir = QString::fromStdString(_workDir);
	const QString python = QDir(solverDir).filePath("runtime/python.exe");
	QFile script(QDir(workDir).filePath("input.py"));
	const QByteArray data = QByteArray::fromStdString(_script);
	if (!script.open(QIODevice::WriteOnly) || script.write(data) != data.size() || !script.flush())
	{
		throw std::runtime_error("Cannot write " + script.fileName().toStdString() + ": " + script.errorString().toStdString());
	}
	script.close();

	QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
	environment.remove("PYTHONHOME");
	environment.remove("PYTHONPATH");
	environment.insert("OPENEMS_INSTALL_PATH", solverDir);
	environment.insert("CSXCAD_INSTALL_PATH", solverDir);
	environment.insert("PATH", solverDir + ";" + environment.value("PATH"));

	QProcess process;
#ifdef Q_OS_WIN
	// Match the priority used by the former PythonExecution subprocess.
	process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) {
		args->flags |= ABOVE_NORMAL_PRIORITY_CLASS;
	});
#endif
	process.setProcessEnvironment(environment);
	process.setWorkingDirectory(workDir);
	process.setProcessChannelMode(QProcess::MergedChannels);
	m_logText.clear();
	m_progressParser.clear();
	m_progressParser.setStopCondition(10.0 * std::log10(_energyStopLevel));

	// Buffer possible banner, mesh and engine messages across chunks without
	// delaying partial progress output.
	bool inLibraries = false;
	bool meshFillReported = false;
	bool lineStart = true;
	std::string pending;
	std::string timing;
	ExcitationMonitor monitor(QDir(workDir), _energyStopLevel);
	auto readOutput = [&]() {
		const auto chunk = process.readAllStandardOutput().toStdString();
		std::string text;
		for (char ch : chunk)
		{
			if (lineStart && ch != '\t') inLibraries = false;
			if (lineStart && !timing.empty() && ch != 'S')
			{
				text += timing;
				timing.clear();
			}
			if (!pending.empty() || (lineStart && (ch == '\t' || ch == 'R' || ch == 'T' || ch == 'O' ||
				ch == 'o' || ch == 'E' || (monitor.active() && (ch == 'F' || ch == 'M' || ch == '[')) ||
				!timing.empty() || (!meshFillReported && ch == 'C') || (meshFillReported && ch == 'F'))))
			{
				pending += ch;
				if (ch == '\n')
				{
					monitor.processLine(pending);
					if (!timing.empty())
					{
						const auto end = pending.find_last_not_of(" \t\r\n");
						if (pending.starts_with("Speed: ") && pending.substr(0, end + 1).ends_with("MCells/s"))
						{
							timing.resize(timing.find_last_not_of(" \t\r\n") + 1);
							pending = timing + " (" + pending.substr(7, end + 1 - 7) + ")" +
								(pending.ends_with("\r\n") ? "\r\n" : "\n");
						}
						else text += timing;
						timing.clear();
					}
					if (pending.starts_with("Time for "))
					{
						const auto with = pending.find(" with ");
						const auto colon = pending.find(':', with);
						if (colon != std::string::npos && pending.find(" cells", with) < colon)
							pending.erase(with, colon - with);
					}
					if (pending == "Cartesian MeshFill:\n" || pending == "Cartesian MeshFill:\r\n")
						meshFillReported = true;
					if (pending.starts_with("Time for ") && pending.find(" iterations:") != std::string::npos)
						timing = pending;
					else if (pending == "\tUsed external libraries:\n" || pending == "\tUsed external libraries:\r\n")
						inLibraries = true;
					else if (pending.rfind("Running FDTD engine... this may take a while... grab a cup of coffee", 0) == 0)
						text += pending.ends_with("\r\n") ? "Running FDTD engine...\r\n" : "Running FDTD engine...\n";
					else if (!(meshFillReported && pending.starts_with("FDTD simulation size:")) &&
						!pending.starts_with("openEMS - dump simulation statistics to '") &&
						pending != "Energy estimate excludes Cartesian PML cells.\n" &&
						pending != "Energy estimate excludes Cartesian PML cells.\r\n" &&
						!pending.starts_with("ReadHDF5: Reading ") && (!inLibraries || !pending.starts_with("\t\t")))
						text += pending;
					pending.clear();
				}
			}
			else text += ch;
			lineStart = ch == '\n';
		}
		if (process.state() == QProcess::NotRunning)
		{
			text += timing;
			timing.clear();
			text += pending;
			pending.clear();
		}
		if (text.empty()) return;
		m_logText += text;
		m_output(text);
		m_progressParser.append(text);
		int progress = 0;
		if (m_progressParser.getCurrentProgress(progress))
		{
			m_progress(progress);
		}
	};
	QObject::connect(&process, &QProcess::readyReadStandardOutput, readOutput);
	if (_abortRequested && _abortRequested()) return false;
	process.start(python, { "-B", "-u", script.fileName() });
	if (!process.waitForStarted())
	{
		throw std::runtime_error("Cannot start " + python.toStdString() + ": " + process.errorString().toStdString());
	}
	process.closeWriteChannel();
	// Only the solver thread may access QProcess. Poll even when the solver is silent.
	bool aborted = false;
	while (process.state() != QProcess::NotRunning)
	{
		if (!aborted && _abortRequested && _abortRequested())
		{
			aborted = true;
			// Stop the active FDTD engine and prevent subsequent excitations.
			QFile marker(QDir(workDir).filePath("ABORT"));
			if (!marker.open(QIODevice::WriteOnly))
			{
				throw std::runtime_error("Cannot create abort file: " + marker.errorString().toStdString());
			}
			marker.close();
			monitor.requestUserStop();
		}
		if (!process.waitForFinished(_abortRequested ? 100 : -1) && process.error() != QProcess::Timedout)
		{
			throw std::runtime_error(process.errorString().toStdString());
		}
	}
	readOutput();
	if (!monitor.error().empty()) throw std::runtime_error(monitor.error());
	if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
	{
		throw std::runtime_error("Python exit code " + std::to_string(process.exitCode()));
	}
	return true;
}
