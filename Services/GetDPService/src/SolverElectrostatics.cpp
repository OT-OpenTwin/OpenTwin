// @otlicense
// File: SolverElectrostatics.cpp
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

#include "SolverElectrostatics.h"
#include "Application.h"

#include "OTServiceFoundation/ModelComponent.h"

#include <locale>
#include <sstream>


#undef min
#undef max

void SolverElectrostatics::writeInputFile(std::ofstream& _controlFile, Application *app)
{
    // Get map of all materials and their corresponding objects
    std::map<std::string, std::list<std::string>> materialsToObjectsMap;
    getMaterialsToObjectsMap(materialsToObjectsMap, app);

    // Get map of all shapes with potential definition
    std::map<std::string, double> potentialDefinitions;
    getPotentialDefinitions(potentialDefinitions);
    collectPECContacts(materialsToObjectsMap, potentialDefinitions);

    // Now we build (alias) names for each material
    std::map<std::string, std::string> materialNameToAliasMap;
    buildMaterialAliases(materialsToObjectsMap, materialNameToAliasMap);

    // Now we build (alias) names for each potential definition
    std::map<std::string, std::string> potentialNameToAliasMap;
    buildPotentialAliases(potentialDefinitions, potentialNameToAliasMap);

    // Write the groups defining the regions
    writeGroups(_controlFile, materialsToObjectsMap, materialNameToAliasMap, potentialDefinitions, potentialNameToAliasMap);

    // Write the functions defining the materials
    writeFunctions(_controlFile, materialNameToAliasMap);

    // Write the constraints defining the boundary conditions and potentials
    writeConstraints(_controlFile, potentialDefinitions, potentialNameToAliasMap);

    // Write the Jacobian
    writeJacobian(_controlFile);

    // Write the integration rules
    writeIntegration(_controlFile);

    // Write the function space
    writeFunctionSpace(_controlFile);

    // Write the formulation
    writeFormulation(_controlFile);

    // Write the resolution
    writeResolution(_controlFile);

    // Write the post-processing
    writePostProcessing(_controlFile);

    // Write the post-operation
    writePostOperation(_controlFile);
}

std::string SolverElectrostatics::runSolver(const std::string& tempDirPath, ot::components::UiComponent* uiComponent)
{
    runSolverExe("model", "EleSta_v", "Map", tempDirPath, uiComponent);

    return solverOutput.str();
}

void SolverElectrostatics::convertResults(const std::string& tempDirPath, Application* app, EntityBase* _solverEntity)
{
    long long globalVisualizationMeshID = -1;
    long long globalVisualizationMeshVersion = -1;

    // We first need to convert the potential result file to a vtk file
    convertPotential(tempDirPath, app, _solverEntity, globalVisualizationMeshID, globalVisualizationMeshVersion);

    // Now we convert the electric field results to a vtk file
    convertVectorVolume(tempDirPath, app, _solverEntity, globalVisualizationMeshID, globalVisualizationMeshVersion, "efield", "E-Field", "V/m", "Electrostatic field strength");
}

void SolverElectrostatics::getMaterialsToObjectsMap(std::map<std::string, std::list<std::string>>& materialsToObjectsMap, Application* app)
{
    // Here we need to loop through all mesh items and their properties and get their materials
    for (auto item : entityProperties)
    {
        if (meshItemInfo[item.first].getEntityType() == "EntityMeshTetItem")
        {
            EntityPropertiesEntityList* materialProperty = dynamic_cast<EntityPropertiesEntityList*>(item.second.getProperty("Material"));

            if (materialProperty != nullptr)
            {
                std::string materialName = app->getModelComponent()->getCurrentMaterialName(materialProperty);
                materialsToObjectsMap[materialName].push_back(meshItemInfo[item.first].getEntityName());
            }
        }
    }
}

void SolverElectrostatics::getPotentialDefinitions(std::map<std::string, double>& potentialDefinitions)
{
    // Here we need to loop through all objects and their properties and check which one has a potential definition
    for (auto item : entityProperties)
    {
        EntityPropertiesDouble *potential = dynamic_cast<EntityPropertiesDouble*>(item.second.getProperty("Electrostatic Potential"));

        if (potential != nullptr)
        {
            potentialDefinitions[meshItemInfo[item.first].getEntityName()] = potential->getValue();
        }
    }
}

