// @otlicense
// File: VTRFieldReader.cpp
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

#include "VTRFieldReader.h"

#include <vtkXMLRectilinearGridReader.h>
#include <vtkPointData.h>
#include <vtkDataArray.h>
#include <vtkNew.h>

#include <iostream>

const vtkRectilinearGrid* VTRFieldReader::readFile()
{
	vtkNew<vtkXMLRectilinearGridReader> reader;
	reader->SetFileName("C:/Users/Jatender Jossan/AppData/Local/Temp/OPENEMS_WORK26/run_1/local power loss density_f=2450000000.000000.vtr");
	reader->Update();

	vtkRectilinearGrid* grid = reader->GetOutput();

	if (reader->GetErrorCode() != 0 || !grid || grid->GetNumberOfPoints() == 0)
		return nullptr;

	return grid;
}