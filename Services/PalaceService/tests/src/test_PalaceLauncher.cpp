// @otlicense
// File: test_PalaceLauncher.cpp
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
#include "WslProcessRunner.h"

#include "OTModelEntities/EntityMaterial.h"
#include "OTModelEntities/EntitySolverPalace.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <stdexcept>

namespace {

EntityProperties makeSolverProperties(const std::string& _problemType) {
	EntitySolverPalace solver(1, nullptr, nullptr, nullptr);
	std::string meshFolder = "Meshes";
	ot::UID meshFolderId = 10;
	std::string meshName = "Meshes/Tet 1";
	ot::UID meshId = 20;
	solver.createProperties(meshFolder, meshFolderId, meshName, meshId);

	if (auto* pt = dynamic_cast<EntityPropertiesSelection*>(solver.getProperties().getProperty("Problem type", "General"))) {
		pt->setValue(_problemType);
	}
	solver.updateFromProperties();
	return solver.getProperties();
}

EntityProperties makeMaterialProperties(const std::string& _matType, double _epsR, double _muR, double _conductivity = 0.0) {
	EntityMaterial mat(2, nullptr, nullptr, nullptr);
	mat.createProperties();
	if (auto* typeProp = dynamic_cast<EntityPropertiesSelection*>(mat.getProperties().getProperty("Material type", "General"))) {
		typeProp->setValue(_matType);
	}
	if (auto* epsProp = dynamic_cast<EntityPropertiesDouble*>(mat.getProperties().getProperty("Permittivity (relative)", "Electromagnetic"))) {
		epsProp->setValue(_epsR);
	}
	if (auto* muProp = dynamic_cast<EntityPropertiesDouble*>(mat.getProperties().getProperty("Permeability (relative)", "Electromagnetic"))) {
		muProp->setValue(_muR);
	}
	if (auto* condProp = dynamic_cast<EntityPropertiesDouble*>(mat.getProperties().getProperty("Conductivity", "Electromagnetic"))) {
		condProp->setValue(_conductivity);
	}
	return mat.getProperties();
}

EntityProperties makeMeshItemWithMaterial(const std::string& _materialName) {
	EntityProperties props;
	EntityPropertiesEntityList::createProperty("Solver", "Material", "Materials", 100, _materialName, 101, "", props);
	return props;
}

PhysicalGroupInfo makeGroup(int _dim, int _tag, const std::string& _raw, const std::string& _clean, PhysicalGroupKind _kind) {
	PhysicalGroupInfo g;
	g.dimension = _dim;
	g.tag = _tag;
	g.rawName = _raw;
	g.cleanName = _clean;
	g.kind = _kind;
	return g;
}

} // namespace

