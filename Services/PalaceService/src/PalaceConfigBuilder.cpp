// @otlicense
// File: PalaceConfigBuilder.cpp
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
#include "PalaceConfigBuilder.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace {

// ---------------------------------------------------------------------------
// Kompakte JSON-Serializer-Helfer
// ---------------------------------------------------------------------------

std::string escapeJsonString(const std::string& input) {
    std::string out;
    out.reserve(input.size() + 4);
    for (unsigned char ch : input) {
        switch (ch) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b";  break;
            case '\f': out += "\\f";  break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (ch < 0x20) {
                    std::ostringstream esc;
                    esc << "\\u" << std::hex << std::setw(4) << std::setfill('0') << static_cast<int>(ch);
                    out += esc.str();
                } else {
                    out.push_back(static_cast<char>(ch));
                }
                break;
        }
    }
    return out;
}

std::string formatDouble(double val) {
    std::ostringstream oss;
    oss << std::setprecision(12) << val;
    std::string s = oss.str();
    // Palace-Schema toleriert ints/floats; ".0" stellt konsistente Gleitkomma-Darstellung sicher
    if (s.find('.') == std::string::npos && s.find('e') == std::string::npos && s.find('E') == std::string::npos) {
        s += ".0";
    }
    return s;
}

void writeIntArray(std::ostringstream& oss, const std::vector<int>& values) {
    oss << "[";
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i > 0) {
            oss << ", ";
        }
        oss << values[i];
    }
    oss << "]";
}

std::string indentStr(int level) {
    return std::string(static_cast<std::size_t>(level) * 2ULL, ' ');
}

// ---------------------------------------------------------------------------
// Minimaler JSON/JSONC-AST für sicheres Patchen bestehender Config-Dateien
// ---------------------------------------------------------------------------

enum class JsonType {
    Null,
    Bool,
    Number,
    String,
    Array,
    Object
};

struct JsonValue {
    JsonType type = JsonType::Null;
    bool boolVal = false;
    std::string rawNumber; // Erhält Original-Darstellung (1.0e-9, 2, ...) verlustfrei
    std::string strVal;
    std::vector<JsonValue> arrVal;
    // Vector statt map erhält die ursprüngliche Reihenfolge der Keys in der Datei!
    std::vector<std::pair<std::string, JsonValue>> objVal;

    JsonValue* findKey(const std::string& key) {
        if (type != JsonType::Object) {
            return nullptr;
        }
        for (auto& kv : objVal) {
            if (kv.first == key) {
                return &kv.second;
            }
        }
        return nullptr;
    }

    JsonValue& ensureObjectKey(const std::string& key) {
        if (type != JsonType::Object) {
            type = JsonType::Object;
            objVal.clear();
        }
        if (auto* existing = findKey(key)) {
            return *existing;
        }
        objVal.emplace_back(key, JsonValue{});
        return objVal.back().second;
    }

    static JsonValue makeString(std::string s) {
        JsonValue v;
        v.type = JsonType::String;
        v.strVal = std::move(s);
        return v;
    }

    static JsonValue makeBool(bool b) {
        JsonValue v;
        v.type = JsonType::Bool;
        v.boolVal = b;
        return v;
    }

    static JsonValue makeInt(int n) {
        JsonValue v;
        v.type = JsonType::Number;
        v.rawNumber = std::to_string(n);
        return v;
    }
};

class JsonCParser {
public:
    explicit JsonCParser(const std::string& src) : m_src(src) {}

