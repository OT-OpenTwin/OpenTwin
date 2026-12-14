// @otlicense
// File: SolverThermalStationary.cpp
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

#include "SolverThermalStationary.h"
#include "Application.h"

#include "OTModelEntities/EntityAPI.h"
#include "OTModelEntities/EntitySolverGetDP.h"
#include "OTModelEntities/EntityUnits.h"
#include "OTServiceFoundation/UiComponent.h"
#include "OTModelAPI/ModelServiceAPI.h"
#include "OTServiceFoundation/ModelComponent.h"

#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <memory>

void SolverThermalStationary::writeInputFile(std::ofstream& controlFile, Application* app)
{
	ot::EntityInformation unitsInfo;
	if (!ot::ModelServiceAPI::getEntityInformation("Units", unitsInfo))
	{
		throw std::string("Project Units entity is missing.");
	}
	const std::unique_ptr<EntityBase> unitsEntity(ot::EntityAPI::readEntityFromEntityIDandVersion(unitsInfo.getEntityID(), unitsInfo.getEntityVersion()));
	auto* units = dynamic_cast<EntityUnits*>(unitsEntity.get());
	if (units == nullptr)
	{
		throw std::string("Unable to load project Units.");
	}

	const double metersPerMeshUnit = units->getScaleToSIDimension();
	double kelvinAtZero = 0.0;
	double kelvinAtOneHundred = 100.0;
	units->TurnToSITemperature(kelvinAtZero, temperatureUnit);
	units->TurnToSITemperature(kelvinAtOneHundred, temperatureUnit);
	const double kelvinPerDegree = (kelvinAtOneHundred - kelvinAtZero) / 100.0;
	if (!std::isfinite(metersPerMeshUnit) || metersPerMeshUnit <= 0.0)
	{
		throw std::string("Invalid project dimension unit.");
	}

	const auto boundary = groupNameToIdMap.find("$BOUNDARY");
	const auto* boundaryTemperature = dynamic_cast<const EntityPropertiesDouble*>(solverEntity->getProperties().getProperty("Boundary Temperature", EntitySolverGetDP::ThermalStationary));
	double ambientTemperature = 0.0;
	if (boundary != groupNameToIdMap.end())
	{
		if (boundaryTemperature == nullptr)
		{
			throw std::string("Boundary Temperature is missing.");
		}
		ambientTemperature = boundaryTemperature->getValue();
		double kelvin = ambientTemperature;
		units->TurnToSITemperature(kelvin, temperatureUnit);
		if (!std::isfinite(kelvin) || kelvin < 0.0)
		{
			throw std::string("Invalid Boundary Temperature (") + temperatureUnit + ").";
		}
	}

	fixedTemperatureBodies.clear();
	std::map<size_t, size_t> sourceVolumes;
	std::map<size_t, double> conductivityByVolume;
	std::map<size_t, double> powerByVolume;
	std::map<size_t, double> temperatureBySurface;
	const std::string meshPrefix = meshDataName + "/";

	for (const auto& item : meshItemInfo)
	{
		const auto& info = item.second;
		const std::string name = info.getEntityName();
		if (info.getEntityType() != "EntityMeshTetItem" || name.compare(0, meshPrefix.size(), meshPrefix) != 0)
		{
			continue;
		}

		const std::string bodyName = name.substr(meshPrefix.size());
		const auto volume = groupNameToIdMap.find("*" + bodyName);
		if (volume == groupNameToIdMap.end())
		{
			throw std::string("Missing mesh volume for ") + name;
		}

		const auto properties = entityProperties.find(item.first);
		if (properties == entityProperties.end())
		{
			throw std::string("Missing solver properties for ") + name;
		}

		auto* materialProperty = dynamic_cast<EntityPropertiesEntityList*>(properties->second.getProperty("Material"));
		const std::string materialName = materialProperty ? app->getModelComponent()->getCurrentMaterialName(materialProperty) : "";
		const auto material = materialProperties.find(materialName);
		const auto* conductivity = material == materialProperties.end() ? nullptr :
			dynamic_cast<const EntityPropertiesDouble*>(material->second.getProperty("Thermal Conductivity", "Thermal"));
		const double meshConductivity = conductivity ? conductivity->getValue() * metersPerMeshUnit * kelvinPerDegree : 0.0;
		if (!std::isfinite(meshConductivity) || meshConductivity <= 0.0)
		{
			throw std::string("Missing or invalid Thermal Conductivity (W/(m K)) for ") + name;
		}
		conductivityByVolume.emplace(volume->second, meshConductivity);

		const auto* power = dynamic_cast<const EntityPropertiesDouble*>(properties->second.getProperty("Heat Source"));
		if (power)
		{
			if (!std::isfinite(power->getValue()))
			{
				throw std::string("Invalid Heat Source (W) for ") + name;
			}
			if (power->getValue() != 0.0)
			{
				powerByVolume.emplace(volume->second, power->getValue());
			}
		}

		const auto* temperature = dynamic_cast<const EntityPropertiesDouble*>(properties->second.getProperty("Fixed Temperature"));
		if (temperature)
		{
			const auto surface = groupNameToIdMap.find("#" + bodyName);
			double kelvin = temperature->getValue();
			double value = kelvin;
			if (temperature->getSuffix() == "K")
			{
				// Fixed temperatures created before project units were used were stored in Kelvin.
				value = (kelvin - kelvinAtZero) / kelvinPerDegree;
			}
			else
			{
				units->TurnToSITemperature(kelvin, temperatureUnit);
			}
			if (surface == groupNameToIdMap.end() || !std::isfinite(kelvin) || kelvin < 0.0)
			{
				throw std::string("Missing mesh surface or invalid Fixed Temperature for ") + name;
			}
			temperatureBySurface.emplace(surface->second, value);
			sourceVolumes.emplace(surface->second, volume->second);
			fixedTemperatureBodies.emplace(surface->second, bodyName);
		}
	}

	if (conductivityByVolume.empty() || (boundary == groupNameToIdMap.end() && temperatureBySurface.empty()))
	{
		throw std::string("Stationary heat conduction requires meshed bodies and a $BOUNDARY group or a Fixed Temperature.");
	}

	controlFile.imbue(std::locale::classic());
	controlFile << std::setprecision(std::numeric_limits<double>::max_digits10);
	// The weak form includes one factor of the length scale in conductivity[].
	// Divide by its square to recover the physical heat flux in W/m^2.
	controlFile << "resultDepth = " << meshOrder << ";\n";
	controlFile << "meshUnitArea = " << metersPerMeshUnit * metersPerMeshUnit << ";\n\n";
	controlFile << "Group {\n";
	for (const auto& volume : conductivityByVolume)
	{
		controlFile << "  Body" << volume.first << " = Region[{" << volume.first << "}];\n";
	}
	controlFile << "  Domain = Region[{}];\n  Sources = Region[{}];\n";
	for (const auto& volume : conductivityByVolume)
	{
		controlFile << "  Domain += Region[{Body" << volume.first << "}];\n";
	}
	for (const auto& source : powerByVolume)
	{
		controlFile << "  Sources += Region[{Body" << source.first << "}];\n";
	}
	for (const auto& surface : temperatureBySurface)
	{
		controlFile << "  Surface" << surface.first << " = Region[{" << surface.first << "}];\n";
	}
	for (const auto& [surface, sourceVolume] : sourceVolumes)
	{
		controlFile << "  Outside" << surface << " = Region[{}];\n";
		for (const auto& volume : conductivityByVolume)
		{
			if (volume.first != sourceVolume)
			{
				controlFile << "  Outside" << surface << " += Region[{Body" << volume.first << "}];\n";
			}
		}
	}

	if (boundary != groupNameToIdMap.end())
	{
		controlFile << "  OuterBoundary = Region[{" << boundary->second << "}];\n";
	}
	controlFile << "}\n\nFunction {\n  DefineFunction[heatDensity];\n";
	for (const auto& volume : conductivityByVolume)
	{
		controlFile << "  conductivity[Body" << volume.first << "] = " << volume.second << ";\n";
	}
	for (const auto& source : powerByVolume)
	{
		// The integral over the body must equal its prescribed total power.
		controlFile << "  heatDensity[Body" << source.first << "] = " << source.second << " / ";
		if (meshOrder == 3) controlFile << "$bodyVolume" << source.first;
		else controlFile << "GetVolume[]";
		controlFile << ";\n";
	}

	controlFile << "}\n\nConstraint {\n  { Name Temperature; Type Assign; Case {\n";
	for (const auto& surface : temperatureBySurface)
	{
		controlFile << "    { Region Surface" << surface.first << "; Value " << surface.second << "; }\n";
	}
	if (boundary != groupNameToIdMap.end())
	{
		controlFile << "    { Region OuterBoundary; Value " << ambientTemperature << "; }\n";
	}
	controlFile << "  } }\n}\n\n";

	controlFile << R"getdp(Jacobian {
  { Name Volume; Case { { Region All; Jacobian Vol; } } }
}