TEST(PalaceLauncherTest, BuildsEigenmodeConfigWithUnitsMaterialsAndExteriorBoundary) {
	PalaceModelSnapshot snap;
	snap.solverName = "Solvers/Palace1";
	snap.solverProperties = makeSolverProperties("Eigenmode");
	snap.metersPerUnit = 1.0e-3; // mm -> 0.001 m
	snap.dimensionUnitName = "mm";
	snap.meshName = "Meshes/Tet 1";
	snap.meshDataName = "Meshes/Tet 1/Mesh";

	snap.meshInfo.stats.tetrahedra = 120;
	snap.meshInfo.stats.countsByGmshType[11] = 120; // Tet10 (order 2)
	snap.meshInfo.physicalGroups = {
		makeGroup(3, 1, "*Cavity", "Cavity", PhysicalGroupKind::Volume),
		makeGroup(3, 2, "*Post", "Post", PhysicalGroupKind::Volume),
		makeGroup(2, 10, "#Cavity", "Cavity", PhysicalGroupKind::Surface),
		makeGroup(2, 11, "#Post", "Post", PhysicalGroupKind::Surface),
		makeGroup(2, 12, "$BOUNDARY", "$BOUNDARY", PhysicalGroupKind::ExteriorBoundary)
	};

	snap.materialPropertiesByName["Materials/Teflon"] = makeMaterialProperties("Volumetric", 2.08, 1.0, 0.0);
	snap.materialPropertiesByName["Materials/PEC"] = makeMaterialProperties("PEC", 1.0, 1.0, 0.0);

	snap.meshItemPropertiesByRelName["Cavity"] = makeMeshItemWithMaterial("Materials/Teflon");
	snap.meshItemPropertiesByRelName["Post"] = makeMeshItemWithMaterial("Materials/PEC");

	const PalacePreparedRun run = PalaceLauncher::buildPreparedConfig(snap, "/var/tmp/run1/model.msh", "/var/tmp/run1/postpro");

	EXPECT_EQ(run.detectedMeshOrder, 2);
	EXPECT_EQ(run.execution.wslDistribution, "Auto");
	EXPECT_EQ(run.execution.palaceBinaryPath, "auto");
	EXPECT_EQ(run.execution.stagingMode, StagingMode::NativeVhdx);
	EXPECT_EQ(run.config.problemType, PalaceProblemType::Eigenmode);
	EXPECT_DOUBLE_EQ(run.config.l0Meters, 1.0e-3);

	ASSERT_EQ(run.config.materials.size(), 1u);
	EXPECT_EQ(run.config.materials[0].attributes, (std::vector<int>{ 1 }));
	EXPECT_DOUBLE_EQ(run.config.materials[0].permittivity, 2.08);

	// PEC solid (#Post -> 11) and exterior $BOUNDARY (12) must both be in Boundaries.PEC
	EXPECT_EQ(run.config.pecAttributes, (std::vector<int>{ 11, 12 }));

	const std::string json = PalaceConfigBuilder::buildJson(run.config);
	EXPECT_NE(json.find("\"Type\": \"Eigenmode\""), std::string::npos);
	EXPECT_NE(json.find("\"L0\": 0.001"), std::string::npos);
	EXPECT_NE(json.find("\"Attributes\": [11, 12]"), std::string::npos);
}

