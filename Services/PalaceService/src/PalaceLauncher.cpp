// @otlicense
// File: PalaceLauncher.cpp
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

#include "PalaceLauncher.h"
#include "Application.h"
#include "PalaceResultParser.h"

// OpenTwin headers
#include "OTCore/Logging/Logger.h"
#include "OTModelAPI/ModelServiceAPI.h"
#include "OTModelEntities/DataBase.h"
#include "OTModelEntities/EntityAPI.h"
#include "OTModelEntities/EntityBase.h"
#include "OTModelEntities/EntityBinaryData.h"
#include "OTModelEntities/EntityMeshTetData.h"
#include "OTModelEntities/EntityUnits.h"
#include "OTServiceFoundation/ModelComponent.h"

// C++ headers
#include <algorithm>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace fs = std::filesystem;

namespace {

std::string getStringProp(const EntityProperties& _props, const char* _name, const char* _group, const std::string& _fallback) {
	const EntityPropertiesBase* base = (_group != nullptr)
		? _props.getProperty(_name, _group)
		: _props.getProperty(_name);
	if (base == nullptr && _group != nullptr) {
		base = _props.getProperty(_name);
	}
	if (const auto* strProp = dynamic_cast<const EntityPropertiesString*>(base)) {
		return strProp->getValue();
	}
	if (const auto* selProp = dynamic_cast<const EntityPropertiesSelection*>(base)) {
		return selProp->getValue();
	}
	return _fallback;
}

int getIntProp(const EntityProperties& _props, const char* _name, const char* _group, int _fallback) {
	const EntityPropertiesBase* base = (_group != nullptr)
		? _props.getProperty(_name, _group)
		: _props.getProperty(_name);
	if (base == nullptr && _group != nullptr) {
		base = _props.getProperty(_name);
	}
	if (const auto* intProp = dynamic_cast<const EntityPropertiesInteger*>(base)) {
		return static_cast<int>(intProp->getValue());
	}
	return _fallback;
}

double getDoubleProp(const EntityProperties& _props, const char* _name, const char* _group, double _fallback) {
	const EntityPropertiesBase* base = (_group != nullptr)
		? _props.getProperty(_name, _group)
		: _props.getProperty(_name);
	if (base == nullptr && _group != nullptr) {
		base = _props.getProperty(_name);
	}
	if (const auto* dblProp = dynamic_cast<const EntityPropertiesDouble*>(base)) {
		return dblProp->getValue();
	}
	return _fallback;
}

bool getBoolProp(const EntityProperties& _props, const char* _name, const char* _group, bool _fallback) {
	const EntityPropertiesBase* base = (_group != nullptr)
		? _props.getProperty(_name, _group)
		: _props.getProperty(_name);
	if (base == nullptr && _group != nullptr) {
		base = _props.getProperty(_name);
	}
	if (const auto* boolProp = dynamic_cast<const EntityPropertiesBoolean*>(base)) {
		return boolProp->getValue();
	}
	return _fallback;
}

std::optional<double> getOptionalPositiveDoubleProp(const EntityProperties& _props, const char* _name) {
	if (const auto* dblProp = dynamic_cast<const EntityPropertiesDouble*>(_props.getProperty(_name))) {
		if (dblProp->getValue() > 0.0) {
			return dblProp->getValue();
		}
	}
	return std::nullopt;
}

bool isBackgroundRelativeName(const std::string& _relName) {
	return _relName == "Background" || _relName.rfind("Background/", 0) == 0;
}

bool isPecMaterial(const EntityProperties& _materialProps) {
	const std::string matType = getStringProp(_materialProps, "Material type", "General", "Volumetric");
	return matType == "PEC";
}

void sortAndDeduplicate(std::vector<int>& _values) {
	std::sort(_values.begin(), _values.end());
	_values.erase(std::unique(_values.begin(), _values.end()), _values.end());
}

void mergeOverlayProperties(const EntityProperties& _source, EntityProperties& _target) {
	for (const EntityPropertiesBase* prop : _source.getListOfAllProperties()) {
		if (prop == nullptr) {
			continue;
		}
		if (_target.getProperty(prop->getName(), prop->getGroup()) != nullptr) {
			_target.deleteProperty(prop->getName(), prop->getGroup());
		}
		_target.createProperty(prop->createCopy(), prop->getGroup());
	}
}

std::optional<int> findVolumeTagForRelName(const GmshMeshInfo& _meshInfo, const std::string& _relName, bool _allow2DFallback) {
	const std::string starred = "*" + _relName;
	for (const auto& group : _meshInfo.physicalGroups) {
		if (group.dimension == 3 && group.rawName == starred) {
			return group.tag;
		}
	}
	for (const auto& group : _meshInfo.physicalGroups) {
		if (group.dimension == 3 && (group.cleanName == _relName || group.rawName == _relName)) {
			return group.tag;
		}
	}
	if (_allow2DFallback) {
		for (const auto& group : _meshInfo.physicalGroups) {
			if (group.dimension == 2 && (group.cleanName == _relName || group.rawName == _relName)) {
				return group.tag;
			}
		}
	}
	return std::nullopt;
}

std::optional<int> findSurfaceTagForRelName(const GmshMeshInfo& _meshInfo, const std::string& _relName, int _boundaryDim) {
	const std::string hashed = "#" + _relName;
	for (const auto& group : _meshInfo.physicalGroups) {
		if (group.dimension == _boundaryDim && group.rawName == hashed) {
			return group.tag;
		}
	}
	for (const auto& group : _meshInfo.physicalGroups) {
		if (group.dimension == _boundaryDim &&
			group.kind != PhysicalGroupKind::ExteriorBoundary &&
			(group.cleanName == _relName || group.rawName == _relName)) {
			return group.tag;
		}
	}
	return std::nullopt;
}

std::optional<int> findAnnotationTagForName(const GmshMeshInfo& _meshInfo, const std::string& _annotationEntityName, int _boundaryDim) {
	const std::string prefixed = "%" + _annotationEntityName;
	for (const auto& group : _meshInfo.physicalGroups) {
		if (group.dimension == _boundaryDim && group.rawName == prefixed) {
			return group.tag;
		}
	}
	for (const auto& group : _meshInfo.physicalGroups) {
		if (group.dimension == _boundaryDim &&
			(group.cleanName == _annotationEntityName || group.rawName == _annotationEntityName)) {
			return group.tag;
		}
	}
	const std::size_t lastSlash = _annotationEntityName.rfind('/');
	if (lastSlash != std::string::npos && lastSlash + 1 < _annotationEntityName.size()) {
		const std::string shortName = _annotationEntityName.substr(lastSlash + 1);
		for (const auto& group : _meshInfo.physicalGroups) {
			if (group.dimension == _boundaryDim &&
				(group.rawName == "%" + shortName || group.cleanName == shortName)) {
				return group.tag;
			}
		}
	}
	return std::nullopt;
}

std::string stripLeadingFolderPrefix(const std::string& _fullName, const std::string& _prefixWithSlash) {
	if (_fullName.rfind(_prefixWithSlash, 0) == 0) {
		return _fullName.substr(_prefixWithSlash.size());
	}
	return {};
}

std::string trimAsciiCopy(std::string _s) {
	while (!_s.empty() && (_s.back() == '\r' || _s.back() == '\n' || _s.back() == ' ' || _s.back() == '\t')) {
		_s.pop_back();
	}
	std::size_t start = 0;
	while (start < _s.size() && (_s[start] == ' ' || _s[start] == '\t')) {
		++start;
	}
	return _s.substr(start);
}

std::string toLowerCopy(std::string _s) {
	std::transform(_s.begin(), _s.end(), _s.begin(), [](unsigned char c) {
		return static_cast<char>(std::tolower(c));
	});
	return _s;
}

std::string wideToUtf8Simple(const std::wstring& _ws) {
	std::string out;
	out.reserve(_ws.size());
	for (wchar_t ch : _ws) {
		out.push_back(static_cast<char>(ch & 0xFF));
	}
	return out;
}

std::wstring utf8ToWideSimple(const std::string& _s) {
	std::wstring out;
	out.reserve(_s.size());
	for (unsigned char ch : _s) {
		out.push_back(static_cast<wchar_t>(ch));
	}
	return out;
}

std::string summarizePostproDirectory(const fs::path& _postproDir) {
	if (_postproDir.empty() || !fs::exists(_postproDir)) {
		return {};
	}

	std::ostringstream oss;
	std::vector<fs::path> eigFiles;
	std::vector<fs::path> portSFiles;
	std::vector<fs::path> capFiles;

	std::error_code ec;
	for (const auto& entry : fs::recursive_directory_iterator(_postproDir, ec)) {
		if (ec || !entry.is_regular_file()) {
			continue;
		}
		const std::string fname = entry.path().filename().string();
		if (fname == "eig.csv") {
			eigFiles.push_back(entry.path());
		} else if (fname == "port-S.csv") {
			portSFiles.push_back(entry.path());
		} else if (fname == "terminal-C.csv") {
			capFiles.push_back(entry.path());
		}
	}

	std::sort(eigFiles.begin(), eigFiles.end());
	std::sort(portSFiles.begin(), portSFiles.end());
	std::sort(capFiles.begin(), capFiles.end());

	try {
		for (const auto& f : eigFiles) {
			const auto modes = PalaceResultParser::parseEigenmodesCsv(f);
			if (!modes.empty()) {
				oss << "\n" << PalaceResultParser::formatEigenmodesSummary(modes);
			}
		}
		for (const auto& f : portSFiles) {
			const auto sparam = PalaceResultParser::parseSParametersCsv(f);
			if (!sparam.frequenciesGHz.empty()) {
				oss << "\n" << PalaceResultParser::formatSParametersSummary(sparam);
			}
		}
		for (const auto& f : capFiles) {
			const auto cap = PalaceResultParser::parseCapacitanceMatrixCsv(f);
			if (!cap.matrixFarad.empty()) {
				oss << "\n" << PalaceResultParser::formatCapacitanceSummary(cap);
			}
		}
	} catch (const std::exception& _e) {
		oss << "\nWARNING: Partial result summary error: " << _e.what() << "\n";
	}

	const auto pvtuFiles = PalaceResultParser::discoverParaviewDatasets(_postproDir);
	if (!pvtuFiles.empty()) {
		oss << "\nParaView 3D datasets generated: " << pvtuFiles.size() << " (.pvtu)\n";
	}

	return oss.str();
}

} // namespace