Integration {
  { Name GaussVolume; Case { { Type Gauss; Case {
    { GeoElement Tetrahedron; NumberOfPoints 4; }
    { GeoElement Tetrahedron2; NumberOfPoints 15; }
    { GeoElement Tetrahedron3; NumberOfPoints 29; }
  } } } }
}

FunctionSpace {
  { Name TemperatureSpace; Type Form0;
    BasisFunction {
      { Name sn; NameOfCoef tn; Function BF_Node; Support Domain; Entity NodesOf[All]; }
    }
    Constraint {
      { NameOfCoef tn; EntityType NodesOf; NameOfConstraint Temperature; }
    }
  }
}

Formulation {
  { Name HeatConduction; Type FemEquation;
    Quantity {
      { Name t; Type Local; NameOfSpace TemperatureSpace; }
    }
    Equation {
      Integral { [ conductivity[] * Dof{Grad t}, {Grad t} ]; In Domain;
                 Jacobian Volume; Integration GaussVolume; }
      Integral { [ -heatDensity[], {t} ]; In Sources;
                 Jacobian Volume; Integration GaussVolume; }
    }
  }
}

Resolution {
  { Name ThermalStationary;
    System { { Name ThermalSystem; NameOfFormulation HeatConduction; } }
    Operation {
)getdp";
	if (meshOrder == 3 && !powerByVolume.empty())
	{
		// GetVolume[] does not handle third-order tetrahedra in GetDP 3.5.
		controlFile << "      InitSolution[ThermalSystem]; PostOperation[ComputeVolumes];\n";
	}
	controlFile << R"getdp(      Generate[ThermalSystem]; Solve[ThermalSystem]; SaveSolution[ThermalSystem];
    }
  }
}