void SolverElectrostatics::readMeshEntities(std::istream& mesh)
{
    // In ASCII MSH 4.x the surface tag is the face ID stored by the Tet Mesher.
    // Points and curves precede surfaces, one entity per line.
    std::string line;
    size_t points, curves, surfaces, volumes;
    if (!std::getline(mesh, line) || !(std::istringstream(line) >> points >> curves >> surfaces >> volumes))
        throw std::string("Invalid Gmsh $Entities header.");

    for (size_t count : {points, curves})
    {
        for (size_t i = 0; i < count; ++i)
            if (!std::getline(mesh, line)) throw std::string("Incomplete Gmsh $Entities section.");
    }

    sharedSurfaceGroups.clear();
    for (size_t i = 0; i < surfaces; ++i)
    {
        if (!std::getline(mesh, line)) throw std::string("Incomplete Gmsh surface list.");
        std::istringstream row(line);
        row.imbue(std::locale::classic());
        int face;
        double bounds[6];
        size_t count;
        if (!(row >> face >> bounds[0] >> bounds[1] >> bounds[2] >> bounds[3] >> bounds[4] >> bounds[5] >> count) || face <= 0)
            throw std::string("Invalid Gmsh surface in $Entities.");

        for (size_t j = 0; j < count; ++j)
        {
            size_t group;
            if (!(row >> group)) throw std::string("Incomplete physical group list for Gmsh surface ") + std::to_string(face);
            if (count > 1) sharedSurfaceGroups[face].insert(group);
        }
    }

    // Distinguish an empty contact list from older meshes without $Entities.
    m_tetMeshSnapshot.pecContactFaces.emplace();
}

void SolverElectrostatics::collectPECContacts(const std::map<std::string, std::list<std::string>>& materialsToObjectsMap,
    const std::map<std::string, double>& potentialDefinitions)
{
    if (!m_tetMeshSnapshot.pecContactFaces) return;

    // Only the #body groups of conductors with a prescribed potential qualify.
    // Boundary and annotation groups can share the same geometric surface.
    std::map<size_t, double> groupPotentials;
    for (const auto& [material, names] : materialsToObjectsMap)
    {
        if (!isPECMaterial(material)) continue;
        for (const auto& name : names)
        {
            const auto value = potentialDefinitions.find(name);
            if (value == potentialDefinitions.end()) continue;
            const auto group = groupNameToIdMap.find("#" + name.substr(meshDataName.size() + 1));
            if (group != groupNameToIdMap.end()) groupPotentials.emplace(group->second, value->second);
        }
    }

    auto& contacts = *m_tetMeshSnapshot.pecContactFaces;
    contacts.clear();
    for (const auto& [face, groups] : sharedSurfaceGroups)
    {
        std::set<double> potentials;
        for (size_t group : groups)
        {
            const auto value = groupPotentials.find(group);
            if (value != groupPotentials.end() && !potentials.insert(value->second).second)
            {
                contacts.insert(face);
                break;
            }
        }
    }
}

void SolverElectrostatics::buildMaterialAliases(std::map<std::string, std::list<std::string>>& materialsToObjectsMap, std::map<std::string, std::string>& materialNameToAliasMap)
{
    // Now we create an alias name "material#n" for each material
    int count = 1;
    for (auto material : materialsToObjectsMap)
    {
        materialNameToAliasMap[material.first] = "material" + std::to_string(count);
        count++;
    }
}

void SolverElectrostatics::buildPotentialAliases(std::map<std::string, double>& potentialDefinitions, std::map<std::string, std::string>& potentialNameToAliasMap)
{
    // Now we create an alias name "potential#n" for each potential definition
    int count = 1;
    for (auto material : potentialDefinitions)
    {
        potentialNameToAliasMap[material.first] = "potential" + std::to_string(count);
        count++;
    }
}