PalaceOutputFilter::PalaceOutputFilter(bool _verboseDebugMode)
	: m_verboseDebugMode(_verboseDebugMode)
{
}

bool PalaceOutputFilter::shouldEmitLine(const std::string& _line, bool _verboseDebugMode) {
	if (_verboseDebugMode) {
		return true;
	}

	const std::string trimmed = trimAsciiCopy(_line);
	if (trimmed.empty()) {
		return false;
	}

	const std::string lower = toLowerCopy(trimmed);

	// Always suppress noisy OpenMPI / PMIx / CMA / UCX WSL2 transport warnings
	if (lower.find("open mpi") != std::string::npos ||
	    lower.find("mca:") != std::string::npos ||
	    lower.find("pmix") != std::string::npos ||
	    lower.find("btl_vader") != std::string::npos ||
	    lower.find("btl_openib") != std::string::npos ||
	    lower.find("read -1, expected") != std::string::npos ||
	    lower.find("process_vm_readv") != std::string::npos ||
	    lower.find("cma") != std::string::npos && lower.find("ptrace") != std::string::npos) {
		return false;
	}

	// Suppress pure decorative ASCII art banner lines (e.g. "___________" or "|  ____|")
	const bool isAsciiBorder = std::all_of(trimmed.begin(), trimmed.end(), [](unsigned char ch) {
		return ch == '_' || ch == '-' || ch == '=' || ch == '|' || ch == '/' || ch == '\\' || ch == ' ';
	});
	if (isAsciiBorder) {
		return false;
	}

	// Always emit errors, warnings, and solver diagnostics
	if (lower.find("error") != std::string::npos ||
	    lower.find("warning") != std::string::npos ||
	    lower.find("exception") != std::string::npos ||
	    lower.find("failed") != std::string::npos) {
		return true;
	}

	// Keep key Palace milestones, mesh/DOF stats, iteration steps, and timing summary
	if (trimmed.rfind("It ", 0) == 0 ||
	    trimmed.rfind(">>", 0) == 0 ||
	    trimmed.find("Git tag:") != std::string::npos ||
	    trimmed.find("Running with") != std::string::npos ||
	    trimmed.find("Characteristic length") != std::string::npos ||
	    trimmed.find("Finished partitioning mesh") != std::string::npos ||
	    trimmed.find("DOFs") != std::string::npos ||
	    trimmed.find("Computing ") != std::string::npos ||
	    trimmed.find("Assembling ") != std::string::npos ||
	    trimmed.find("Configuring ") != std::string::npos ||
	    trimmed.find("solver converged in") != std::string::npos ||
	    trimmed.find("Found ") != std::string::npos ||
	    trimmed.find("Wrote fields to disk") != std::string::npos ||
	    trimmed.find("Elapsed Time Report") != std::string::npos ||
	    trimmed.find("Total") != std::string::npos) {
		return true;
	}

	return false;
}

std::string PalaceOutputFilter::filterChunk(const std::string& _chunk) {
	if (m_verboseDebugMode) {
		return _chunk;
	}

	std::string output;
	for (char ch : _chunk) {
		if (ch == '\n' || ch == '\r') {
			if (!m_pendingLine.empty()) {
				if (shouldEmitLine(m_pendingLine, false)) {
					output += m_pendingLine;
					output.push_back('\n');
				}
				m_pendingLine.clear();
			}
		} else {
			m_pendingLine.push_back(ch);
		}
	}
	return output;
}

std::string PalaceOutputFilter::flush() {
	if (m_pendingLine.empty()) {
		return {};
	}
	std::string output;
	if (shouldEmitLine(m_pendingLine, m_verboseDebugMode)) {
		output += m_pendingLine;
		output.push_back('\n');
	}
	m_pendingLine.clear();
	return output;
}

PalaceLauncher::PalaceLauncher(Application* _application)
	: m_application(_application)
{
}

PalaceExecutionOptions PalaceLauncher::parseExecutionOptions(const EntityProperties& _solverProperties) {
	PalaceExecutionOptions opts;
	opts.wslDistribution = getStringProp(_solverProperties, "WSL Distribution", "WSL & Execution", "Auto");
	opts.palaceBinaryPath = getStringProp(_solverProperties, "Palace Binary Path", "WSL & Execution", "auto");
	opts.mpiProcesses = std::max(1, getIntProp(_solverProperties, "MPI Processes", "WSL & Execution", 2));
	opts.device = getStringProp(_solverProperties, "Device", "WSL & Execution", "CPU");

	const std::string stagingText = getStringProp(_solverProperties, "I/O Staging Mode", "WSL & Execution", "Native VHDX (/var/tmp)");
	opts.stagingMode = (stagingText.find("Shared Host") != std::string::npos || stagingText.find("/mnt/") != std::string::npos)
		? StagingMode::SharedHost9P
		: StagingMode::NativeVhdx;

	opts.debugKeepFiles = getBoolProp(_solverProperties, "Debug", "Specials", false);

	if (const auto* meshProp = dynamic_cast<const EntityPropertiesEntityList*>(_solverProperties.getProperty("Mesh", "General"))) {
		opts.meshEntityName = meshProp->getValueName();
		opts.meshEntityID = meshProp->getValueID();
	} else if (const auto* meshPropFallback = dynamic_cast<const EntityPropertiesEntityList*>(_solverProperties.getProperty("Mesh"))) {
		opts.meshEntityName = meshPropFallback->getValueName();
		opts.meshEntityID = meshPropFallback->getValueID();
	}

	return opts;
}