TEST(PalaceLauncherTest, BuildsDrivenConfigWithFaceAnnotationPortsAndAbsorbingBackground) {
	PalaceModelSnapshot snap;
	snap.solverName = "Solvers/Palace2";
	snap.solverProperties = makeSolverProperties("Driven");
	snap.metersPerUnit = 1.0e-2; // cm
	snap.conductivityScaleToSI = 1.0e6; // MS/m -> S/m
	snap.meshName = "Meshes/Tet 1";
	snap.meshDataName = "Meshes/Tet 1/Mesh";

	snap.meshInfo.stats.tetrahedra = 500;
	snap.meshInfo.stats.countsByGmshType[4] = 500; // Tet4 (order 1)
	snap.meshInfo.physicalGroups = {
		makeGroup(3, 1, "*Background", "Background", PhysicalGroupKind::Volume),
		makeGroup(3, 2, "*Substrate", "Substrate", PhysicalGroupKind::Volume),
		makeGroup(2, 20, "%Annotations/Port1", "Annotations/Port1", PhysicalGroupKind::Annotation),
		makeGroup(2, 21, "%Annotations/Port2", "Annotations/Port2", PhysicalGroupKind::Annotation),
		makeGroup(2, 30, "$BOUNDARY", "$BOUNDARY", PhysicalGroupKind::ExteriorBoundary)
	};

	snap.materialPropertiesByName["Materials/Air"] = makeMaterialProperties("Volumetric", 1.0, 1.0, 0.0);
	snap.materialPropertiesByName["Materials/LossyDielectric"] = makeMaterialProperties("Volumetric", 4.4, 1.0, 0.002);

	snap.meshItemPropertiesByRelName["Background"] = makeMeshItemWithMaterial("Materials/Air");
	snap.meshItemPropertiesByRelName["Substrate"] = makeMeshItemWithMaterial("Materials/LossyDielectric");

	// Attach Lumped Port definitions to two EntityFaceAnnotations
	EntityProperties port1Props;
	EntityPropertiesInteger::createProperty("Palace Lumped Port", "Port Index", 1, 1, 1000, "Palace", port1Props);
	EntityPropertiesDouble::createProperty("Palace Lumped Port", "Port Resistance (Ohm)", 50.0, "Palace", port1Props);
	EntityPropertiesBoolean::createProperty("Palace Lumped Port", "Port Excitation", true, "Palace", port1Props);
	EntityPropertiesSelection::createProperty("Palace Lumped Port", "Port Direction", { "+X", "+Z", "+R" }, "+Z", "Palace", port1Props);
	snap.faceAnnotationPropertiesByName["Annotations/Port1"] = std::move(port1Props);

	EntityProperties port2Props;
	EntityPropertiesInteger::createProperty("Palace Lumped Port", "Port Index", 2, 1, 1000, "Palace", port2Props);
	EntityPropertiesDouble::createProperty("Palace Lumped Port", "Port Resistance (Ohm)", 75.0, "Palace", port2Props);
	EntityPropertiesBoolean::createProperty("Palace Lumped Port", "Port Excitation", false, "Palace", port2Props);
	EntityPropertiesSelection::createProperty("Palace Lumped Port", "Port Direction", { "+X", "+Z", "+R" }, "+Z", "Palace", port2Props);
	snap.faceAnnotationPropertiesByName["Annotations/Port2"] = std::move(port2Props);

	const PalacePreparedRun run = PalaceLauncher::buildPreparedConfig(snap, "/var/tmp/run2/model.msh", "/var/tmp/run2/postpro");

	EXPECT_EQ(run.config.problemType, PalaceProblemType::Driven);
	ASSERT_EQ(run.config.materials.size(), 2u);
	// Check SI-scaled conductivity (0.002 * 1e6 = 2000 S/m) on LossyDielectric
	bool foundLossy = false;
	for (const auto& mat : run.config.materials) {
		if (mat.attributes == std::vector<int>{ 2 }) {
			foundLossy = true;
			EXPECT_DOUBLE_EQ(mat.permittivity, 4.4);
			ASSERT_TRUE(mat.conductivity.has_value());
			EXPECT_DOUBLE_EQ(*mat.conductivity, 2000.0);
		}
	}
	EXPECT_TRUE(foundLossy);

	ASSERT_EQ(run.config.lumpedPorts.size(), 2u);
	EXPECT_EQ(run.config.lumpedPorts[0].index, 1);
	EXPECT_TRUE(run.config.lumpedPorts[0].excitation);
	EXPECT_DOUBLE_EQ(run.config.lumpedPorts[0].resistanceOhm, 50.0);
	ASSERT_EQ(run.config.lumpedPorts[0].elements.size(), 1u);
	EXPECT_EQ(run.config.lumpedPorts[0].elements[0].attributes, (std::vector<int>{ 20 }));
	EXPECT_EQ(run.config.lumpedPorts[0].elements[0].direction, "+Z");

	EXPECT_EQ(run.config.lumpedPorts[1].index, 2);
	EXPECT_FALSE(run.config.lumpedPorts[1].excitation);
	EXPECT_DOUBLE_EQ(run.config.lumpedPorts[1].resistanceOhm, 75.0);

	// Presence of *Background volume maps $BOUNDARY (30) to Absorbing
	EXPECT_EQ(run.config.absorbingAttributes, (std::vector<int>{ 30 }));
	EXPECT_TRUE(run.config.pecAttributes.empty());
}

