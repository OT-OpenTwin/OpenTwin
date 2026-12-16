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

#include <QDir>
#include <QFile>
#include <QProcess>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif
#include <cmath>
#include <stdexcept>

void SubprocessManager::execute(const std::string& _solverDir, const std::string& _workDir, const std::string& _script, double _energyStopLevel)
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

	// Drain both streams while waiting, including partial progress lines.
	auto readOutput = [&]() {
		const std::string text = process.readAllStandardOutput().toStdString();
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
	process.start(python, { "-B", "-u", script.fileName() });
	if (!process.waitForStarted())
	{
		throw std::runtime_error("Cannot start " + python.toStdString() + ": " + process.errorString().toStdString());
	}
	process.closeWriteChannel();
	if (process.state() != QProcess::NotRunning && !process.waitForFinished(-1))
	{
		throw std::runtime_error(process.errorString().toStdString());
	}
	readOutput();
	if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
	{
		throw std::runtime_error("Python exit code " + std::to_string(process.exitCode()));
	}
}