int PalaceLauncher::detectMeshElementOrder(const GmshMeshInfo& _meshInfo) {
	const auto& byType = _meshInfo.stats.countsByGmshType;
	if ((byType.count(29) && byType.at(29) > 0) || (byType.count(21) && byType.at(21) > 0)) {
		return 3;
	}
	if ((byType.count(11) && byType.at(11) > 0) || (byType.count(9) && byType.at(9) > 0)) {
		return 2;
	}
	return 1;
}

PalacePreparedRun PalaceLauncher::buildPreparedConfig(
	const PalaceModelSnapshot& _snapshot,
	const std::string& _linuxMeshPath,
	const std::string& _linuxOutputDir
) {
	if (_snapshot.metersPerUnit <= 0.0) {
		throw std::runtime_error("Invalid project length unit scale (L0 <= 0). Please verify the Units entity in the project.");
	}
	if (_linuxMeshPath.empty()) {
		throw std::invalid_argument("PalaceLauncher::buildPreparedConfig: Linux mesh path must not be empty.");
	}

	PalacePreparedRun prepared;
	prepared.execution = parseExecutionOptions(_snapshot.solverProperties);
	prepared.meshFilePath = _snapshot.localMeshFile;
	prepared.detectedMeshOrder = detectMeshElementOrder(_snapshot.meshInfo);

	PalaceConfig& cfg = prepared.config;
	const std::string problemText = getStringProp(_snapshot.solverProperties, "Problem type", "General", "Eigenmode");
	cfg.problemType = PalaceConfigBuilder::problemTypeFromString(problemText);
	cfg.meshFile = _linuxMeshPath;
	cfg.outputDir = _linuxOutputDir.empty() ? "postpro" : _linuxOutputDir;
	cfg.enableParaview = true;
	cfg.enableGridFunction = false;
	cfg.l0Meters = _snapshot.metersPerUnit;
	cfg.order = getIntProp(_snapshot.solverProperties, "Order", "General", 2);
	cfg.device = prepared.execution.device;

	if (prepared.detectedMeshOrder > 1 && cfg.order < prepared.detectedMeshOrder) {
		prepared.warnings.push_back(
			"Curved Gmsh mesh of geometric order q=" + std::to_string(prepared.detectedMeshOrder) +
			" is solved with lower finite element basis order p=" + std::to_string(cfg.order) + "."
		);
	}

	// Solver-specific settings
	const double linearTol = getDoubleProp(_snapshot.solverProperties, "Tolerance", "Linear Solver", 1.0e-9);
	cfg.linear.type = getStringProp(_snapshot.solverProperties, "Preconditioner", "Linear Solver", "Default");
	cfg.linear.kspType = getStringProp(_snapshot.solverProperties, "Krylov Solver", "Linear Solver", "GMRES");
	cfg.linear.tol = linearTol;
	cfg.linear.maxIts = getIntProp(_snapshot.solverProperties, "Max iterations", "Linear Solver", 200);

	cfg.eigenmode.numModes = getIntProp(_snapshot.solverProperties, "Number of modes", "Eigenmode", 5);
	cfg.eigenmode.targetFreqGHz = getDoubleProp(_snapshot.solverProperties, "Target frequency (GHz)", "Eigenmode", 0.1);
	cfg.eigenmode.saveModes = getIntProp(_snapshot.solverProperties, "Save modes", "Eigenmode", cfg.eigenmode.numModes);
	cfg.eigenmode.tol = linearTol;

	cfg.driven.minFreqGHz = getDoubleProp(_snapshot.solverProperties, "Min frequency (GHz)", "Driven", 1.0);
	cfg.driven.maxFreqGHz = getDoubleProp(_snapshot.solverProperties, "Max frequency (GHz)", "Driven", 10.0);
	cfg.driven.freqStepGHz = getDoubleProp(_snapshot.solverProperties, "Frequency step (GHz)", "Driven", 1.0);
	cfg.driven.saveStep = getIntProp(_snapshot.solverProperties, "Save step", "Driven", 1);

	cfg.electrostatic.saveFields = getIntProp(_snapshot.solverProperties, "Save fields", "Electrostatics", 1);

	const bool is2DMesh = (_snapshot.meshInfo.stats.tetrahedra == 0 &&
	                       _snapshot.meshInfo.stats.hexahedra == 0 &&
	                       _snapshot.meshInfo.volumeTags().empty());
	const int boundaryDim = is2DMesh ? 1 : 2;
	const double condScale = (_snapshot.conductivityScaleToSI > 0.0) ? _snapshot.conductivityScaleToSI : 1.0;

	if (_snapshot.meshItemPropertiesByRelName.empty()) {
		throw std::runtime_error("The selected tetrahedral mesh contains no mesh volume items.");
	}

	// 1. Domains & Materials from MongoDB EntityMeshTetItem + EntityMaterial
	bool hasBackgroundVolume = false;
	std::set<int> pecMaterialSurfaceTags;
	std::map<std::string, PalaceMaterialSpec> groupedMaterials;
	std::vector<std::string> materialOrder;

	for (const auto& [relName, meshItemProps] : _snapshot.meshItemPropertiesByRelName) {
		if (isBackgroundRelativeName(relName)) {
			hasBackgroundVolume = true;
		}

		std::string materialName;
		if (auto itResolved = _snapshot.resolvedMaterialByRelName.find(relName);
			itResolved != _snapshot.resolvedMaterialByRelName.end() && !itResolved->second.empty()) {
			materialName = itResolved->second;
		}
		if (materialName.empty()) {
			if (const auto* matProp = dynamic_cast<const EntityPropertiesEntityList*>(meshItemProps.getProperty("Material"))) {
				materialName = matProp->getValueName();
			}
		}
		if (materialName.empty()) {
			if (auto itGeom = _snapshot.geometryPropertiesByRelName.find(relName);
				itGeom != _snapshot.geometryPropertiesByRelName.end()) {
				if (const auto* matProp = dynamic_cast<const EntityPropertiesEntityList*>(itGeom->second.getProperty("Material"))) {
					materialName = matProp->getValueName();
				}
			}
		}

		if (materialName.empty()) {
			throw std::runtime_error(
				"No material is assigned to mesh item '" + relName +
				"'. Please assign an EntityMaterial under Solver -> Material."
			);
		}

		const auto matIt = _snapshot.materialPropertiesByName.find(materialName);
		if (matIt == _snapshot.materialPropertiesByName.end()) {
			throw std::runtime_error(
				"Material '" + materialName + "' referenced by mesh item '" + relName +
				"' was not found in the project database."
			);
		}
		const EntityProperties& matProps = matIt->second;

		if (isPecMaterial(matProps)) {
			if (const auto surfTag = findSurfaceTagForRelName(_snapshot.meshInfo, relName, boundaryDim)) {
				pecMaterialSurfaceTags.insert(*surfTag);
			}
			continue;
		}

		const auto volTag = findVolumeTagForRelName(_snapshot.meshInfo, relName, is2DMesh);
		if (!volTag.has_value()) {
			throw std::runtime_error(
				"Could not match mesh item '" + relName + "' to a physical volume group in model.msh."
			);
		}

		auto [grpIt, inserted] = groupedMaterials.try_emplace(materialName);
		if (inserted) {
			materialOrder.push_back(materialName);
			grpIt->second.permittivity = getDoubleProp(matProps, "Permittivity (relative)", "Electromagnetic", 1.0);
			grpIt->second.permeability = getDoubleProp(matProps, "Permeability (relative)", "Electromagnetic", 1.0);

			const double rawConductivity = getDoubleProp(matProps, "Conductivity", "Electromagnetic", 0.0);
			if (rawConductivity > 0.0) {
				grpIt->second.conductivity = rawConductivity * condScale;
			}

			if (const auto lossTan = getOptionalPositiveDoubleProp(matProps, "Loss tangent")) {
				grpIt->second.lossTan = *lossTan;
			} else if (const auto lossTanAlt = getOptionalPositiveDoubleProp(matProps, "Loss Tan")) {
				grpIt->second.lossTan = *lossTanAlt;
			}
		}
		grpIt->second.attributes.push_back(*volTag);
	}

	for (const std::string& matName : materialOrder) {
		PalaceMaterialSpec spec = std::move(groupedMaterials[matName]);
		sortAndDeduplicate(spec.attributes);
		cfg.materials.push_back(std::move(spec));
	}

	if (cfg.materials.empty()) {
		throw std::runtime_error(
			"All mesh items are assigned PEC materials; AWS Palace requires at least one volumetric dielectric/air domain."
		);
	}

	// 2. Collect surface boundary targets from Geometry/<RelName>, <MeshName>/Mesh/<RelName>, and EntityFaceAnnotation
	struct SurfaceBoundaryTarget {
		std::string label;
		int surfaceTag = 0;
		EntityProperties props;
	};
	std::vector<SurfaceBoundaryTarget> surfaceTargets;
	std::vector<std::string> unmatchedLumpedPortLabels;
	std::vector<std::string> unmatchedTerminalLabels;

	auto joinLabels = [](const std::vector<std::string>& _labels) {
		std::ostringstream oss;
		for (std::size_t i = 0; i < _labels.size(); ++i) {
			if (i > 0) {
				oss << ", ";
			}
			oss << "'" << _labels[i] << "'";
		}
		return oss.str();
	};

	std::set<std::string> allObjectRelNames;
	for (const auto& [relName, _] : _snapshot.geometryPropertiesByRelName) {
		allObjectRelNames.insert(relName);
	}
	for (const auto& [relName, _] : _snapshot.meshItemPropertiesByRelName) {
		allObjectRelNames.insert(relName);
	}

	for (const std::string& relName : allObjectRelNames) {
		EntityProperties merged;
		if (auto itGeom = _snapshot.geometryPropertiesByRelName.find(relName);
			itGeom != _snapshot.geometryPropertiesByRelName.end()) {
			mergeOverlayProperties(itGeom->second, merged);
		}
		if (auto itMesh = _snapshot.meshItemPropertiesByRelName.find(relName);
			itMesh != _snapshot.meshItemPropertiesByRelName.end()) {
			mergeOverlayProperties(itMesh->second, merged);
		}

		const bool hasPalaceSurfaceProps =
			(merged.getProperty("PEC Boundary", "Palace Boundary") != nullptr) ||
			(merged.getProperty("Port Index", "Palace Lumped Port") != nullptr) ||
			(merged.getProperty("Terminal Index", "Palace Electrostatic") != nullptr) ||
			(merged.getProperty("Ground", "Palace Electrostatic") != nullptr);
		if (!hasPalaceSurfaceProps) {
			continue;
		}

		const auto surfTag = findSurfaceTagForRelName(_snapshot.meshInfo, relName, boundaryDim);
		if (!surfTag.has_value()) {
			if (merged.getProperty("Port Index", "Palace Lumped Port") != nullptr) {
				unmatchedLumpedPortLabels.push_back(relName);
			}
			if (merged.getProperty("Terminal Index", "Palace Electrostatic") != nullptr &&
			    !getBoolProp(merged, "Ground", "Palace Electrostatic", false)) {
				unmatchedTerminalLabels.push_back(relName);
			}
			prepared.warnings.push_back(
				"Object '" + relName + "' carries Palace boundary/port properties, but no matching 2D surface physical group ('#" +
				relName + "') was found in model.msh."
			);
			continue;
		}

		surfaceTargets.push_back({ relName, *surfTag, std::move(merged) });
	}

	for (const auto& [annName, annProps] : _snapshot.faceAnnotationPropertiesByName) {
		const bool hasPalaceSurfaceProps =
			(annProps.getProperty("PEC Boundary", "Palace Boundary") != nullptr) ||
			(annProps.getProperty("Port Index", "Palace Lumped Port") != nullptr) ||
			(annProps.getProperty("Terminal Index", "Palace Electrostatic") != nullptr) ||
			(annProps.getProperty("Ground", "Palace Electrostatic") != nullptr);
		if (!hasPalaceSurfaceProps) {
			continue;
		}

		const auto annTag = findAnnotationTagForName(_snapshot.meshInfo, annName, boundaryDim);
		if (!annTag.has_value()) {
			if (annProps.getProperty("Port Index", "Palace Lumped Port") != nullptr) {
				unmatchedLumpedPortLabels.push_back(annName);
			}
			if (annProps.getProperty("Terminal Index", "Palace Electrostatic") != nullptr &&
			    !getBoolProp(annProps, "Ground", "Palace Electrostatic", false)) {
				unmatchedTerminalLabels.push_back(annName);
			}
			prepared.warnings.push_back(
				"Face annotation '" + annName + "' carries Palace boundary/port properties, but no matching '%" +
				annName + "' physical group was found in model.msh (regenerate the tetrahedral mesh if the annotation was added recently)."
			);
			continue;
		}

		EntityProperties copyProps;
		mergeOverlayProperties(annProps, copyProps);
		surfaceTargets.push_back({ annName, *annTag, std::move(copyProps) });
	}

	// 3. Map boundary targets into Palace Boundaries (preventing duplicate tag assignment)
	std::set<int> assignedBoundaryTags;

	if (cfg.problemType == PalaceProblemType::Driven || cfg.problemType == PalaceProblemType::Eigenmode) {
		std::map<int, PalaceLumpedPortSpec> portsByIndex;
		for (const auto& target : surfaceTargets) {
			if (target.props.getProperty("Port Index", "Palace Lumped Port") == nullptr) {
				continue;
			}
			const int portIndex = getIntProp(target.props, "Port Index", "Palace Lumped Port", 1);
			const double resistance = getDoubleProp(target.props, "Port Resistance (Ohm)", "Palace Lumped Port", 50.0);
			const bool excitation = getBoolProp(target.props, "Port Excitation", "Palace Lumped Port", false);
			const std::string direction = getStringProp(target.props, "Port Direction", "Palace Lumped Port", "+R");

			auto [portIt, inserted] = portsByIndex.try_emplace(portIndex);
			if (inserted) {
				portIt->second.index = portIndex;
				portIt->second.resistanceOhm = resistance;
				portIt->second.excitation = excitation;
			} else if (excitation) {
				portIt->second.excitation = true;
			}

			// Merge elements sharing the same direction inside the same port
			bool mergedDirection = false;
			for (auto& elem : portIt->second.elements) {
				if (elem.direction == direction) {
					elem.attributes.push_back(target.surfaceTag);
					sortAndDeduplicate(elem.attributes);
					mergedDirection = true;
					break;
				}
			}
			if (!mergedDirection) {
				portIt->second.elements.push_back({ { target.surfaceTag }, direction });
			}
			assignedBoundaryTags.insert(target.surfaceTag);
		}

		for (auto& [_, portSpec] : portsByIndex) {
			cfg.lumpedPorts.push_back(std::move(portSpec));
		}

		if (cfg.problemType == PalaceProblemType::Driven) {
			if (cfg.lumpedPorts.empty()) {
				if (!unmatchedLumpedPortLabels.empty()) {
					throw std::runtime_error(
						"Driven frequency-domain simulation found Lumped Port definition(s) on " +
						joinLabels(unmatchedLumpedPortLabels) +
						", but no matching physical group was found in model.msh. "
						"Regenerate the tetrahedral mesh so these boundary physical groups are exported."
					);
				}
				throw std::runtime_error(
					"Driven frequency-domain simulation requires at least one Lumped Port. "
					"Select a port face/object and click 'Define Lumped Port' on the Palace ribbon."
				);
			}
			const bool anyExcited = std::any_of(cfg.lumpedPorts.begin(), cfg.lumpedPorts.end(), [](const PalaceLumpedPortSpec& p) {
				return p.excitation;
			});
			if (!anyExcited) {
				cfg.lumpedPorts.front().excitation = true;
				prepared.warnings.push_back(
					"No Lumped Port had 'Port Excitation' enabled; automatically enabled excitation on Port #" +
					std::to_string(cfg.lumpedPorts.front().index) + "."
				);
			}
		}
	} else if (cfg.problemType == PalaceProblemType::Electrostatic) {
		std::map<int, std::vector<int>> terminalsByIndex;
		for (const auto& target : surfaceTargets) {
			const bool hasGroundProp = (target.props.getProperty("Ground", "Palace Electrostatic") != nullptr);
			const bool isGround = hasGroundProp && getBoolProp(target.props, "Ground", "Palace Electrostatic", false);
			if (isGround) {
				if (assignedBoundaryTags.insert(target.surfaceTag).second) {
					cfg.groundAttributes.push_back(target.surfaceTag);
				}
				continue;
			}
			if (target.props.getProperty("Terminal Index", "Palace Electrostatic") != nullptr) {
				const int termIndex = getIntProp(target.props, "Terminal Index", "Palace Electrostatic", 1);
				if (assignedBoundaryTags.insert(target.surfaceTag).second) {
					terminalsByIndex[termIndex].push_back(target.surfaceTag);
				}
			}
		}

		for (auto& [termIdx, attrs] : terminalsByIndex) {
			sortAndDeduplicate(attrs);
			cfg.terminals.push_back({ termIdx, std::move(attrs) });
		}
	}

	// Explicit "Palace Boundary" -> "PEC Boundary"
	for (const auto& target : surfaceTargets) {
		if (!getBoolProp(target.props, "PEC Boundary", "Palace Boundary", false)) {
			continue;
		}
		if (!assignedBoundaryTags.insert(target.surfaceTag).second) {
			continue;
		}
		if (cfg.problemType == PalaceProblemType::Electrostatic) {
			cfg.groundAttributes.push_back(target.surfaceTag);
		} else {
			cfg.pecAttributes.push_back(target.surfaceTag);
		}
	}

	// Surfaces of solid objects with Material type == "PEC" (unless already assigned as an active port/terminal)
	for (const int pecSurfTag : pecMaterialSurfaceTags) {
		if (!assignedBoundaryTags.insert(pecSurfTag).second) {
			continue;
		}
		if (cfg.problemType == PalaceProblemType::Electrostatic) {
			cfg.groundAttributes.push_back(pecSurfTag);
		} else {
			cfg.pecAttributes.push_back(pecSurfTag);
		}
	}

	// Exterior computation domain boundary ($BOUNDARY)
	for (const auto& group : _snapshot.meshInfo.physicalGroups) {
		if (group.kind != PhysicalGroupKind::ExteriorBoundary && group.rawName != "$BOUNDARY") {
			continue;
		}
		if (assignedBoundaryTags.count(group.tag) != 0) {
			continue;
		}

		if (cfg.problemType == PalaceProblemType::Eigenmode) {
			cfg.pecAttributes.push_back(group.tag);
			assignedBoundaryTags.insert(group.tag);
		} else if (cfg.problemType == PalaceProblemType::Driven) {
			if (hasBackgroundVolume) {
				cfg.absorbingAttributes.push_back(group.tag);
				cfg.absorbingOrder = 1;
			} else {
				cfg.pecAttributes.push_back(group.tag);
			}
			assignedBoundaryTags.insert(group.tag);
		} else if (cfg.problemType == PalaceProblemType::Electrostatic &&
		           cfg.groundAttributes.empty() && cfg.terminals.size() == 1) {
			// A single active terminal without any reference ground produces a singular Neumann system;
			// ground the exterior domain boundary ($BOUNDARY), matching OpenTwin's GetDP Electrostatics behavior.
			cfg.groundAttributes.push_back(group.tag);
			assignedBoundaryTags.insert(group.tag);
			prepared.warnings.push_back(
				"Single electrostatic terminal detected without explicit Ground; assigned exterior $BOUNDARY (tag " +
				std::to_string(group.tag) + ") as reference Ground (0 V)."
			);
		}
	}

	if (cfg.problemType == PalaceProblemType::Electrostatic && cfg.terminals.empty()) {
		if (!unmatchedTerminalLabels.empty()) {
			throw std::runtime_error(
				"Electrostatic simulation found active Terminal definition(s) on " +
				joinLabels(unmatchedTerminalLabels) +
				", but no matching physical group was found in model.msh. "
				"Regenerate the tetrahedral mesh so these boundary physical groups are exported."
			);
		}
		throw std::runtime_error(
			"Electrostatic simulation requires at least one active Terminal ('Define Electrostatic Terminal' with Ground = false)."
		);
	}

	if (cfg.problemType == PalaceProblemType::Eigenmode && cfg.pecAttributes.empty() && cfg.absorbingAttributes.empty()) {
		// Fallback for imported raw Gmsh meshes without $BOUNDARY or #-prefixed groups: assign remaining boundary groups to PEC
		for (const auto& group : _snapshot.meshInfo.physicalGroups) {
			if (group.dimension == boundaryDim && assignedBoundaryTags.insert(group.tag).second) {
				cfg.pecAttributes.push_back(group.tag);
			}
		}
	}

	sortAndDeduplicate(cfg.pecAttributes);
	sortAndDeduplicate(cfg.groundAttributes);
	sortAndDeduplicate(cfg.absorbingAttributes);

	PalaceConfigBuilder::validate(cfg);
	return prepared;
}