    JsonValue parseRoot() {
        skipWsAndComments();
        JsonValue root = parseValue();
        skipWsAndComments();
        if (m_pos != m_src.size()) {
            throw std::runtime_error("Unexpected trailing characters after JSON root object.");
        }
        return root;
    }

private:
    void skipWsAndComments() {
        while (m_pos < m_src.size()) {
            char c = m_src[m_pos];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++m_pos;
                continue;
            }
            if (c == '/' && m_pos + 1 < m_src.size()) {
                if (m_src[m_pos + 1] == '/') {
                    m_pos += 2;
                    while (m_pos < m_src.size() && m_src[m_pos] != '\n') {
                        ++m_pos;
                    }
                    continue;
                }
                if (m_src[m_pos + 1] == '*') {
                    m_pos += 2;
                    while (m_pos + 1 < m_src.size() && !(m_src[m_pos] == '*' && m_src[m_pos + 1] == '/')) {
                        ++m_pos;
                    }
                    m_pos = (m_pos + 1 < m_src.size()) ? (m_pos + 2) : m_src.size();
                    continue;
                }
            }
            break;
        }
    }

    char peek() const {
        if (m_pos >= m_src.size()) {
            throw std::runtime_error("Unexpected end of input while parsing JSON.");
        }
        return m_src[m_pos];
    }

    JsonValue parseValue() {
        skipWsAndComments();
        const char c = peek();
        if (c == '{') return parseObject();
        if (c == '[') return parseArray();
        if (c == '"') return JsonValue::makeString(parseString());
        if (c == 't' || c == 'f') return parseBool();
        if (c == 'n') return parseNull();
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) return parseNumber();
        throw std::runtime_error(std::string("Invalid JSON token at character '") + c + "'.");
    }

    JsonValue parseObject() {
        ++m_pos; // '{'
        JsonValue obj;
        obj.type = JsonType::Object;
        skipWsAndComments();
        if (peek() == '}') {
            ++m_pos;
            return obj;
        }
        while (true) {
            skipWsAndComments();
            if (peek() == '}') { // Erlaubt trailing comma vor '}'
                ++m_pos;
                break;
            }
            if (peek() != '"') {
                throw std::runtime_error("Expected JSON object key as string.");
            }
            std::string key = parseString();
            skipWsAndComments();
            if (peek() != ':') {
                throw std::runtime_error("Expected ':' after object key '" + key + "'.");
            }
            ++m_pos;
            JsonValue val = parseValue();
            obj.objVal.emplace_back(std::move(key), std::move(val));
            skipWsAndComments();
            const char sep = peek();
            if (sep == ',') {
                ++m_pos;
                continue;
            }
            if (sep == '}') {
                ++m_pos;
                break;
            }
            throw std::runtime_error("Expected ',' or '}' inside JSON object.");
        }
        return obj;
    }

    JsonValue parseArray() {
        ++m_pos; // '['
        JsonValue arr;
        arr.type = JsonType::Array;
        skipWsAndComments();
        if (peek() == ']') {
            ++m_pos;
            return arr;
        }
        while (true) {
            skipWsAndComments();
            if (peek() == ']') { // Erlaubt trailing comma vor ']'
                ++m_pos;
                break;
            }
            arr.arrVal.push_back(parseValue());
            skipWsAndComments();
            const char sep = peek();
            if (sep == ',') {
                ++m_pos;
                continue;
            }
            if (sep == ']') {
                ++m_pos;
                break;
            }
            throw std::runtime_error("Expected ',' or ']' inside JSON array.");
        }
        return arr;
    }

    std::string parseString() {
        ++m_pos; // '"'
        std::string out;
        while (m_pos < m_src.size()) {
            const char c = m_src[m_pos++];
            if (c == '"') {
                return out;
            }
            if (c == '\\') {
                if (m_pos >= m_src.size()) {
                    throw std::runtime_error("Incomplete escape sequence in JSON string.");
                }
                const char esc = m_src[m_pos++];
                switch (esc) {
                    case '"':  out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/':  out.push_back('/'); break;
                    case 'b':  out.push_back('\b'); break;
                    case 'f':  out.push_back('\f'); break;
                    case 'n':  out.push_back('\n'); break;
                    case 'r':  out.push_back('\r'); break;
                    case 't':  out.push_back('\t'); break;
                    default:   out.push_back(esc); break;
                }
            } else {
                out.push_back(c);
            }
        }
        throw std::runtime_error("Unterminated JSON string literal.");
    }

    JsonValue parseBool() {
        if (m_src.compare(m_pos, 4, "true") == 0) {
            m_pos += 4;
            return JsonValue::makeBool(true);
        }
        if (m_src.compare(m_pos, 5, "false") == 0) {
            m_pos += 5;
            return JsonValue::makeBool(false);
        }
        throw std::runtime_error("Invalid JSON boolean literal.");
    }

    JsonValue parseNull() {
        if (m_src.compare(m_pos, 4, "null") == 0) {
            m_pos += 4;
            return JsonValue{};
        }
        throw std::runtime_error("Invalid JSON null literal.");
    }

    JsonValue parseNumber() {
        const std::size_t start = m_pos;
        if (m_src[m_pos] == '-') ++m_pos;
        while (m_pos < m_src.size()) {
            const char c = m_src[m_pos];
            if (std::isdigit(static_cast<unsigned char>(c)) || c == '.' || c == 'e' || c == 'E' || c == '+' || c == '-') {
                ++m_pos;
            } else {
                break;
            }
        }
        JsonValue v;
        v.type = JsonType::Number;
        v.rawNumber = m_src.substr(start, m_pos - start);
        return v;
    }

    const std::string& m_src;
    std::size_t m_pos = 0;
};

