// @otlicense
// File: VtkDriverUnstructuredScalarVolume.h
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

#pragma once

#include "VisualizationServiceTypes.h"
#include "VtkDriverWithScaling.h"
#include "OTModelEntities/EntityResultBase.h"
#include "OTModelEntities/Properties/Bundle/PropertyBundleDataHandlePlane.h"
#include "OTModelEntities/Properties/Bundle/PropertyBundleDataHandleScaling.h"
#include "OTModelEntities/Properties/Bundle/PropertyBundleDataHandleVisUnstructuredScalar.h"

#include <string>
#include <ctime>
#include <vector>
#include <list>
#include <vtkAlgorithmOutput.h>
#include <vtkDataSetMapper.h>

namespace osg {
	class Node;
}

class vtkDataSet;
class vtkPlane;

class VtkDriverUnstructuredScalarVolume : public VtkDriverWithScaling {
public:
	VtkDriverUnstructuredScalarVolume();
	virtual ~VtkDriverUnstructuredScalarVolume();

	virtual void setProperties(EntityVis2D3D* visEntity) override;
	virtual std::string buildSceneNode(DataSourceManagerItem* dataItem, std::string& colorRamp) override;

private:
	PropertyBundleDataHandlePlane* planeData = nullptr;
	PropertyBundleDataHandleVisUnstructuredScalar* visData = nullptr;

	vtkAlgorithmOutput* ApplyCutplane(osg::Node* parent);
	void Assemble2DNode(osg::Node* parent);
	void Assemble3DNode(osg::Node* parent);
	void SetPlaneProperties(vtkPlane* plane);

	void AddNodePoints(osg::Node* parent);
	void AddIsosurfaces(osg::Node* parent);
	vtkAlgorithmOutput* GetPointSource(void);

	void CheckForModelUpdates();
	virtual void DeletePropertyData(void) override;

	vtkDataSet* grid = nullptr;
	EntityVis2D3D* contourEntity = nullptr;
	ot::UID contourBody = ot::invalidUID;
	vtkAlgorithmOutput* dataConnection = nullptr;
	bool rectilinearScalar = false;
	bool flatGrid = false;

	std::list<vtkObject*> objectsToDelete;
};