std::string PalaceLauncher::resolveSelectedMeshName(
	const PalaceExecutionOptions& _execOptions,
	const std::list<ot::EntityInformation>& _meshInfo
) const {
	if (_execOptions.meshEntityID != 0) {
		for (const auto& item : _meshInfo) {
			if (item.getEntityID() == _execOptions.meshEntityID) {
				return item.getEntityName();
			}
		}
	}
	if (!_execOptions.meshEntityName.empty()) {
		for (const auto& item : _meshInfo) {
			if (item.getEntityName() == _execOptions.meshEntityName) {
				return item.getEntityName();
			}
		}
		// Allow direct lookup even if _meshInfo only listed top-level Meshes items
		ot::EntityInformation directMeshInfo;
		if (ot::ModelServiceAPI::getEntityInformation(_execOptions.meshEntityName, directMeshInfo)) {
			return directMeshInfo.getEntityName();
		}
	}
	throw std::runtime_error(
		"The tetrahedral mesh configured on the Palace solver does not exist: '" + _execOptions.meshEntityName + "'."
	);
}

fs::path PalaceLauncher::extractGmshMeshToDisk(
	const std::string& _meshName,
	const fs::path& _localWorkDir,
	ot::UID& _outMeshDataID,
	std::string& _outMeshDataName
) const {
	_outMeshDataName = _meshName + "/Mesh";

	ot::EntityInformation meshDataInfo;
	if (!ot::ModelServiceAPI::getEntityInformation(_outMeshDataName, meshDataInfo)) {
		throw std::runtime_error(
			"Unable to find tetrahedral mesh data entity '" + _outMeshDataName +
			"'. Ensure a tetrahedral mesh (TetMeshService) is selected and up to date."
		);
	}
	_outMeshDataID = meshDataInfo.getEntityID();

	ot::UID meshDataVersion = meshDataInfo.getEntityVersion();
	if (m_application != nullptr) {
		m_application->prefetchDocumentsFromStorage(ot::UIDList{ _outMeshDataID });
		const ot::UID prefetched = m_application->getPrefetchedEntityVersion(_outMeshDataID);
		if (prefetched != 0) {
			meshDataVersion = prefetched;
		}
	}

	std::unique_ptr<EntityBase> rawMeshData(ot::EntityAPI::readEntityFromEntityIDandVersion(_outMeshDataID, meshDataVersion));
	auto* meshTetData = dynamic_cast<EntityMeshTetData*>(rawMeshData.get());
	if (meshTetData == nullptr) {
		throw std::runtime_error(
			"Selected mesh '" + _meshName + "' is not a tetrahedral Gmsh mesh (EntityMeshTetData)."
		);
	}

	const long long rawGmshStorageID = meshTetData->getGmshDataStorageId();
	if (rawGmshStorageID <= 0) {
		throw std::runtime_error("Tetrahedral mesh '" + _meshName + "' has no stored Gmsh binary mesh payload.");
	}
	const ot::UID gmshDataStorageID = static_cast<ot::UID>(rawGmshStorageID);
	rawMeshData.reset();

	ot::UID gmshDataVersion = 0;
	if (m_application != nullptr) {
		m_application->prefetchDocumentsFromStorage(ot::UIDList{ gmshDataStorageID });
		gmshDataVersion = m_application->getPrefetchedEntityVersion(gmshDataStorageID);
	}
	if (gmshDataVersion == 0) {
		std::list<ot::EntityInformation> binInfos;
		ot::ModelServiceAPI::getEntityInformation(ot::UIDList{ gmshDataStorageID }, binInfos);
		if (!binInfos.empty()) {
			gmshDataVersion = binInfos.front().getEntityVersion();
		}
	}

	std::unique_ptr<EntityBase> rawBinary(ot::EntityAPI::readEntityFromEntityIDandVersion(gmshDataStorageID, gmshDataVersion));
	auto* binaryData = dynamic_cast<EntityBinaryData*>(rawBinary.get());
	if (binaryData == nullptr) {
		throw std::runtime_error("Failed to load binary Gmsh .msh payload from MongoDB for '" + _meshName + "'.");
	}

	const std::vector<char> meshBytes = binaryData->getData();
	if (meshBytes.empty()) {
		throw std::runtime_error("Binary Gmsh .msh payload in MongoDB for '" + _meshName + "' is empty.");
	}
	rawBinary.reset();

	fs::create_directories(_localWorkDir);
	const fs::path meshFilePath = _localWorkDir / "model.msh";
	std::ofstream out(meshFilePath, std::ios::binary | std::ios::trunc);
	if (!out.is_open()) {
		throw std::runtime_error("Failed to write extracted mesh file: " + meshFilePath.string());
	}
	out.write(meshBytes.data(), static_cast<std::streamsize>(meshBytes.size()));
	out.close();

	return meshFilePath;
}

