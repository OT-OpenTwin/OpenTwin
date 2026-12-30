// @otlicense
// File: PalaceProgressParser.h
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

#include <functional>
#include <string>

/**
 * @brief Status-Schnappschuss aus dem Live-Konsolenstream von AWS Palace.
 */
struct PalaceProgressUpdate {
    int percent = 0;            ///< Fortschritt in [0, 100]
    int currentStep = 0;        ///< z. B. Frequenz- oder Terminal-Index i bei "It i/N"
    int totalSteps = 0;         ///< Gesamtzahl Schritte N bei "It i/N"
    std::string stageMessage;   ///< Aktuelle Phase / Kurzbeschreibung für UI oder CLI
};

/**
 * @brief Parst zeilenweise/blockweise StdOut-Chunks von Palace in Echtzeit und ermittelt
 *        Fortschritts-Updates (`percent`, Schrittzähler, Statusmeldung).
 *
 * Sicher gegen zerstückelte Pipe-Chunks (puffert unvollständige Zeilen bis `\n` oder `\r`).
 */
class PalaceProgressParser {
public:
    explicit PalaceProgressParser(std::function<void(const PalaceProgressUpdate&)> onUpdate = nullptr);

    /**
     * @brief Verarbeitet einen neu eingetroffenen StdOut-Chunk aus `WslProcessRunner`.
     */
    void feedChunk(const std::string& chunk);

    /**
     * @brief Verarbeitet am Prozessende ggf. noch eine letzte nicht mit `\n` abgeschlossene Zeile.
     */
    void flush();

    const PalaceProgressUpdate& latest() const noexcept { return m_latest; }

private:
    void processLine(const std::string& line);
    void emitIfChanged(int newPercent, int step, int total, const std::string& message);

    std::string m_lineBuffer;
    PalaceProgressUpdate m_latest;
    std::function<void(const PalaceProgressUpdate&)> m_onUpdate;
};
