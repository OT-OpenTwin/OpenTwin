// @otlicense
// File: VtkDriverWithScaling.h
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

#include "VtkDriver.h"
#include "OTModelEntities/Properties/Bundle/PropertyBundleDataHandleScaling.h"

#include <vtkPolyDataMapper.h>
#include <vtkLookupTable.h>

namespace osg { class Node; }
class vtkAlgorithmOutput;

class VtkDriverWithScaling : public VtkDriver {
public:
	VtkDriverWithScaling();
	virtual ~VtkDriverWithScaling();

	virtual void setProperties(EntityVis2D3D* visEntity) override;

	void getColorRampData(std::string& colorRampData);

protected:
	void AddSurfaceContourNode(vtkAlgorithmOutput* scalar, osg::Node* parent, bool isolines, const double isolineColor[3],
		const double contourRange[2] = nullptr);
	void SetColouring(vtkPolyDataMapper* mapper, bool preserveColorRampEndpoints = false);
	void getMinMaxScaling(double& minVal, double& maxVal);
	virtual void DeletePropertyData(void);
	void extractColorRampFromLookupTable(vtkLookupTable* lut, const double* colorRampEndpoints = nullptr);

	PropertyBundleDataHandleScaling* scalingData = nullptr;
	double* scalarRange = nullptr;
	std::string colorRampData;
	std::string unit;
};