void PalaceLauncher::loadMaterialsFromDatabase(PalaceModelSnapshot& _snapshot) const {
	if (m_application != nullptr && m_application->getModelComponent() != nullptr) {
		m_application->getModelComponent()->loadMaterialInformation();
	}

	std::map<ot::UID, EntityProperties> matPropsByUid;
	ot::ModelServiceAPI::getEntityProperties("Materials", true, "", matPropsByUid);
	if (matPropsByUid.empty()) {
		return;
	}

	ot::UIDList matIds;
	for (const auto& [uid, _] : matPropsByUid) {
		matIds.push_back(uid);
	}

	std::list<ot::EntityInformation> matInfos;
	ot::ModelServiceAPI::getEntityInformation(matIds, matInfos);
	for (const auto& info : matInfos) {
		if (info.getEntityType() == "EntityMaterial" || info.getEntityName().rfind("Materials/", 0) == 0) {
			_snapshot.materialPropertiesByName[info.getEntityName()] = std::move(matPropsByUid[info.getEntityID()]);
		}
	}
}

void PalaceLauncher::loadMeshAndGeometryPropertiesFromDatabase(ot::UID _meshDataID, PalaceModelSnapshot& _snapshot) const {
	// 1. Mesh items under <MeshName>/Mesh/
	std::list<ot::EntityInformation> meshChildren;
	ot::ModelServiceAPI::getEntityChildInformation(_meshDataID, meshChildren, true);

	std::map<ot::UID, EntityProperties> meshPropsByUid;
	ot::ModelServiceAPI::getEntityProperties(_meshDataID, true, "", meshPropsByUid);

	const std::string meshPrefix = _snapshot.meshDataName + "/";
	for (const auto& child : meshChildren) {
		if (child.getEntityType() != "EntityMeshTetItem") {
			continue;
		}
		const std::string relName = stripLeadingFolderPrefix(child.getEntityName(), meshPrefix);
		if (relName.empty()) {
			continue;
		}

		EntityProperties itemProps;
		auto propIt = meshPropsByUid.find(child.getEntityID());
		if (propIt != meshPropsByUid.end()) {
			itemProps = std::move(propIt->second);
		}

		if (m_application != nullptr && m_application->getModelComponent() != nullptr) {
			if (auto* matProp = dynamic_cast<EntityPropertiesEntityList*>(itemProps.getProperty("Material"))) {
				const std::string resolvedMat = m_application->getModelComponent()->getCurrentMaterialName(matProp);
				if (!resolvedMat.empty()) {
					_snapshot.resolvedMaterialByRelName[relName] = resolvedMat;
				}
			}
		}

		_snapshot.meshItemPropertiesByRelName[relName] = std::move(itemProps);
	}

	// 2. Geometry items under Geometry/ (captures Palace properties attached directly to CAD shapes)
	std::list<ot::EntityInformation> geomChildren;
	ot::ModelServiceAPI::getEntityChildInformation("Geometry", geomChildren, true);

	std::map<ot::UID, EntityProperties> geomPropsByUid;
	ot::ModelServiceAPI::getEntityProperties("Geometry", true, "", geomPropsByUid);

	const std::string geomPrefix = "Geometry/";
	for (const auto& geom : geomChildren) {
		if (geom.getEntityType() == "EntityFaceAnnotation") {
			if (auto it = geomPropsByUid.find(geom.getEntityID()); it != geomPropsByUid.end()) {
				_snapshot.faceAnnotationPropertiesByName[geom.getEntityName()] = it->second;
			}
			continue;
		}
		if (geom.getEntityType() != "EntityGeometry") {
			continue;
		}
		const std::string relName = stripLeadingFolderPrefix(geom.getEntityName(), geomPrefix);
		if (relName.empty()) {
			continue;
		}
		if (auto it = geomPropsByUid.find(geom.getEntityID()); it != geomPropsByUid.end()) {
			_snapshot.geometryPropertiesByRelName[relName] = std::move(it->second);
		}
	}

	// 3. Any EntityFaceAnnotation entities located outside Geometry/ (e.g. Annotations/)
	const std::list<ot::UID> annotationIds = ot::ModelServiceAPI::getIDsOfFolderItemsOfType("", "EntityFaceAnnotation", true);
	if (!annotationIds.empty()) {
		std::list<ot::EntityInformation> annInfos;
		ot::ModelServiceAPI::getEntityInformation(annotationIds, annInfos);
		for (const auto& annInfo : annInfos) {
			if (_snapshot.faceAnnotationPropertiesByName.count(annInfo.getEntityName()) != 0) {
				continue;
			}
			std::map<ot::UID, EntityProperties> singleAnnProps;
			ot::ModelServiceAPI::getEntityProperties(annInfo.getEntityID(), false, "", singleAnnProps);
			if (auto it = singleAnnProps.find(annInfo.getEntityID()); it != singleAnnProps.end()) {
				_snapshot.faceAnnotationPropertiesByName[annInfo.getEntityName()] = std::move(it->second);
			}
		}
	}
}

