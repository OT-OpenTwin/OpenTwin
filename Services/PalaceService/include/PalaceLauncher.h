// @otlicense
// File: PalaceLauncher.h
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

#include "GmshMeshInspector.h"
#include "PalaceConfigBuilder.h"
#include "PalaceProgressParser.h"
#include "WslPathMapper.h"
#include "WslProcessRunner.h"

// OpenTwin headers
#include "OTCore/CoreTypes.h"
#include "OTModelEntities/EntityInformation.h"
#include "OTModelEntities/Properties/EntityProperties.h"

// C++ headers
#include <filesystem>
#include <functional>
#include <list>
#include <map>
#include <string>
#include <vector>

class Application;
class EntityBase;

/**
 * @brief Execution and WSL2 staging parameters extracted from an EntitySolverPalace instance.
 */
struct PalaceExecutionOptions {
	std::string wslDistribution = "Auto";
	std::string palaceBinaryPath = "auto";
	int mpiProcesses = 2;
	std::string device = "CPU";
	StagingMode stagingMode = StagingMode::NativeVhdx;
	bool debugKeepFiles = false;
	std::string meshEntityName;
	ot::UID meshEntityID = 0;
};

/**
 * @brief In-memory snapshot of all OpenTwin MongoDB project entities required to synthesize
 *        a self-contained AWS Palace run (mesh, units, materials, and boundary/port properties).
 */
struct PalaceModelSnapshot {
	std::string solverName;
	EntityProperties solverProperties;

	double metersPerUnit = 1.0;          ///< Model.L0 scale from EntityUnits::getScaleToSIDimension()
	std::string dimensionUnitName = "m"; ///< Project length unit symbol (e.g. "mm", "m")
	double conductivityScaleToSI = 1.0;  ///< Scale factor to S/m from EntityUnits::getScaleToSIConductivity()

	std::string meshName;                ///< Selected mesh container (e.g. "Meshes/Tet 1")
	std::string meshDataName;            ///< Mesh data child entity (e.g. "Meshes/Tet 1/Mesh")
	std::filesystem::path localMeshFile; ///< Extracted binary Gmsh file (model.msh)
	GmshMeshInfo meshInfo;               ///< Parsed Gmsh metadata and $PhysicalNames groups

	/// Properties of <MeshName>/Mesh/<RelName> keyed by relative shape name <RelName>.
	std::map<std::string, EntityProperties> meshItemPropertiesByRelName;

	/// Optional pre-resolved material entity names (via ModelComponent::getCurrentMaterialName) keyed by <RelName>.
	std::map<std::string, std::string> resolvedMaterialByRelName;

	/// Properties of Geometry/<RelName> keyed by relative shape name <RelName>.
	std::map<std::string, EntityProperties> geometryPropertiesByRelName;

	/// Properties of EntityFaceAnnotation items keyed by full annotation entity name.
	std::map<std::string, EntityProperties> faceAnnotationPropertiesByName;

	/// Properties of EntityMaterial items under Materials/ keyed by full material entity name.
	std::map<std::string, EntityProperties> materialPropertiesByName;
};

/**
 * @brief Validated configuration, execution settings, and diagnostics ready for WSL2 staging.
 */
struct PalacePreparedRun {
	PalaceExecutionOptions execution;
	PalaceConfig config;
	std::filesystem::path meshFilePath;
	std::filesystem::path configFilePath;
	int detectedMeshOrder = 1;
	std::vector<std::string> warnings;
};

/**
 * @brief Line-buffered output filter for OpenTwin's UI output window.
 *
 * Suppresses low-level OpenMPI/MCA transport noise and repetitive solver banner clutter
 * while preserving milestones, mesh/DOF statistics, iterations, timings, warnings, and errors.
 * When verboseDebugMode is enabled, all lines pass through unfiltered.
 */
class PalaceOutputFilter {
public:
	explicit PalaceOutputFilter(bool _verboseDebugMode = false);

	/**
	 * @brief Consumes an arbitrary StdOut/StdErr chunk and returns the filtered text ready for UI display.
	 */
	std::string filterChunk(const std::string& _chunk);

	/**
	 * @brief Flushes any remaining unterminated line at process exit.
	 */
	std::string flush();

	static bool shouldEmitLine(const std::string& _line, bool _verboseDebugMode);

private:
	bool m_verboseDebugMode = false;
	std::string m_pendingLine;
};

/**
 * @brief Complete outcome and telemetry of an AWS Palace WSL2 execution run.
 */
struct PalaceExecutionResult {
	bool success = false;
	bool cancelled = false;
	int exitCode = -1;
	double stagingPrepareMs = 0.0;
	double solverDurationMs = 0.0;
	std::string resolvedDistro;
	std::string resolvedBinary;
	std::filesystem::path stagingWinDir;
	std::filesystem::path postproWinDir;
	std::string rawConsoleLog;
	std::string resultSummary;
	std::string errorMessage;
};