void serializeJsonAst(std::ostringstream& oss, const JsonValue& v, int indent) {
    switch (v.type) {
        case JsonType::Null:
            oss << "null";
            break;
        case JsonType::Bool:
            oss << (v.boolVal ? "true" : "false");
            break;
        case JsonType::Number:
            oss << v.rawNumber;
            break;
        case JsonType::String:
            oss << "\"" << escapeJsonString(v.strVal) << "\"";
            break;
        case JsonType::Array: {
            if (v.arrVal.empty()) {
                oss << "[]";
                break;
            }
            const bool primitiveOnly = std::all_of(v.arrVal.begin(), v.arrVal.end(), [](const JsonValue& elem) {
                return elem.type != JsonType::Object && elem.type != JsonType::Array;
            });
            if (primitiveOnly) {
                oss << "[";
                for (std::size_t i = 0; i < v.arrVal.size(); ++i) {
                    if (i > 0) oss << ", ";
                    serializeJsonAst(oss, v.arrVal[i], indent);
                }
                oss << "]";
            } else {
                oss << "[\n";
                for (std::size_t i = 0; i < v.arrVal.size(); ++i) {
                    oss << indentStr(indent + 1);
                    serializeJsonAst(oss, v.arrVal[i], indent + 1);
                    if (i + 1 < v.arrVal.size()) oss << ",";
                    oss << "\n";
                }
                oss << indentStr(indent) << "]";
            }
            break;
        }
        case JsonType::Object: {
            if (v.objVal.empty()) {
                oss << "{}";
                break;
            }
            oss << "{\n";
            for (std::size_t i = 0; i < v.objVal.size(); ++i) {
                oss << indentStr(indent + 1) << "\"" << escapeJsonString(v.objVal[i].first) << "\": ";
                serializeJsonAst(oss, v.objVal[i].second, indent + 1);
                if (i + 1 < v.objVal.size()) oss << ",";
                oss << "\n";
            }
            oss << indentStr(indent) << "}";
            break;
        }
    }
}

} // namespace

std::string PalaceConfigBuilder::problemTypeToString(PalaceProblemType type) {
    switch (type) {
        case PalaceProblemType::Eigenmode:     return "Eigenmode";
        case PalaceProblemType::Driven:        return "Driven";
        case PalaceProblemType::Electrostatic: return "Electrostatic";
    }
    throw std::invalid_argument("Unknown PalaceProblemType.");
}

PalaceProblemType PalaceConfigBuilder::problemTypeFromString(const std::string& text) {
    std::string lower = text;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    if (lower == "eigenmode") return PalaceProblemType::Eigenmode;
    if (lower == "driven") return PalaceProblemType::Driven;
    if (lower == "electrostatic" || lower == "electrostatics") return PalaceProblemType::Electrostatic;
    throw std::invalid_argument("Unknown Palace problem type: '" + text + "' (expected: eigenmode, driven, electrostatic).");
}