PalaceModelSnapshot PalaceLauncher::extractModelSnapshotFromDatabase(
	EntityBase* _solverEntity,
	const std::list<ot::EntityInformation>& _meshInfo,
	const fs::path& _localWorkDir
) {
	if (_solverEntity == nullptr) {
		throw std::invalid_argument("PalaceLauncher::extractModelSnapshotFromDatabase: Solver entity is null.");
	}

	PalaceModelSnapshot snapshot;
	snapshot.solverName = _solverEntity->getName();
	mergeOverlayProperties(_solverEntity->getProperties(), snapshot.solverProperties);

	// 1. Project length & conductivity units from MongoDB ("Units" -> EntityUnits)
	ot::EntityInformation unitsInfo;
	std::unique_ptr<EntityBase> rawUnits;
	if (ot::ModelServiceAPI::getEntityInformation("Units", unitsInfo)) {
		rawUnits.reset(ot::EntityAPI::readEntityFromEntityIDandVersion(unitsInfo.getEntityID(), unitsInfo.getEntityVersion()));
	}
	auto* unitsEntity = dynamic_cast<EntityUnits*>(rawUnits.get());
	snapshot.metersPerUnit = (unitsEntity != nullptr) ? unitsEntity->getScaleToSIDimension() : 0.0;
	if (snapshot.metersPerUnit <= 0.0) {
		throw std::runtime_error("Unable to determine the project length unit from MongoDB ('Units' entity).");
	}
	snapshot.dimensionUnitName = unitsEntity->getDimensionUnit();
	const double condScale = unitsEntity->getScaleToSIConductivity();
	snapshot.conductivityScaleToSI = (condScale > 0.0) ? condScale : 1.0;
	rawUnits.reset();

	// 2. Resolve selected tetrahedral mesh, ensure it is up to date, and extract model.msh from MongoDB
	const PalaceExecutionOptions execOpts = parseExecutionOptions(snapshot.solverProperties);
	snapshot.meshName = resolveSelectedMeshName(execOpts, _meshInfo);

	if (m_application != nullptr && m_application->getModelComponent() != nullptr) {
		m_application->getModelComponent()->updateTetMesh(snapshot.meshName);
	}

	ot::UID meshDataID = 0;
	snapshot.localMeshFile = extractGmshMeshToDisk(snapshot.meshName, _localWorkDir, meshDataID, snapshot.meshDataName);
	if (GmshMeshInspector::normalizeMsh42To41(snapshot.localMeshFile)) {
		OT_LOG_I("Normalized Gmsh MSH 4.2 mesh to MSH 4.1 for AWS Palace compatibility.");
	}
	snapshot.meshInfo = GmshMeshInspector::inspectFile(snapshot.localMeshFile);
	if (snapshot.meshInfo.versionString != "2.2" && snapshot.meshInfo.versionString != "4.1") {
		throw std::runtime_error(
			"Unsupported Gmsh MSH format version '" + snapshot.meshInfo.versionString +
			"' (AWS Palace requires MSH 2.2 or 4.1). Please regenerate the tetrahedral mesh."
		);
	}

	// 3. Load Materials, Mesh Items, Geometry Items, and Face Annotations from MongoDB
	loadMaterialsFromDatabase(snapshot);
	loadMeshAndGeometryPropertiesFromDatabase(meshDataID, snapshot);

	return snapshot;
}