/**
 * @brief Callbacks invoked from the WSL2 runner threads during execution.
 */
struct PalaceRunCallbacks {
	std::function<void(const std::string&)> onUiMessage;
	std::function<void(int, const std::string&)> onProgress;
	std::function<void(const PalacePreparedRun&, const PalaceExecutionResult&)> onBeforeCleanup;
};

/**
 * @brief Extracts OpenTwin project entities (EntityUnits, EntityMeshTetData, EntityMaterial,
 *        and Palace boundary/port/terminal properties) from MongoDB, builds validated AWS Palace
 *        configuration files (Schema 2-2-0), and orchestrates asynchronous WSL2 execution.
 */
class PalaceLauncher {
public:
	explicit PalaceLauncher(Application* _application = nullptr);
	~PalaceLauncher() = default;

	/**
	 * @brief Extracts WSL2 and parallel execution options from EntitySolverPalace properties.
	 */
	static PalaceExecutionOptions parseExecutionOptions(const EntityProperties& _solverProperties);

	/**
	 * @brief Infers the geometric polynomial order (1, 2, or 3) of a Gmsh mesh from its element type histogram.
	 */
	static int detectMeshElementOrder(const GmshMeshInfo& _meshInfo);

	/**
	 * @brief Builds the unbuffered POSIX shell command (using stdbuf -oL -eL with fallback)
	 *        to launch AWS Palace inside WSL2.
	 */
	static std::wstring buildPalaceWslCommand(
		const std::string& _linuxWorkDir,
		const std::string& _palaceBinaryPath,
		int _mpiProcesses,
		const std::string& _linuxConfigPath,
		bool _dryRun = false
	);

	/**
	 * @brief Deterministically maps an extracted OpenTwin project snapshot and parsed Gmsh physical groups
	 *        into a validated PalaceConfig structure.
	 *
	 * @throws std::runtime_error or std::invalid_argument on missing units, unassigned materials,
	 *         unresolvable Gmsh physical groups, or missing required excitations/terminals.
	 */
	static PalacePreparedRun buildPreparedConfig(
		const PalaceModelSnapshot& _snapshot,
		const std::string& _linuxMeshPath,
		const std::string& _linuxOutputDir
	);

	/**
	 * @brief Queries OpenTwin's MongoDB project database for Units, Tetrahedral Mesh binary data,
	 *        Materials, Mesh Items, Geometry Items, and Face Annotations, writing model.msh to _localWorkDir.
	 */
	PalaceModelSnapshot extractModelSnapshotFromDatabase(
		EntityBase* _solverEntity,
		const std::list<ot::EntityInformation>& _meshInfo,
		const std::filesystem::path& _localWorkDir
	);

	/**
	 * @brief Extracts all inputs from MongoDB into _localWorkDir, builds the PalaceConfig,
	 *        and writes config.json into _localWorkDir.
	 */
	PalacePreparedRun prepareSimulationInputs(
		EntityBase* _solverEntity,
		const std::list<ot::EntityInformation>& _meshInfo,
		const std::filesystem::path& _localWorkDir,
		const std::string& _linuxMeshPath,
		const std::string& _linuxOutputDir
	);

	/**
	 * @brief Executes an already prepared staging workspace inside WSL2 with live log filtering
	 *        and PalaceProgressParser telemetry (does not delete the staging directory).
	 */
	static PalaceExecutionResult executePreparedRun(
		const ResolvedPalaceEnvironment& _env,
		const StagingWorkspace& _workspace,
		const PalacePreparedRun& _prepared,
		const PalaceRunCallbacks& _callbacks = {},
		bool _dryRun = false
	);

	/**
	 * @brief End-to-end execution of an OpenTwin EntitySolverPalace: resolves WSL2/Palace,
	 *        stages MongoDB inputs (Native VHDX /var/tmp or 9P), streams filtered UI progress,
	 *        summarizes CSV/VTU outputs, and cleans up temporary directories (unless Debug=true).
	 */
	PalaceExecutionResult runSolver(
		EntityBase* _solverEntity,
		const std::list<ot::EntityInformation>& _meshInfo,
		const PalaceRunCallbacks& _callbacks = {}
	);

private:
	std::string resolveSelectedMeshName(
		const PalaceExecutionOptions& _execOptions,
		const std::list<ot::EntityInformation>& _meshInfo
	) const;

	std::filesystem::path extractGmshMeshToDisk(
		const std::string& _meshName,
		const std::filesystem::path& _localWorkDir,
		ot::UID& _outMeshDataID,
		std::string& _outMeshDataName
	) const;

	void loadMaterialsFromDatabase(PalaceModelSnapshot& _snapshot) const;
	void loadMeshAndGeometryPropertiesFromDatabase(ot::UID _meshDataID, PalaceModelSnapshot& _snapshot) const;

	Application* m_application = nullptr;
};