TEST(PalaceLauncherTest, BuildsElectrostaticConfigWithoutDuplicatingActivePecTerminalsIntoGround) {
	PalaceModelSnapshot snap;
	snap.solverName = "Solvers/Palace3";
	snap.solverProperties = makeSolverProperties("Electrostatics");
	snap.metersPerUnit = 1.0;
	snap.meshName = "Meshes/Tet 1";
	snap.meshDataName = "Meshes/Tet 1/Mesh";

	snap.meshInfo.stats.tetrahedra = 300;
	snap.meshInfo.stats.countsByGmshType[4] = 300;
	snap.meshInfo.physicalGroups = {
		makeGroup(3, 1, "*Air", "Air", PhysicalGroupKind::Volume),
		makeGroup(3, 2, "*Sphere1", "Sphere1", PhysicalGroupKind::Volume),
		makeGroup(3, 3, "*Sphere2", "Sphere2", PhysicalGroupKind::Volume),
		makeGroup(3, 4, "*Shield", "Shield", PhysicalGroupKind::Volume),
		makeGroup(2, 11, "#Sphere1", "Sphere1", PhysicalGroupKind::Surface),
		makeGroup(2, 12, "#Sphere2", "Sphere2", PhysicalGroupKind::Surface),
		makeGroup(2, 13, "#Shield", "Shield", PhysicalGroupKind::Surface),
		makeGroup(2, 14, "$BOUNDARY", "$BOUNDARY", PhysicalGroupKind::ExteriorBoundary)
	};

	snap.materialPropertiesByName["Materials/Vacuum"] = makeMaterialProperties("Volumetric", 1.0, 1.0, 0.0);
	snap.materialPropertiesByName["Materials/PEC"] = makeMaterialProperties("PEC", 1.0, 1.0, 0.0);

	snap.meshItemPropertiesByRelName["Air"] = makeMeshItemWithMaterial("Materials/Vacuum");
	snap.meshItemPropertiesByRelName["Sphere1"] = makeMeshItemWithMaterial("Materials/PEC");
	snap.meshItemPropertiesByRelName["Sphere2"] = makeMeshItemWithMaterial("Materials/PEC");
	snap.meshItemPropertiesByRelName["Shield"] = makeMeshItemWithMaterial("Materials/PEC");

	// Attach Terminal 1 on Geometry/Sphere1 (verifying Geometry fallback!) and Terminal 2 on MeshItem Sphere2
	EntityProperties geomSphere1;
	EntityPropertiesInteger::createProperty("Palace Electrostatic", "Terminal Index", 1, 1, 1000, "Palace", geomSphere1);
	EntityPropertiesBoolean::createProperty("Palace Electrostatic", "Ground", false, "Palace", geomSphere1);
	snap.geometryPropertiesByRelName["Sphere1"] = std::move(geomSphere1);

	EntityPropertiesInteger::createProperty("Palace Electrostatic", "Terminal Index", 2, 1, 1000, "Palace", snap.meshItemPropertiesByRelName["Sphere2"]);
	EntityPropertiesBoolean::createProperty("Palace Electrostatic", "Ground", false, "Palace", snap.meshItemPropertiesByRelName["Sphere2"]);

	const PalacePreparedRun run = PalaceLauncher::buildPreparedConfig(snap, "/var/tmp/run3/model.msh", "/var/tmp/run3/postpro");

	EXPECT_EQ(run.config.problemType, PalaceProblemType::Electrostatic);
	ASSERT_EQ(run.config.materials.size(), 1u);
	EXPECT_EQ(run.config.materials[0].attributes, (std::vector<int>{ 1 }));

	ASSERT_EQ(run.config.terminals.size(), 2u);
	EXPECT_EQ(run.config.terminals[0].index, 1);
	EXPECT_EQ(run.config.terminals[0].attributes, (std::vector<int>{ 11 }));
	EXPECT_EQ(run.config.terminals[1].index, 2);
	EXPECT_EQ(run.config.terminals[1].attributes, (std::vector<int>{ 12 }));

	// Only un-terminalized PEC body (#Shield -> 13) becomes Ground; #Sphere1 (11) and #Sphere2 (12) must NOT be in Ground
	EXPECT_EQ(run.config.groundAttributes, (std::vector<int>{ 13 }));
	EXPECT_TRUE(run.config.pecAttributes.empty());
}

TEST(PalaceLauncherTest, RejectsInvalidSnapshotsWithActionableErrors) {
	PalaceModelSnapshot badUnits;
	badUnits.solverProperties = makeSolverProperties("Eigenmode");
	badUnits.metersPerUnit = 0.0;
	EXPECT_THROW(PalaceLauncher::buildPreparedConfig(badUnits, "/var/tmp/m.msh", "/var/tmp/out"), std::runtime_error);

	PalaceModelSnapshot missingMat;
	missingMat.solverProperties = makeSolverProperties("Eigenmode");
	missingMat.metersPerUnit = 1.0;
	missingMat.meshItemPropertiesByRelName["Box1"] = makeMeshItemWithMaterial("");
	EXPECT_THROW(PalaceLauncher::buildPreparedConfig(missingMat, "/var/tmp/m.msh", "/var/tmp/out"), std::runtime_error);

	PalaceModelSnapshot drivenNoPorts;
	drivenNoPorts.solverProperties = makeSolverProperties("Driven");
	drivenNoPorts.metersPerUnit = 1.0;
	drivenNoPorts.meshInfo.stats.tetrahedra = 10;
	drivenNoPorts.meshInfo.physicalGroups = {
		makeGroup(3, 1, "*Box1", "Box1", PhysicalGroupKind::Volume),
		makeGroup(2, 2, "$BOUNDARY", "$BOUNDARY", PhysicalGroupKind::ExteriorBoundary)
	};
	drivenNoPorts.materialPropertiesByName["Materials/Air"] = makeMaterialProperties("Volumetric", 1.0, 1.0);
	drivenNoPorts.meshItemPropertiesByRelName["Box1"] = makeMeshItemWithMaterial("Materials/Air");
	EXPECT_THROW(PalaceLauncher::buildPreparedConfig(drivenNoPorts, "/var/tmp/m.msh", "/var/tmp/out"), std::runtime_error);

	PalaceModelSnapshot electroNoTerminals = drivenNoPorts;
	electroNoTerminals.solverProperties = makeSolverProperties("Electrostatics");
	EXPECT_THROW(PalaceLauncher::buildPreparedConfig(electroNoTerminals, "/var/tmp/m.msh", "/var/tmp/out"), std::runtime_error);
}