void PalaceConfigBuilder::validate(const PalaceConfig& config) {
    if (config.meshFile.empty()) {
        throw std::invalid_argument("PalaceConfig: Model.Mesh must not be empty.");
    }
    if (config.l0Meters <= 0.0) {
        throw std::invalid_argument("PalaceConfig: Model.L0 must be strictly positive.");
    }
    if (config.materials.empty()) {
        throw std::invalid_argument("PalaceConfig: At least one material in Domains.Materials is required.");
    }
    for (std::size_t i = 0; i < config.materials.size(); ++i) {
        if (config.materials[i].attributes.empty()) {
            throw std::invalid_argument("PalaceConfig: Material #" + std::to_string(i + 1) + " has no volume attributes.");
        }
    }
    if (config.order < 1 || config.order > 4) {
        throw std::invalid_argument("PalaceConfig: Solver.Order must be between 1 and 4.");
    }
    if (config.device != "CPU" && config.device != "GPU") {
        throw std::invalid_argument("PalaceConfig: Solver.Device must be 'CPU' or 'GPU'.");
    }
    if (config.problemType == PalaceProblemType::Driven) {
        if (config.driven.maxFreqGHz < config.driven.minFreqGHz || config.driven.freqStepGHz <= 0.0) {
            throw std::invalid_argument("PalaceConfig: Invalid Driven frequency sweep interval.");
        }
    }
    if (config.problemType == PalaceProblemType::Eigenmode && config.eigenmode.numModes < 1) {
        throw std::invalid_argument("PalaceConfig: Eigenmode.N must be >= 1.");
    }
}