PostProcessing {
  { Name ThermalResults; NameOfFormulation HeatConduction;
    Quantity {
      { Name bodyVolume; Value {
        Integral { [1]; In Sources; Jacobian Volume; Integration GaussVolume; }
      } }
      { Name temperature; Value { Local { [ {t} ]; In Domain; Jacobian Volume; } } }
      { Name heatFlowDensity; Value {
        Local { [ -conductivity[] * {d t} / meshUnitArea ]; In Domain; Jacobian Volume; }
      } }
    }
  }
}

PostOperation {
  { Name Map; NameOfPostProcessing ThermalResults;
    Operation {
      Print[temperature, OnElementsOf Domain, Depth resultDepth, Format Table, File "temperature.pos"];
      Print[heatFlowDensity, OnElementsOf Domain, Depth resultDepth, Format Table, File "heat-flow-density.pos"];
)getdp";
	if (conductivityByVolume.size() > 1)
	{
		for (const auto& [surface, name] : fixedTemperatureBodies)
		{
			controlFile << "      Print[temperature, OnGrid Surface" << surface
				<< ", Depth resultDepth, Format Table, File \"heat-flux-wall-" << surface << ".pos\"];\n";
			controlFile << "      Print[heatFlowDensity, OnElementsOf Outside" << surface
				<< ", Depth resultDepth, Format Table, File \"heat-flux-adjacent-" << surface << ".pos\"];\n";
		}
	}
	else
	{
		fixedTemperatureBodies.clear();
	}
	controlFile << "    }\n  }\n}\n";

	if (meshOrder == 3 && !powerByVolume.empty())
	{
		controlFile << "PostOperation { { Name ComputeVolumes; NameOfPostProcessing ThermalResults; Operation {\n";
		for (const auto& source : powerByVolume)
		{
			controlFile << "  Print[bodyVolume[Body" << source.first << "], OnRegion Body" << source.first
				<< ", Format Table, StoreInVariable $bodyVolume" << source.first << "];\n";
		}
		controlFile << "} } }\n";
	}
	if (!controlFile)
	{
		throw std::string("Unable to write the stationary thermal GetDP input file.");
	}
}

std::string SolverThermalStationary::runSolver(const std::string& tempDirPath, ot::components::UiComponent* uiComponent)
{
	runSolverExe("model", "ThermalStationary", "Map", tempDirPath, uiComponent);
	return solverOutput.str();
}

void SolverThermalStationary::convertResults(const std::string& tempDirPath, Application* app, EntityBase* resultParent)
{
	long long meshID = -1;
	long long meshVersion = -1;
	double minimumTemperature = 0.0;
	double maximumTemperature = 0.0;
	convertScalarVolume(tempDirPath, app, resultParent, meshID, meshVersion,
		minimumTemperature, maximumTemperature, "temperature", "Temperature/Volume", temperatureUnit, "Temperature");
	std::map<ot::UID, EntityVisUnstructuredVectorVolume::SurfaceField> surfaceFields;
	for (const auto& [surface, name] : fixedTemperatureBodies)
	{
		ot::EntityInformation body;
		if (!ot::ModelServiceAPI::getEntityInformation("Geometry/" + name, body) || body.getEntityID() == ot::invalidUID)
		{
			app->getUiComponent()->displayMessage("Heat Flow Density: unable to identify the body " + name + ".\n");
			continue;
		}

		const auto suffix = std::to_string(surface) + ".pos";
		EntityVisUnstructuredVectorVolume::SurfaceField field;
		if (convertNormalHeatFlowSurface(tempDirPath + "\\heat-flux-wall-" + suffix,
			tempDirPath + "\\heat-flux-adjacent-" + suffix, app, resultParent, field))
		{
			surfaceFields.emplace(body.getEntityID(), field);
		}
		else
		{
			app->getUiComponent()->displayMessage("Heat Flow Density: no adjacent material faces found for " + name + ".\n");
		}
	}

	convertVectorVolume(tempDirPath, app, resultParent, meshID, meshVersion,
		"heat-flow-density", "Heat Flow Density", "W/m^2", "Heat Flow Density", surfaceFields);
}