TEST(PalaceLauncherTest, FiltersNoisyMpiLinesWhilePreservingMilestonesAndErrors) {
	PalaceOutputFilter filtered(false);
	std::string out;
	out += filtered.filterChunk("__________\nWARNING: Open MPI failed to open CMA transport\n");
	out += filtered.filterChunk("It 1/5, f = 2.0 G");
	out += filtered.filterChunk("Hz\nRead -1, expected 4096\n");
	out += filtered.filterChunk("ERROR: singular matrix detected\n");
	out += filtered.filterChunk("Elapsed Time Report");
	out += filtered.flush();

	EXPECT_EQ(out.find("Open MPI"), std::string::npos);
	EXPECT_EQ(out.find("Read -1, expected"), std::string::npos);
	EXPECT_EQ(out.find("__________"), std::string::npos);
	EXPECT_NE(out.find("It 1/5, f = 2.0 GHz"), std::string::npos);
	EXPECT_NE(out.find("ERROR: singular matrix detected"), std::string::npos);
	EXPECT_NE(out.find("Elapsed Time Report"), std::string::npos);

	PalaceOutputFilter verbose(true);
	const std::string raw = "WARNING: Open MPI test\nraw line\n";
	EXPECT_EQ(verbose.filterChunk(raw) + verbose.flush(), raw);
}

TEST(PalaceLauncherTest, BuildsUnbufferedStdbufWslCommand) {
	const std::wstring cmd = PalaceLauncher::buildPalaceWslCommand(
		"/var/tmp/palace_job 1",
		"/opt/palace/bin/palace",
		4,
		"/var/tmp/palace_job 1/config.json",
		true
	);
	EXPECT_NE(cmd.find(L"bash -lc "), std::wstring::npos);
	EXPECT_NE(cmd.find(L"stdbuf -oL -eL"), std::wstring::npos);
	EXPECT_NE(cmd.find(L"-np 4 --dry-run"), std::wstring::npos);
	EXPECT_NE(cmd.find(L"/opt/palace/bin/palace"), std::wstring::npos);
}