std::string PalaceConfigBuilder::buildJson(const PalaceConfig& config) {
    validate(config);

    std::ostringstream oss;
    oss << "{\n";

    // 1. Problem
    oss << "  \"Problem\": {\n"
        << "    \"Type\": \"" << problemTypeToString(config.problemType) << "\",\n"
        << "    \"Verbose\": " << config.verbose << ",\n"
        << "    \"Output\": \"" << escapeJsonString(config.outputDir) << "\",\n"
        << "    \"OutputFormats\": {\n"
        << "      \"Paraview\": " << (config.enableParaview ? "true" : "false") << ",\n"
        << "      \"GridFunction\": " << (config.enableGridFunction ? "true" : "false") << "\n"
        << "    }\n"
        << "  },\n";

    // 2. Model
    oss << "  \"Model\": {\n"
        << "    \"Mesh\": \"" << escapeJsonString(config.meshFile) << "\",\n"
        << "    \"L0\": " << formatDouble(config.l0Meters) << "\n"
        << "  },\n";

    // 3. Domains
    oss << "  \"Domains\": {\n"
        << "    \"Materials\": [\n";
    for (std::size_t i = 0; i < config.materials.size(); ++i) {
        const auto& mat = config.materials[i];
        oss << "      {\n"
            << "        \"Attributes\": ";
        writeIntArray(oss, mat.attributes);
        oss << ",\n"
            << "        \"Permittivity\": " << formatDouble(mat.permittivity);
        if (config.problemType != PalaceProblemType::Electrostatic) {
            oss << ",\n        \"Permeability\": " << formatDouble(mat.permeability);
        }
        if (mat.lossTan.has_value()) {
            oss << ",\n        \"LossTan\": " << formatDouble(*mat.lossTan);
        }
        if (mat.conductivity.has_value()) {
            oss << ",\n        \"Conductivity\": " << formatDouble(*mat.conductivity);
        }
        oss << "\n      }" << (i + 1 < config.materials.size() ? "," : "") << "\n";
    }
    oss << "    ]";
    if (!config.energyPost.empty()) {
        oss << ",\n    \"Postprocessing\": {\n"
            << "      \"Energy\": [\n";
        for (std::size_t i = 0; i < config.energyPost.size(); ++i) {
            oss << "        {\n"
                << "          \"Index\": " << config.energyPost[i].index << ",\n"
                << "          \"Attributes\": ";
            writeIntArray(oss, config.energyPost[i].attributes);
            oss << "\n        }" << (i + 1 < config.energyPost.size() ? "," : "") << "\n";
        }
        oss << "      ]\n"
            << "    }";
    }
    oss << "\n  },\n";

    // 4. Boundaries
    oss << "  \"Boundaries\": {\n";
    std::vector<std::string> boundaryBlocks;

    if (!config.pecAttributes.empty()) {
        std::ostringstream b;
        b << "    \"PEC\": {\n      \"Attributes\": ";
        writeIntArray(b, config.pecAttributes);
        b << "\n    }";
        boundaryBlocks.push_back(b.str());
    }
    if (!config.groundAttributes.empty()) {
        std::ostringstream b;
        b << "    \"Ground\": {\n      \"Attributes\": ";
        writeIntArray(b, config.groundAttributes);
        b << "\n    }";
        boundaryBlocks.push_back(b.str());
    }
    if (!config.absorbingAttributes.empty()) {
        std::ostringstream b;
        b << "    \"Absorbing\": {\n      \"Attributes\": ";
        writeIntArray(b, config.absorbingAttributes);
        b << ",\n      \"Order\": " << config.absorbingOrder << "\n    }";
        boundaryBlocks.push_back(b.str());
    }
    if (!config.lumpedPorts.empty()) {
        std::ostringstream b;
        b << "    \"LumpedPort\": [\n";
        for (std::size_t i = 0; i < config.lumpedPorts.size(); ++i) {
            const auto& port = config.lumpedPorts[i];
            b << "      {\n"
              << "        \"Index\": " << port.index << ",\n"
              << "        \"R\": " << formatDouble(port.resistanceOhm) << ",\n"
              << "        \"Excitation\": " << (port.excitation ? "true" : "false") << ",\n"
              << "        \"Elements\": [\n";
            for (std::size_t j = 0; j < port.elements.size(); ++j) {
                b << "          {\n"
                  << "            \"Attributes\": ";
                writeIntArray(b, port.elements[j].attributes);
                b << ",\n            \"Direction\": \"" << escapeJsonString(port.elements[j].direction) << "\"\n"
                  << "          }" << (j + 1 < port.elements.size() ? "," : "") << "\n";
            }
            b << "        ]\n      }" << (i + 1 < config.lumpedPorts.size() ? "," : "") << "\n";
        }
        b << "    ]";
        boundaryBlocks.push_back(b.str());
    }
    if (!config.terminals.empty()) {
        std::ostringstream b;
        b << "    \"Terminal\": [\n";
        for (std::size_t i = 0; i < config.terminals.size(); ++i) {
            b << "      {\n"
              << "        \"Index\": " << config.terminals[i].index << ",\n"
              << "        \"Attributes\": ";
            writeIntArray(b, config.terminals[i].attributes);
            b << "\n      }" << (i + 1 < config.terminals.size() ? "," : "") << "\n";
        }
        b << "    ]";
        boundaryBlocks.push_back(b.str());
    }

    for (std::size_t i = 0; i < boundaryBlocks.size(); ++i) {
        oss << boundaryBlocks[i] << (i + 1 < boundaryBlocks.size() ? "," : "") << "\n";
    }
    oss << "  },\n";

    // 5. Solver
    oss << "  \"Solver\": {\n"
        << "    \"Order\": " << config.order << ",\n"
        << "    \"Device\": \"" << escapeJsonString(config.device) << "\",\n";

    if (config.problemType == PalaceProblemType::Eigenmode) {
        oss << "    \"Eigenmode\": {\n"
            << "      \"N\": " << config.eigenmode.numModes << ",\n"
            << "      \"Tol\": " << formatDouble(config.eigenmode.tol) << ",\n"
            << "      \"Target\": " << formatDouble(config.eigenmode.targetFreqGHz) << ",\n"
            << "      \"Save\": " << config.eigenmode.saveModes << "\n"
            << "    },\n";
    } else if (config.problemType == PalaceProblemType::Driven) {
        oss << "    \"Driven\": {\n"
            << "      \"MinFreq\": " << formatDouble(config.driven.minFreqGHz) << ",\n"
            << "      \"MaxFreq\": " << formatDouble(config.driven.maxFreqGHz) << ",\n"
            << "      \"FreqStep\": " << formatDouble(config.driven.freqStepGHz) << ",\n"
            << "      \"SaveStep\": " << config.driven.saveStep << "\n"
            << "    },\n";
    } else {
        oss << "    \"Electrostatic\": {\n"
            << "      \"Save\": " << config.electrostatic.saveFields << "\n"
            << "    },\n";
    }

    oss << "    \"Linear\": {\n"
        << "      \"Type\": \"" << escapeJsonString(config.linear.type) << "\",\n"
        << "      \"KSPType\": \"" << escapeJsonString(config.linear.kspType) << "\",\n"
        << "      \"Tol\": " << formatDouble(config.linear.tol) << ",\n"
        << "      \"MaxIts\": " << config.linear.maxIts << "\n"
        << "    }\n"
        << "  }\n"
        << "}\n";

    return oss.str();
}

