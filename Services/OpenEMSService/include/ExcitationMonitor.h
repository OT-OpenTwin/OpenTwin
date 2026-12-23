// @otlicense
// File: ExcitationMonitor.h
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

#pragma once

#include <QDir>
#include <QFile>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <string>

// One instance per Python process. Each excitation gets a separate run_N folder.
class ExcitationMonitor
{
public:
	ExcitationMonitor(const QDir& workDir, double threshold)
		: m_workDir(workDir), m_thresholdDb(10. * std::log10(threshold)) {}

	bool active() const { return !m_abortPath.isEmpty(); }
	const std::string& error() const { return m_error; }

	// The same native stop file is used for energy and user stops.
	void requestUserStop()
	{
		m_userStop = true;
		if (active() && !m_requested) requestStop();
	}

	void processLine(std::string& line)
	{
		if (line.starts_with("OT_KAISER ") || line.starts_with("OT_GAUSS "))
		{
			const bool kaiser = line.starts_with("OT_KAISER ");
			std::istringstream input(line.substr(kaiser ? 10 : 9));
			unsigned int index = 0;
			m_duration = 0.;
			if (!(input >> index) || !index || (kaiser && (!(input >> m_duration >> m_limit) || !(m_duration > 0.))))
			{
				m_error = "Invalid excitation monitor parameters.";
				return;
			}
			m_abortPath = m_workDir.filePath(QString("run_%1/ABORT").arg(index));
			m_requested = false;
			m_steps = 0;
			if (m_userStop) requestStop();
			line.clear();
		}
		else if (!active()) return;
		else if (m_duration > 0. && line.starts_with("FDTD timestep is:"))
		{
			double dt = 0.;
			std::istringstream input(line.substr(17));
			if (!(input >> dt) || !(dt > 0.))
			{
				m_error = "Invalid FDTD timestep.";
				requestStop();
				return;
			}
			m_steps = std::ceil(m_duration / dt);
			std::ostringstream report;
			const double remaining = m_steps < m_limit ? m_limit - m_steps : 0.;
			report << std::fixed << "Excitation signal length: " << std::setprecision(0) << m_steps
				<< " timesteps (" << std::setprecision(2) << m_duration * 1.e9 << " ns)\n"
				<< "Max. number of timesteps: " << m_limit << " (" << m_limit * dt * 1.e9 << " ns)\n"
				<< "Available decay time: " << std::setprecision(0) << remaining
				<< " timesteps (" << std::setprecision(2) << remaining * dt * 1.e9 << " ns)\n";
			if (m_steps >= m_limit)
			{
				m_error = "Excitation requires at least the maximum number of timesteps. Increase Max. timesteps or Fmin.";
				requestStop();
			}
			else if (m_steps >= 0.25 * m_limit)
				report << "WARNING: The remaining timesteps may be insufficient for the fields to decay.\n";
			line += report.str();
			// Native diagnostics print dt with only six significant digits.
			m_steps = std::ceil(m_duration / (dt * (1. - 5.e-6)));
		}
		// For custom pulses openEMS reports the full buffer, including the zero tail.
		else if (m_steps > 0. && (line.starts_with("Excitation signal length is:") || line.starts_with("Max. number of timesteps:")))
			line.clear();
		else if (line.starts_with("[@") && !m_requested && m_steps > 0.)
		{
			const auto step = line.find("Timestep:");
			const auto db = line.find("(-", line.find("Energy:"));
			if (step == std::string::npos || db == std::string::npos) return;
			double count = 0., attenuation = 0.;
			if ((std::istringstream(line.substr(step + 9)) >> count) &&
				(std::istringstream(line.substr(db + 2)) >> attenuation) &&
				count >= m_steps && -attenuation <= m_thresholdDb)
				requestStop();
		}
		else if (m_requested && line.starts_with("openEMS::CheckAbortCond(): Found file \"ABORT\""))
		{
			if (m_userStop) line.clear();
			else line = m_error.empty() ? "Energy stop criterion reached after excitation.\n" : "ERROR: " + m_error + "\n";
		}
		// openEMS also reports a timestep limit when stopped by the user.
		else if (m_userStop && m_requested &&
			(line.starts_with("RunFDTD: Warning: Max. number of timesteps was reached before the end-criteria") ||
			 line.starts_with("\tYou may want to choose a higher number of max. timesteps")))
			line.clear();
		else if (line.starts_with("Time for ") && line.find(" iterations") != std::string::npos) m_abortPath.clear();
	}

private:
	void requestStop()
	{
		if (m_requested) return;
		QFile abortFile(m_abortPath);
		if (abortFile.open(QIODevice::WriteOnly | QIODevice::NewOnly)) m_requested = true;
		else m_error = "Cannot request controlled openEMS stop: " + abortFile.errorString().toStdString();
	}

	QDir m_workDir;
	QString m_abortPath;
	std::string m_error;
	double m_thresholdDb;
	double m_duration = 0.;
	double m_steps = 0.;
	unsigned int m_limit = 0;
	bool m_requested = false;
	bool m_userStop = false;
};
