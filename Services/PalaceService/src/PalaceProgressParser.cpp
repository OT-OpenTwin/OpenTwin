// @otlicense
// File: PalaceProgressParser.cpp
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
#include "PalaceProgressParser.h"

#include <algorithm>
#include <regex>

namespace {

std::string trimWhitespace(std::string s) {
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ' || s.back() == '\t')) {
        s.pop_back();
    }
    std::size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t')) {
        ++start;
    }
    return s.substr(start);
}

} // namespace

PalaceProgressParser::PalaceProgressParser(std::function<void(const PalaceProgressUpdate&)> onUpdate)
    : m_onUpdate(std::move(onUpdate)) {}

void PalaceProgressParser::feedChunk(const std::string& chunk) {
    for (char ch : chunk) {
        if (ch == '\n' || ch == '\r') {
            if (!m_lineBuffer.empty()) {
                processLine(m_lineBuffer);
                m_lineBuffer.clear();
            }
        } else {
            m_lineBuffer.push_back(ch);
        }
    }
}

void PalaceProgressParser::flush() {
    if (!m_lineBuffer.empty()) {
        processLine(m_lineBuffer);
        m_lineBuffer.clear();
    }
}

void PalaceProgressParser::emitIfChanged(int newPercent, int step, int total, const std::string& message) {
    const int clamped = std::clamp(newPercent, m_latest.percent, 100);
    if (clamped != m_latest.percent || message != m_latest.stageMessage || step != m_latest.currentStep) {
        m_latest.percent = clamped;
        m_latest.currentStep = step;
        m_latest.totalSteps = total;
        m_latest.stageMessage = message;
        if (m_onUpdate) {
            m_onUpdate(m_latest);
        }
    }
}

void PalaceProgressParser::processLine(const std::string& rawLine) {
    const std::string line = trimWhitespace(rawLine);
    if (line.empty()) {
        return;
    }

    // 1. Schritt-Muster aus Driven / Electrostatic / Transient: "It 3/7, excitation 1: ..."
    static const std::regex kIterRegex(R"(^It\s+(\d+)\s*/\s*(\d+)\b)");
    std::smatch match;
    if (std::regex_search(line, match, kIterRegex)) {
        const int cur = std::stoi(match[1].str());
        const int tot = std::stoi(match[2].str());
        if (tot > 0) {
            const int pct = 25 + static_cast<int>((65.0 * static_cast<double>(cur)) / static_cast<double>(tot));
            emitIfChanged(pct, cur, tot, line);
            return;
        }
    }

    // 2. Real-World Palace-Meilensteine (Eigenmode, Driven, Electrostatic, Transient)
    if (line.find("Characteristic length") != std::string::npos ||
        line.find("Reading mesh") != std::string::npos) {
        emitIfChanged(5, m_latest.currentStep, m_latest.totalSteps, "Mesh and length scales loaded");
    } else if (line.find("Finished partitioning mesh") != std::string::npos) {
        emitIfChanged(10, m_latest.currentStep, m_latest.totalSteps, line);
    } else if (line.find("Computing electrostatic") != std::string::npos ||
               line.find("Computing magnetostatic") != std::string::npos ||
               (line.find("Computing ") != std::string::npos &&
                (line.find("frequency response") != std::string::npos || line.find("transient response") != std::string::npos))) {
        emitIfChanged(14, m_latest.currentStep, m_latest.totalSteps, line);
    } else if (line.find("Assembling system matrices") != std::string::npos ||
               line.find("Constructing finite element") != std::string::npos) {
        emitIfChanged(18, m_latest.currentStep, m_latest.totalSteps, "Assembling system matrices...");
    } else if (line.find("Assembling multigrid") != std::string::npos ||
               line.find("Configuring ARPACK") != std::string::npos ||
               line.find("Configuring SLEPc") != std::string::npos) {
        emitIfChanged(22, m_latest.currentStep, m_latest.totalSteps, line);
    } else if (line.find("solver converged in") != std::string::npos) {
        // Nudge progress slightly without overtaking the next It i/N step
        const int nextStepMax = (m_latest.totalSteps > 1)
            ? std::max(25, std::min(89, 25 + static_cast<int>((65.0 * (m_latest.currentStep + 1)) / m_latest.totalSteps) - 1))
            : 72;
        const int nextPct = (m_latest.percent < nextStepMax) ? std::max(25, std::min(nextStepMax, m_latest.percent + 2)) : m_latest.percent;
        emitIfChanged(nextPct, m_latest.currentStep, m_latest.totalSteps, line);
    } else if (line.find("Found ") != std::string::npos && line.find("converged eigenvalue") != std::string::npos) {
        emitIfChanged(78, m_latest.currentStep, m_latest.totalSteps, line);
    } else if (line.find("Wrote fields to disk") != std::string::npos) {
        const bool isFinalStep = (m_latest.totalSteps <= 1 || m_latest.currentStep >= m_latest.totalSteps);
        const int nextPct = isFinalStep ? 88 : m_latest.percent;
        emitIfChanged(nextPct, m_latest.currentStep, m_latest.totalSteps, line);
    } else if (line.find("Computing solution error estimates") != std::string::npos) {
        emitIfChanged(92, m_latest.currentStep, m_latest.totalSteps, line);
    } else if (line.find("Elapsed Time Report") != std::string::npos ||
               line.find("Cumulative timing statistics") != std::string::npos) {
        emitIfChanged(99, m_latest.currentStep, m_latest.totalSteps, "Solver finished");
    }
}