void PalaceConfigBuilder::writeConfigFile(const PalaceConfig& config, const fs::path& outputPath) {
    const std::string json = buildJson(config);
    if (outputPath.has_parent_path()) {
        fs::create_directories(outputPath.parent_path());
    }
    std::ofstream ofs(outputPath, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        throw std::runtime_error("PalaceConfigBuilder: Failed to write config file: " + outputPath.string());
    }
    ofs.write(json.data(), static_cast<std::streamsize>(json.size()));
}

std::string PalaceConfigBuilder::patchJsonString(const std::string& rawJsonText, const PalaceConfigPatchOptions& patch) {
    JsonCParser parser(rawJsonText);
    JsonValue root = parser.parseRoot();
    if (root.type != JsonType::Object) {
        throw std::runtime_error("PalaceConfigBuilder::patchJsonString: JSON root must be an object.");
    }

    if (patch.meshPath.has_value()) {
        auto& model = root.ensureObjectKey("Model");
        model.ensureObjectKey("Mesh") = JsonValue::makeString(*patch.meshPath);
    }
    if (patch.outputDir.has_value()) {
        auto& problem = root.ensureObjectKey("Problem");
        problem.ensureObjectKey("Output") = JsonValue::makeString(*patch.outputDir);
    }
    if (patch.enableParaview.has_value()) {
        auto& problem = root.ensureObjectKey("Problem");
        auto& formats = problem.ensureObjectKey("OutputFormats");
        formats.ensureObjectKey("Paraview") = JsonValue::makeBool(*patch.enableParaview);
    }
    if (patch.device.has_value()) {
        auto& solver = root.ensureObjectKey("Solver");
        solver.ensureObjectKey("Device") = JsonValue::makeString(*patch.device);
    }
    if (patch.order.has_value()) {
        auto& solver = root.ensureObjectKey("Solver");
        solver.ensureObjectKey("Order") = JsonValue::makeInt(*patch.order);
    }

    std::ostringstream oss;
    serializeJsonAst(oss, root, 0);
    oss << "\n";
    return oss.str();
}

void PalaceConfigBuilder::patchConfigFile(
    const fs::path& sourcePath,
    const fs::path& destinationPath,
    const PalaceConfigPatchOptions& patch
) {
    if (!fs::exists(sourcePath) || !fs::is_regular_file(sourcePath)) {
        throw std::runtime_error("PalaceConfigBuilder: Source config file not found: " + sourcePath.string());
    }

    std::ifstream ifs(sourcePath, std::ios::binary);
    if (!ifs.is_open()) {
        throw std::runtime_error("PalaceConfigBuilder: Failed to open source config file: " + sourcePath.string());
    }
    std::ostringstream buffer;
    buffer << ifs.rdbuf();

    const std::string patched = patchJsonString(buffer.str(), patch);
    if (destinationPath.has_parent_path()) {
        fs::create_directories(destinationPath.parent_path());
    }
    std::ofstream ofs(destinationPath, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        throw std::runtime_error("PalaceConfigBuilder: Failed to write destination config file: " + destinationPath.string());
    }
    ofs.write(patched.data(), static_cast<std::streamsize>(patched.size()));
}