PalacePreparedRun PalaceLauncher::prepareSimulationInputs(
	EntityBase* _solverEntity,
	const std::list<ot::EntityInformation>& _meshInfo,
	const fs::path& _localWorkDir,
	const std::string& _linuxMeshPath,
	const std::string& _linuxOutputDir
) {
	const PalaceModelSnapshot snapshot = extractModelSnapshotFromDatabase(_solverEntity, _meshInfo, _localWorkDir);
	PalacePreparedRun prepared = buildPreparedConfig(snapshot, _linuxMeshPath, _linuxOutputDir);

	fs::create_directories(_localWorkDir);
	prepared.configFilePath = _localWorkDir / "config.json";
	PalaceConfigBuilder::writeConfigFile(prepared.config, prepared.configFilePath);

	return prepared;
}

std::wstring PalaceLauncher::buildPalaceWslCommand(
	const std::string& _linuxWorkDir,
	const std::string& _palaceBinaryPath,
	int _mpiProcesses,
	const std::string& _linuxConfigPath,
	bool _dryRun
) {
	const int ranks = std::max(1, _mpiProcesses);
	const std::string quotedDir = WslPathMapper::quotePosixShellArg(_linuxWorkDir);
	const std::string quotedBin = WslPathMapper::quotePosixShellArg(_palaceBinaryPath);
	const std::string quotedCfg = WslPathMapper::quotePosixShellArg(_linuxConfigPath);
	const std::string dryFlag = _dryRun ? " --dry-run" : "";

	std::ostringstream inner;
	inner << "cd " << quotedDir
	      << " && (command -v stdbuf >/dev/null 2>&1 && exec stdbuf -oL -eL "
	      << quotedBin << " -np " << ranks << dryFlag << " " << quotedCfg
	      << " || exec " << quotedBin << " -np " << ranks << dryFlag << " " << quotedCfg << ")";

	const std::string bashCmd = "bash -lc " + WslPathMapper::quotePosixShellArg(inner.str());
	return utf8ToWideSimple(bashCmd);
}