TEST(PalaceLauncherTest, ValidatesGeneratedEigenmodeConfigWithLivePalaceDryRun) {
	const auto env = WslProcessRunner::resolvePalaceEnvironment("Auto", "auto");
	if (!env.found) {
		GTEST_SKIP() << "Skipping live Palace --dry-run validation (no WSL2 Palace installation detected).";
	}

	namespace fs = std::filesystem;
	const StagingWorkspace ws = WslPathMapper::prepareStagingDir(env.distro, StagingMode::NativeVhdx, "ut_launcher_" + WslPathMapper::makeUniqueRunId());
	struct CleanupGuard {
		fs::path dir;
		~CleanupGuard() { WslPathMapper::removeStagingDir(dir); }
	} guard{ ws.winWorkDir };

	// Minimal valid single-tetrahedron MSH v2.2 mesh matching OpenTwin *Box / $BOUNDARY convention
	const fs::path meshFile = ws.winWorkDir / "model.msh";
	{
		std::ofstream out(meshFile, std::ios::binary | std::ios::trunc);
		out << "$MeshFormat\n2.2 0 8\n$EndMeshFormat\n"
		    << "$PhysicalNames\n2\n"
		    << "2 1 \"$BOUNDARY\"\n"
		    << "3 2 \"*Box\"\n"
		    << "$EndPhysicalNames\n"
		    << "$Nodes\n4\n"
		    << "1 0 0 0\n"
		    << "2 1 0 0\n"
		    << "3 0 1 0\n"
		    << "4 0 0 1\n"
		    << "$EndNodes\n"
		    << "$Elements\n5\n"
		    << "1 2 2 1 1 1 3 2\n"
		    << "2 2 2 1 2 1 2 4\n"
		    << "3 2 2 1 3 2 3 4\n"
		    << "4 2 2 1 4 3 1 4\n"
		    << "5 4 2 2 1 1 2 3 4\n"
		    << "$EndElements\n";
	}

	PalaceModelSnapshot snap;
	snap.solverName = "Solvers/PalaceDryRun";
	snap.solverProperties = makeSolverProperties("Eigenmode");
	snap.metersPerUnit = 1.0e-2;
	snap.localMeshFile = meshFile;
	snap.meshInfo = GmshMeshInspector::inspectFile(meshFile);
	snap.materialPropertiesByName["Materials/Air"] = makeMaterialProperties("Volumetric", 1.0, 1.0);
	snap.meshItemPropertiesByRelName["Box"] = makeMeshItemWithMaterial("Materials/Air");

	const std::string linuxMesh = ws.linuxWorkDir + "/model.msh";
	const std::string linuxOut = ws.linuxWorkDir + "/postpro";
	PalacePreparedRun prepared = PalaceLauncher::buildPreparedConfig(snap, linuxMesh, linuxOut);
	prepared.execution.mpiProcesses = 1;

	const fs::path configFile = ws.winWorkDir / "config.json";
	PalaceConfigBuilder::writeConfigFile(prepared.config, configFile);

	std::string streamedUiOutput;
	int maxProgress = 0;
	PalaceRunCallbacks callbacks;
	callbacks.onUiMessage = [&](const std::string& _msg) { streamedUiOutput += _msg; };
	callbacks.onProgress = [&](int _pct, const std::string&) { maxProgress = std::max(maxProgress, _pct); };

	const PalaceExecutionResult execRes = PalaceLauncher::executePreparedRun(env, ws, prepared, callbacks, true);
	EXPECT_TRUE(execRes.success) << "ExitCode=" << execRes.exitCode << "\nError=" << execRes.errorMessage << "\nLog:\n" << execRes.rawConsoleLog;
	EXPECT_EQ(maxProgress, 100);
	EXPECT_FALSE(execRes.rawConsoleLog.empty());
}