void SolverElectrostatics::writeGroups(std::ofstream& controlFile, 
                                       std::map<std::string, std::list<std::string>>& materialsToObjectsMap, std::map<std::string, std::string>& materialNameToAliasMap,
                                       std::map<std::string, double>& potentialDefinitions, std::map<std::string, std::string>& potentialNameToAliasMap)
{
    controlFile << "Group{\n\n";

    // Write for each material which shapes belong to this material (volume groups)
    std::list<std::string> volumeGroupNames;

    for (auto material : materialsToObjectsMap)
    {
        if (!isPECMaterial(material.first))
        {
            std::string groupName = materialNameToAliasMap[material.first];
            std::list<int> groupItemList = meshVolumeGroupIdList(material.second);
            std::string groupList = getGroupList(groupItemList);

            controlFile << "   " << groupName << " = Region[{" << groupList << "}]; \n";
            volumeGroupNames.push_back(groupName);
        }
    }
    controlFile << "\n";

    // Write the regions for potential definitions (surface groups)
    for (auto potential : potentialDefinitions)
    {
        std::string potentialName = potentialNameToAliasMap[potential.first];
        std::list<int> groupItemList = meshSurfaceGroupIdList(std::list<std::string>{potential.first});
        std::string groupList = getGroupList(groupItemList);

        controlFile << "   " << potentialName << " = Region[{" << groupList << "}]; \n";
    }
    controlFile << "\n";

    // Write the background surface region
    controlFile <<
        "   SurfInf = Region[{" << groupNameToIdMap["$BOUNDARY"] << "}]; \n\n";

    // Write a list of all non-pec volumes = computation domain
    controlFile <<
        "   DomainCC_Ele = Region[{" << getGroupList(volumeGroupNames) << "}]; \n"
        "}\n\n";
}

std::list<int> SolverElectrostatics::meshVolumeGroupIdList(const std::list<std::string>& itemNames)
{
    std::list<int> groupList;

    for (auto item : itemNames)
    {
        // First we strip the name of the mesh
        std::string plainItemName = "*" + item.substr(meshDataName.size() + 1);  // We add *, since this is a volume group

        int groupID = (int) groupNameToIdMap[plainItemName];
        groupList.push_back(groupID);
    }

    return groupList;
}

std::list<int> SolverElectrostatics::meshSurfaceGroupIdList(const std::list<std::string>& itemNames)
{
    std::list<int> groupList;

    for (auto item : itemNames)
    {
        // First we strip the name of the mesh
        std::string plainItemName = "#" + item.substr(meshDataName.size() + 1);  // We add #, since this is a surface group

        int groupID = (int)groupNameToIdMap[plainItemName];
        groupList.push_back(groupID);
    }

    return groupList;
}

std::string SolverElectrostatics::getGroupList(const std::list<int>& list)
{
    std::string groupName;

    for (auto item : list)
    {
        if (!groupName.empty())
        {
            groupName += ",";
        }

        groupName += std::to_string(item);
    }

    return groupName;
}

std::string SolverElectrostatics::getGroupList(const std::list<std::string>& list)
{
    std::string groupName;

    for (auto item : list)
    {
        if (!groupName.empty())
        {
            groupName += ",";
        }

        groupName += item;
    }

    return groupName;
}

void SolverElectrostatics::writeFunctions(std::ofstream& controlFile, std::map<std::string, std::string>& materialNameToAliasMap)
{
    controlFile << "Function {\n";

    for (auto material : materialNameToAliasMap)
    {
        if (!isPECMaterial(material.first))
        {
            EntityPropertiesDouble* permittivity = dynamic_cast<EntityPropertiesDouble*>(materialProperties[material.first].getProperty("Permittivity (relative)"));

            if (permittivity != nullptr)
            {
                controlFile << "   epsr[" << material.second << "] = " << permittivity->getValue() << "; \n";
            }
        }
    }

    controlFile << "}\n\n";
}