PalaceExecutionResult PalaceLauncher::executePreparedRun(
	const ResolvedPalaceEnvironment& _env,
	const StagingWorkspace& _workspace,
	const PalacePreparedRun& _prepared,
	const PalaceRunCallbacks& _callbacks,
	bool _dryRun
) {
	PalaceExecutionResult execResult;
	execResult.stagingPrepareMs = _workspace.prepareTimeMs;
	execResult.resolvedDistro = wideToUtf8Simple(_env.distro);
	execResult.resolvedBinary = _env.palaceBinaryPath;
	execResult.stagingWinDir = _workspace.winWorkDir;
	execResult.postproWinDir = _workspace.winWorkDir / "postpro";

	const std::string linuxConfigPath = _workspace.linuxWorkDir + "/config.json";
	const std::wstring wslCmd = buildPalaceWslCommand(
		_workspace.linuxWorkDir,
		_env.palaceBinaryPath,
		_prepared.execution.mpiProcesses,
		linuxConfigPath,
		_dryRun
	);
	const std::string cancelCmdUtf8 = "bash -c " + WslPathMapper::quotePosixShellArg(
		"pkill -f " + WslPathMapper::quotePosixShellArg(linuxConfigPath) + " >/dev/null 2>&1 || true"
	);
	const std::wstring wslCancelCmd = utf8ToWideSimple(cancelCmdUtf8);

	std::mutex callbackMutex;
	PalaceOutputFilter outputFilter(_prepared.execution.debugKeepFiles);
	PalaceProgressParser progressParser([&](const PalaceProgressUpdate& _update) {
		if (_callbacks.onProgress) {
			_callbacks.onProgress(_update.percent, _update.stageMessage);
		}
	});

	if (_callbacks.onProgress) {
		_callbacks.onProgress(2, "Starting AWS Palace in WSL2...");
	}

	WslProcessRunner runner(_env.distro);
	const ProcessResult procRes = runner.runWslCommand(
		wslCmd,
		[&](const std::string& _chunk) {
			std::lock_guard<std::mutex> lock(callbackMutex);
			execResult.rawConsoleLog += _chunk;
			progressParser.feedChunk(_chunk);
			if (_callbacks.onUiMessage) {
				const std::string filtered = outputFilter.filterChunk(_chunk);
				if (!filtered.empty()) {
					_callbacks.onUiMessage(filtered);
				}
			}
		},
		[&](const std::string& _chunk) {
			std::lock_guard<std::mutex> lock(callbackMutex);
			execResult.rawConsoleLog += _chunk;
			if (_callbacks.onUiMessage) {
				const std::string filtered = outputFilter.filterChunk(_chunk);
				if (!filtered.empty()) {
					_callbacks.onUiMessage(filtered);
				}
			}
		},
		wslCancelCmd
	);

	{
		std::lock_guard<std::mutex> lock(callbackMutex);
		progressParser.flush();
		if (_callbacks.onUiMessage) {
			const std::string tail = outputFilter.flush();
			if (!tail.empty()) {
				_callbacks.onUiMessage(tail);
			}
		}
	}

	execResult.success = procRes.success;
	execResult.cancelled = procRes.cancelled;
	execResult.exitCode = procRes.exitCode;
	execResult.solverDurationMs = procRes.durationMs;

	if (execResult.success) {
		if (!_dryRun) {
			execResult.resultSummary = summarizePostproDirectory(execResult.postproWinDir);
		}
		if (_callbacks.onProgress) {
			_callbacks.onProgress(100, "AWS Palace finished");
		}
	} else {
		execResult.errorMessage = execResult.cancelled
			? "AWS Palace execution was cancelled."
			: ("AWS Palace exited with code " + std::to_string(execResult.exitCode) + ".");
	}

	return execResult;
}

PalaceExecutionResult PalaceLauncher::runSolver(
	EntityBase* _solverEntity,
	const std::list<ot::EntityInformation>& _meshInfo,
	const PalaceRunCallbacks& _callbacks
) {
	PalaceExecutionResult result;
	auto emitUi = [&](const std::string& _msg) {
		result.rawConsoleLog += _msg;
		if (_callbacks.onUiMessage) {
			_callbacks.onUiMessage(_msg);
		}
	};

	if (_solverEntity == nullptr) {
		result.errorMessage = "Solver entity pointer is null.";
		return result;
	}

	const PalaceExecutionOptions execOpts = parseExecutionOptions(_solverEntity->getProperties());

	// 1. Resolve WSL2 distribution and AWS Palace binary automatically (or via explicit settings)
	if (_callbacks.onProgress) {
		_callbacks.onProgress(1, "Detecting WSL2 and AWS Palace...");
	}
	const ResolvedPalaceEnvironment env = WslProcessRunner::resolvePalaceEnvironment(
		execOpts.wslDistribution,
		execOpts.palaceBinaryPath
	);
	if (!env.found) {
		result.errorMessage = "Failed to detect AWS Palace inside WSL2: " + env.diagnosticMessage;
		return result;
	}

	result.resolvedDistro = wideToUtf8Simple(env.distro);
	result.resolvedBinary = env.palaceBinaryPath;

	// 2. Prepare staging workspace (Native VHDX /var/tmp or Shared Host /mnt/<drive>)
	const StagingWorkspace ws = WslPathMapper::prepareStagingDir(env.distro, execOpts.stagingMode);
	result.stagingWinDir = ws.winWorkDir;
	result.postproWinDir = ws.winWorkDir / "postpro";
	result.stagingPrepareMs = ws.prepareTimeMs;

	auto cleanupStaging = [&]() {
		if (execOpts.debugKeepFiles) {
			emitUi("\nWARNING: Temporary WSL2 staging folder kept for debugging: " + ws.winWorkDir.string() + "\n");
			return;
		}
		if (const std::error_code ec = WslPathMapper::removeStagingDir(ws.winWorkDir)) {
			emitUi(
				"\nWARNING: Unable to remove temporary staging directory '" + ws.winWorkDir.string() +
				"' (" + std::to_string(ec.value()) + ": " + ec.message() + ").\n"
			);
		}
	};

	try {
		const std::string linuxMeshPath = ws.linuxWorkDir + "/model.msh";
		const std::string linuxPostproDir = ws.linuxWorkDir + "/postpro";

		if (_callbacks.onProgress) {
			_callbacks.onProgress(3, "Extracting mesh, materials & boundaries from MongoDB...");
		}

		const PalacePreparedRun prepared = prepareSimulationInputs(
			_solverEntity,
			_meshInfo,
			ws.winWorkDir,
			linuxMeshPath,
			linuxPostproDir
		);

		std::ostringstream header;
		header << "WSL2 Distribution : " << result.resolvedDistro << "\n"
		       << "AWS Palace Binary : " << result.resolvedBinary << "\n"
		       << "Staging Mode      : "
		       << (execOpts.stagingMode == StagingMode::NativeVhdx ? "Native VHDX (/var/tmp)" : "Shared Host (/mnt)")
		       << " (" << std::fixed << std::setprecision(1) << ws.prepareTimeMs << " ms)\n"
		       << "Problem Type      : " << PalaceConfigBuilder::problemTypeToString(prepared.config.problemType)
		       << " (Order p=" << prepared.config.order << ", Mesh q=" << prepared.detectedMeshOrder
		       << ", L0=" << std::scientific << std::setprecision(3) << prepared.config.l0Meters << " m)\n"
		       << "Execution         : " << execOpts.mpiProcesses << " MPI rank(s), Device=" << execOpts.device << "\n";
		for (const auto& warn : prepared.warnings) {
			header << "WARNING: " << warn << "\n";
		}
		header << "\n";
		emitUi(header.str());

		const std::string prefixLog = result.rawConsoleLog;
		PalaceExecutionResult runRes = executePreparedRun(env, ws, prepared, _callbacks, false);
		runRes.rawConsoleLog = prefixLog + runRes.rawConsoleLog;

		std::ostringstream timingFooter;
		timingFooter << "\nSolver runtime    : " << std::fixed << std::setprecision(2)
		             << (runRes.solverDurationMs / 1000.0) << " s (exit code " << runRes.exitCode << ")\n";
		if (!runRes.resultSummary.empty()) {
			timingFooter << runRes.resultSummary;
		}
		const std::string footerText = timingFooter.str();
		runRes.rawConsoleLog += footerText;
		if (_callbacks.onUiMessage) {
			_callbacks.onUiMessage(footerText);
		}

		if (runRes.success && _callbacks.onBeforeCleanup) {
			_callbacks.onBeforeCleanup(prepared, runRes);
		}

		result = std::move(runRes);
	} catch (const std::exception& _e) {
		result.success = false;
		result.errorMessage = _e.what();
	} catch (const std::string& _e) {
		result.success = false;
		result.errorMessage = _e;
	} catch (...) {
		result.success = false;
		result.errorMessage = "Unknown error during AWS Palace preparation or execution.";
	}

	cleanupStaging();
	return result;
}