TEST(PalaceLauncherTest, NormalizesGmsh42To41ForPalaceCompatibility) {
	namespace fs = std::filesystem;
	const fs::path tempDir = fs::temp_directory_path() / ("ot_palace_msh42_test_" + WslPathMapper::makeUniqueRunId());
	fs::create_directories(tempDir);
	struct CleanupGuard {
		fs::path dir;
		~CleanupGuard() {
			std::error_code ec;
			fs::remove_all(dir, ec);
		}
	} guard{ tempDir };

	// Valid ASCII MSH 4.2 6-tetrahedron unit cube with embedded-entity suffixes (0, 1 2, 2 3 4)
	const fs::path meshFile = tempDir / "model.msh";
	{
		std::ofstream out(meshFile, std::ios::binary | std::ios::trunc);
		out << "$MeshFormat\n4.2 0 8\n$EndMeshFormat\n"
		    << "$PhysicalNames\n4\n"
		    << "2 2 \"#Cube\"\n"
		    << "2 3 \"$BOUNDARY\"\n"
		    << "2 4 \"%Terminals/terminal1\"\n"
		    << "3 1 \"*Cube\"\n"
		    << "$EndPhysicalNames\n"
		    << "$Entities\n"
		    << "8 12 6 1\n"
		    << "1 0 0 0 0\n"
		    << "2 1 0 0 0\n"
		    << "3 1 1 0 0\n"
		    << "4 0 1 0 0\n"
		    << "5 0 0 1 0\n"
		    << "6 1 0 1 0\n"
		    << "7 1 1 1 0\n"
		    << "8 0 1 1 0\n"
		    << "1 0 0 0 1 0 0 0 2 1 -2 0\n"
		    << "2 1 0 0 1 1 0 0 2 2 -3 0\n"
		    << "3 0 1 0 1 1 0 0 2 3 -4 0\n"
		    << "4 0 0 0 0 1 0 0 2 4 -1 0\n"
		    << "5 0 0 1 1 0 1 0 2 5 -6 1 2\n"
		    << "6 1 0 1 1 1 1 0 2 6 -7 0\n"
		    << "7 0 1 1 1 1 1 0 2 7 -8 0\n"
		    << "8 0 0 1 0 1 1 0 2 8 -5 0\n"
		    << "9 0 0 0 0 0 1 0 2 1 -5 0\n"
		    << "10 1 0 0 1 0 1 0 2 2 -6 0\n"
		    << "11 1 1 0 1 1 1 0 2 3 -7 0\n"
		    << "12 0 1 0 0 1 1 0 2 4 -8 0\n"
		    << "1 0 0 0 1 1 0 2 2 3 4 1 2 3 4 0\n"
		    << "2 0 0 1 1 1 1 2 2 3 4 5 6 7 8 1 2\n"
		    << "3 0 0 0 1 0 1 2 2 3 4 1 10 -5 -9 0\n"
		    << "4 1 0 0 1 1 1 2 2 3 4 2 11 -6 -10 0\n"
		    << "5 0 1 0 1 1 1 2 2 3 4 3 12 -7 -11 0\n"
		    << "6 0 0 0 0 1 1 2 2 4 4 4 9 -8 -12 2 3 4\n"
		    << "1 0 0 0 1 1 1 1 1 6 1 2 3 4 5 6 1 2\n"
		    << "$EndEntities\n"
		    << "$Nodes\n"
		    << "1 8 1 8\n"
		    << "3 1 0 8\n"
		    << "1\n2\n3\n4\n5\n6\n7\n8\n"
		    << "0 0 0\n1 0 0\n1 1 0\n0 1 0\n0 0 1\n1 0 1\n1 1 1\n0 1 1\n"
		    << "$EndNodes\n"
		    << "$Elements\n"
		    << "7 18 1 18\n"
		    << "2 1 2 2\n1 1 3 2\n2 1 4 3\n"
		    << "2 2 2 2\n3 5 6 7\n4 5 7 8\n"
		    << "2 3 2 2\n5 1 2 6\n6 1 6 5\n"
		    << "2 4 2 2\n7 2 3 7\n8 2 7 6\n"
		    << "2 5 2 2\n9 3 4 7\n10 4 8 7\n"
		    << "2 6 2 2\n11 1 4 8\n12 1 8 5\n"
		    << "3 1 4 6\n"
		    << "13 1 2 3 7\n"
		    << "14 1 3 4 7\n"
		    << "15 1 4 8 7\n"
		    << "16 1 8 5 7\n"
		    << "17 1 5 6 7\n"
		    << "18 1 6 2 7\n"
		    << "$EndElements\n";
	}

	EXPECT_TRUE(GmshMeshInspector::normalizeMsh42To41(meshFile));
	EXPECT_FALSE(GmshMeshInspector::normalizeMsh42To41(meshFile)); // idempotent

	const GmshMeshInfo info = GmshMeshInspector::inspectFile(meshFile);
	EXPECT_EQ(info.versionString, "4.1");
	EXPECT_EQ(info.physicalGroups.size(), 4u);
	EXPECT_EQ(info.stats.tetrahedra, 6u);
	EXPECT_EQ(info.stats.triangles, 12u);

	// Verify embedded-entity suffixes were stripped from curve/surface/volume lines
	std::ifstream in(meshFile);
	std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	EXPECT_NE(content.find("\n5 0 0 1 1 0 1 0 2 5 -6\n"), std::string::npos);
	EXPECT_NE(content.find("\n1 0 0 0 1 1 0 2 2 3 4 1 2 3 4\n"), std::string::npos);
	EXPECT_NE(content.find("\n2 0 0 1 1 1 1 2 2 3 4 5 6 7 8\n"), std::string::npos);
	EXPECT_NE(content.find("\n6 0 0 0 0 1 1 2 2 4 4 4 9 -8 -12\n"), std::string::npos);
	EXPECT_NE(content.find("\n1 0 0 0 1 1 1 1 1 6 1 2 3 4 5 6\n"), std::string::npos);

	// If WSL2 Palace is available, confirm MFEM accepts the normalized MSH 4.1 file without version_str error
	const auto env = WslProcessRunner::resolvePalaceEnvironment("Auto", "auto");
	if (env.found) {
		const StagingWorkspace ws = WslPathMapper::prepareStagingDir(env.distro, StagingMode::NativeVhdx, "ut_msh41_" + WslPathMapper::makeUniqueRunId());
		struct WsCleanupGuard {
			fs::path dir;
			~WsCleanupGuard() { WslPathMapper::removeStagingDir(dir); }
		} wsGuard{ ws.winWorkDir };

		fs::copy_file(meshFile, ws.winWorkDir / "model.msh", fs::copy_options::overwrite_existing);

		PalaceConfig cfg;
		cfg.problemType = PalaceProblemType::Eigenmode;
		cfg.meshFile = ws.linuxWorkDir + "/model.msh";
		cfg.outputDir = ws.linuxWorkDir + "/postpro";
		cfg.l0Meters = 1.0;
		cfg.order = 1;
		cfg.eigenmode.numModes = 1;
		cfg.eigenmode.targetFreqGHz = 0.1;
		cfg.materials.push_back({ { 1 }, 1.0, 1.0, std::nullopt, std::nullopt });
		cfg.pecAttributes = { 3, 4 };
		PalaceConfigBuilder::writeConfigFile(cfg, ws.winWorkDir / "config.json");

		const std::wstring cmd = PalaceLauncher::buildPalaceWslCommand(
			ws.linuxWorkDir, env.palaceBinaryPath, 1, ws.linuxWorkDir + "/config.json", false
		);
		WslProcessRunner runner(env.distro);
		std::string combinedLog;
		runner.runWslCommand(
			cmd,
			[&](const std::string& _chunk) { combinedLog += _chunk; },
			[&](const std::string& _chunk) { combinedLog += _chunk; },
			L""
		);
		EXPECT_EQ(combinedLog.find("version_str"), std::string::npos) << combinedLog;
		EXPECT_NE(combinedLog.find("Finished partitioning mesh"), std::string::npos) << combinedLog;
	}
}