void SolverElectrostatics::writeConstraints(std::ofstream& controlFile, std::map<std::string, double>& potentialDefinitions, std::map<std::string, std::string>& potentialNameToAliasMap)
{
    controlFile <<
        "Constraint {\n"
        "  { Name ElectricScalarPotential; Type Assign;\n"
        "    Case {\n";

    for (auto potential : potentialDefinitions)
    {
        std::string potentialName = potentialNameToAliasMap[potential.first];
        std::list<int> groupItemList = meshSurfaceGroupIdList(std::list<std::string>{potential.first});
        std::string groupList = getGroupList(groupItemList);

        controlFile << "      { Region " << potentialName << "; Value " << potential.second << "; }\n";
    }

    controlFile <<
        "      { Region SurfInf; Value 0.0; }\n"
        "    }\n"
        "  }\n";

    controlFile <<
        "  { Name ElectricScalarPotential_d2; Type Assign;\n"
        "    Case {\n";

    for (auto potential : potentialDefinitions)
    {
        std::string potentialName = potentialNameToAliasMap[potential.first];
        std::list<int> groupItemList = meshSurfaceGroupIdList(std::list<std::string>{potential.first});
        std::string groupList = getGroupList(groupItemList);

        controlFile << "      { Region " << potentialName << "; Value 0.0; }\n";
    }

    controlFile <<
        "      { Region SurfInf; Value 0.0; }\n"
        "    }\n"
        "  }\n"
        "}\n\n";
}

void SolverElectrostatics::writeFunctionSpace(std::ofstream& controlFile)
{
    controlFile <<
        "eps0 = 8.854187818e-12;\n\n"
        "Group{\n"
        "  DefineGroup[Domain_Ele, DomainCC_Ele, DomainC_Ele];\n"
        "}\n\n"
        "Function{\n"
        "  DefineFunction[epsr];\n"
        "}\n\n"
        "FunctionSpace{\n"
        "  { Name Hgrad_v_Ele; Type Form0;\n"
        "    BasisFunction {\n"
        "      { Name sn; NameOfCoef vn; Function BF_Node;\n"
        "        Support DomainCC_Ele; Entity NodesOf[All]; }\n"
        "      { Name s2; NameOfCoef v2; Function BF_Node_2E;\n"
        "        Support DomainCC_Ele; Entity EdgesOf[All]; }\n"
        "    }\n"
        "    Constraint {\n"
        "      { NameOfCoef vn; EntityType NodesOf;\n"
        "        NameOfConstraint ElectricScalarPotential; }\n"
        "      { NameOfCoef v2; EntityType NodesOf;\n"
        "        NameOfConstraint ElectricScalarPotential_d2; }\n"
        "    }\n"
        "  }\n"
        "}\n\n";
}

void SolverElectrostatics::writeJacobian(std::ofstream& controlFile)
{
    controlFile <<
        "Group{ \n"
        "  DefineGroup[DomainInf]; \n"
        "  DefineVariable[Val_Rint, Val_Rext]; \n"
        "}\n\n"
        "Jacobian{ \n"
        "  { Name Vol; \n"
        "    Case { { Region DomainInf; \n"
        "             Jacobian VolSphShell {Val_Rint, Val_Rext}; }\n"
        "           { Region All; Jacobian Vol; }\n"
        "    }\n"
        "  }\n"
        "  { Name Sur; \n"
        "    Case{ { Region All; Jacobian Sur; }\n"
        "    }\n"
        "  }\n"
        "}\n\n";
}

void SolverElectrostatics::writeIntegration(std::ofstream& controlFile)
{
    controlFile <<
        "Integration {\n"
        "   { Name GradGrad; \n"
        "     Case{ {Type Gauss; \n"
        "            Case { { GeoElement Line;          NumberOfPoints   2; }\n"
        "                   { GeoElement Triangle;      NumberOfPoints   4; }\n"
        "                   { GeoElement Quadrangle;    NumberOfPoints   4; }\n"
        "                   { GeoElement Tetrahedron;   NumberOfPoints   4; }\n"
        "                   { GeoElement Hexahedron;    NumberOfPoints   6; }\n"
        "                   { GeoElement Prism;         NumberOfPoints   9; }\n"
        "                   { GeoElement Line2;         NumberOfPoints   3; }\n"
        "                   { GeoElement Triangle2;     NumberOfPoints   6; }\n"
        "                   { GeoElement Quadrangle2;   NumberOfPoints   7; }\n"
        "                   { GeoElement Tetrahedron2;  NumberOfPoints  15; }\n"
        "                   { GeoElement Tetrahedron3;  NumberOfPoints  29; }\n"
        "                   { GeoElement Hexahedron2;   NumberOfPoints  34; }\n"
        "                   { GeoElement Prism2;        NumberOfPoints  21; } }\n"
        "           }\n"
        "         }\n"
        "   }\n"
        "   { Name CurlCurl; \n"
        "     Case{ {Type Gauss; \n"
        "            Case { { GeoElement Triangle;     NumberOfPoints  3; }\n"
        "                   { GeoElement Quadrangle;   NumberOfPoints  4; }\n"
        "                   { GeoElement Tetrahedron;  NumberOfPoints  4; }\n"
        "                   { GeoElement Hexahedron;   NumberOfPoints  6; }\n"
        "                   { GeoElement Prism;        NumberOfPoints  9; }\n"
        "                   { GeoElement Line2;        NumberOfPoints  3; }\n"
        "                   { GeoElement Triangle2;    NumberOfPoints  6; }\n"
        "                   { GeoElement Quadrangle2;  NumberOfPoints  7; }\n"
        "                   { GeoElement Tetrahedron2; NumberOfPoints 15; }\n"
        "                   { GeoElement Hexahedron2;  NumberOfPoints 34; }\n"
        "                   { GeoElement Prism2;       NumberOfPoints 21; } }\n"
        "            }\n"
        "         }\n"
        "   }\n"
        "}\n\n";
}