TEST(PalaceLauncherTest, DrivenThrowsActionableErrorWhenLumpedPortAnnotationMissingFromMesh) {
	PalaceModelSnapshot snap;
	snap.solverName = "Solvers/Palace2";
	snap.solverProperties = makeSolverProperties("Driven");
	snap.metersPerUnit = 1.0;
	snap.meshInfo.stats.tetrahedra = 100;
	snap.meshInfo.stats.countsByGmshType[4] = 100;
	snap.meshInfo.physicalGroups = {
		makeGroup(3, 1, "*Cuboid", "Cuboid", PhysicalGroupKind::Volume),
		makeGroup(2, 2, "#Cuboid", "Cuboid", PhysicalGroupKind::Surface),
		makeGroup(2, 3, "$BOUNDARY", "$BOUNDARY", PhysicalGroupKind::ExteriorBoundary)
	};
	snap.materialPropertiesByName["Materials/Air"] = makeMaterialProperties("Volumetric", 1.0, 1.0);
	snap.meshItemPropertiesByRelName["Cuboid"] = makeMeshItemWithMaterial("Materials/Air");

	EntityProperties portProps;
	EntityPropertiesInteger::createProperty("Palace Lumped Port", "Port Index", 1, 1, 1000, "Palace", portProps);
	EntityPropertiesDouble::createProperty("Palace Lumped Port", "Port Resistance (Ohm)", 50.0, "Palace", portProps);
	EntityPropertiesBoolean::createProperty("Palace Lumped Port", "Port Excitation", true, "Palace", portProps);
	EntityPropertiesSelection::createProperty("Palace Lumped Port", "Port Direction", { "+X", "+R" }, "+R", "Palace", portProps);
	snap.faceAnnotationPropertiesByName["Terminals/terminal1"] = std::move(portProps);

	try {
		(void)PalaceLauncher::buildPreparedConfig(snap, "/var/tmp/run/model.msh", "/var/tmp/run/postpro");
		FAIL() << "Expected std::runtime_error for unmatched Lumped Port face annotation.";
	} catch (const std::runtime_error& ex) {
		const std::string msg = ex.what();
		EXPECT_NE(msg.find("Terminals/terminal1"), std::string::npos) << msg;
		EXPECT_NE(msg.find("Regenerate the tetrahedral mesh"), std::string::npos) << msg;
	}
}