void SolverElectrostatics::writeFormulation(std::ofstream& controlFile)
{
    controlFile <<
        "Formulation{\n"
        "  { Name Electrostatics_v; Type FemEquation;\n"
        "    Quantity {\n"
        "      { Name v; Type Local; NameOfSpace Hgrad_v_Ele; }\n"
        "    }\n"
        "    Equation {\n"
        "      Integral { [epsr[] * Dof{Grad v} , {Grad v}] ; In DomainCC_Ele;\n"
        "                 Jacobian Vol; Integration GradGrad; }\n"
        "    }\n"
        "  }\n"
        "}\n\n";
}

void SolverElectrostatics::writeResolution(std::ofstream& controlFile)
{
    controlFile <<
        "Resolution{\n"
        "  { Name EleSta_v;\n"
        "    System {\n"
        "      { Name Sys_Ele; NameOfFormulation Electrostatics_v; }\n"
        "    }\n"
        "    Operation {\n"
        "      Generate[Sys_Ele]; Solve[Sys_Ele]; SaveSolution[Sys_Ele];\n"
        "    }\n"
        " }\n"
        "}\n\n";
}

void SolverElectrostatics::writePostProcessing(std::ofstream& controlFile)
{
    controlFile <<
        "PostProcessing{\n"
        "  { Name EleSta_v; NameOfFormulation Electrostatics_v;\n"
        "    Quantity {\n"
        "      { Name v;\n"
        "        Value {\n"
        "          Local { [{v}] ; In DomainCC_Ele; Jacobian Vol; }\n"
        "        }\n"
        "      }\n"
        "      { Name e;\n"
        "        Value {\n"
        "          Local { [-{d v}] ; In DomainCC_Ele; Jacobian Vol; }\n"
        "        }\n"
        "      }\n"
        "      { Name d;\n"
        "        Value {\n"
        "          Local { [-eps0 * epsr[] * {d v}] ; In DomainCC_Ele;\n"
        "                                             Jacobian Vol; }\n"
        "        }\n"
        "      }\n"
        "    }\n"
        "  }\n"
        " }\n\n";
}

void SolverElectrostatics::writePostOperation(std::ofstream& controlFile)
{
    controlFile <<
        "PostOperation { \n"
        "  { Name Map; NameOfPostProcessing EleSta_v; \n"
        "     Operation { \n"
        "       Print[v, OnElementsOf DomainCC_Ele, Depth " << meshOrder << ", Format Table, File \"potential.pos\"]; \n"
        "       Print[e, OnElementsOf DomainCC_Ele, Depth " << meshOrder << ", Format Table, File \"efield.pos\"]; \n"
        "     } \n"
        "  } \n"
        "} \n\n";
}

void SolverElectrostatics::convertPotential(const std::string& _tempDirPath, Application* _app, EntityBase* _solverEntity, long long& _globalVisualizationMeshID, long long& _globalVisualizationMeshVersion)
{
    double globalMinValue = 0.0, globalMaxValue = 0.0;

    convertScalarVolume(_tempDirPath, _app, _solverEntity, _globalVisualizationMeshID, _globalVisualizationMeshVersion, globalMinValue, globalMaxValue, "potential", "Potential/Volume", "V", "Electrostatic potential");
}
