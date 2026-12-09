// @otlicense
// File: MeshLineCalculator.cpp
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

#include "MeshLineCalculator.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include "CartesianMeshMaterial.h"
#include "ProblemType.h"

#include "OTCADEntities/EntityGeometry.h"

#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <BRep_Tool.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepGProp.hxx>
#include <BRepTopAdaptor_FClass2d.hxx>
#include <Bnd_Box.hxx>
#include <GeomAbs_CurveType.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <GProp_GProps.hxx>
#include <Precision.hxx>
#include <gp.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Lin.hxx>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>
#include <gp_Sphere.hxx>
#include <gp_Torus.hxx>

void MeshLineCalculator::updateMeshLines()
{
	// This is the general controller for the mesh line calculation
	BoundingBox geometryBoundingBox = calculateBoundingBox();
	BoundingBox meshBoundingBox = determineBoundingBoxExtension(geometryBoundingBox);

	// Find the base step width
	double baseStepWidth = std::min(maximumEdgeLength, geometryBoundingBox.getDiagonal() / stepsAlongDiagonal);
	double geometryToleranceAbsolute = geometryTolerance * geometryBoundingBox.getDiagonal();
	double smallestMeshStep = baseStepWidth / maximumMeshRatio;

	if (problemType != nullptr)
	{
		if (problemType->getBaseStepWidth() > 0.0)
		{
			baseStepWidth = std::min(baseStepWidth, problemType->getBaseStepWidth());
		}
	}

	std::list<MeshLineCalculatorWeightedPoint> fixPlanesX = determineFixPlanes(0, 1.0, 0.0, 0.0, meshBoundingBox.getXmin(), meshBoundingBox.getXmax());
	std::list<MeshLineCalculatorWeightedPoint> fixPlanesY = determineFixPlanes(1, 0.0, 1.0, 0.0, meshBoundingBox.getYmin(), meshBoundingBox.getYmax());
	std::list<MeshLineCalculatorWeightedPoint> fixPlanesZ = determineFixPlanes(2, 0.0, 0.0, 1.0, meshBoundingBox.getZmin(), meshBoundingBox.getZmax());

	// Merge nearby fix points within the geometric tolerance and sum their areas.
	std::list<MeshLineCalculatorWeightedPoint> mergedFixPlanesX = mergeValuesAndAveragePositions(fixPlanesX, geometryToleranceAbsolute);
	std::list<MeshLineCalculatorWeightedPoint> mergedFixPlanesY = mergeValuesAndAveragePositions(fixPlanesY, geometryToleranceAbsolute);
	std::list<MeshLineCalculatorWeightedPoint> mergedFixPlanesZ = mergeValuesAndAveragePositions(fixPlanesZ, geometryToleranceAbsolute);

	// Now we merge all fix planes according to the smalles mesh step size (everything close than this is merged). This considers the 
	// object priority as well.
	std::list<MeshLineCalculatorWeightedPoint> finalFixPlanesX = mergeWeightedPoints(mergedFixPlanesX, smallestMeshStep);
	std::list<MeshLineCalculatorWeightedPoint> finalFixPlanesY = mergeWeightedPoints(mergedFixPlanesY, smallestMeshStep);
	std::list<MeshLineCalculatorWeightedPoint> finalFixPlanesZ = mergeWeightedPoints(mergedFixPlanesZ, smallestMeshStep);

	// Now we detect all edges of the PEC geometric objects which need refinement
	determineEdgeRefinments(baseStepWidth);

	// A partial cylinder can place a fix plane outside the box of the tessellated geometry.
	// Cover those planes with the background step width as well.
	std::vector<MeshLineCalculatorStepRange> densityRangesX = determineDensityRanges(0,
		std::min(meshBoundingBox.getXmin(), finalFixPlanesX.front().coord), std::max(meshBoundingBox.getXmax(), finalFixPlanesX.back().coord), baseStepWidth);
	std::vector<MeshLineCalculatorStepRange> densityRangesY = determineDensityRanges(1,
		std::min(meshBoundingBox.getYmin(), finalFixPlanesY.front().coord), std::max(meshBoundingBox.getYmax(), finalFixPlanesY.back().coord), baseStepWidth);
	std::vector<MeshLineCalculatorStepRange> densityRangesZ = determineDensityRanges(2,
		std::min(meshBoundingBox.getZmin(), finalFixPlanesZ.front().coord), std::max(meshBoundingBox.getZmax(), finalFixPlanesZ.back().coord), baseStepWidth);

	// Now we calculate the actual mesh line distribution based on the fix planes and the density profiles
	std::vector<double> meshLinesX = determineMeshLines(finalFixPlanesX, densityRangesX);
	std::vector<double> meshLinesY = determineMeshLines(finalFixPlanesY, densityRangesY);
	std::vector<double> meshLinesZ = determineMeshLines(finalFixPlanesZ, densityRangesZ);

	// Equilibrate mesh to ensure smoothness and store the mesh lines in the arrays
	if (meshEqulibrationRatio > 0.0)
	{
		meshCoords[0] = equilibrateMeshLines(meshLinesX, meshEqulibrationRatio);
		meshCoords[1] = equilibrateMeshLines(meshLinesY, meshEqulibrationRatio);
		meshCoords[2] = equilibrateMeshLines(meshLinesZ, meshEqulibrationRatio);
	}
	else
	{
		meshCoords[0] = meshLinesX;
		meshCoords[1] = meshLinesY;
		meshCoords[2] = meshLinesZ;
	}
}

BoundingBox MeshLineCalculator::calculateBoundingBox()
{
	// Determine the bounding box for all entities
	BoundingBox geometryBoundingBox;

	for (auto entity : meshEntities)
	{
		// Ignore the background shape which does not have a name assigned yet
		if (!entity->getName().empty())
		{
			EntityGeometry* geometryEntity = dynamic_cast<EntityGeometry*>(entity);
			if (geometryEntity != nullptr)
			{
				EntityFacetData* facetData = geometryEntity->getFacets();
				if (facetData != nullptr)
				{
					for (auto triangle : facetData->getTriangleList())
					{
						Geometry::Node n1 = facetData->getNodeVector()[triangle.getNode(0)];
						Geometry::Node n2 = facetData->getNodeVector()[triangle.getNode(1)];
						Geometry::Node n3 = facetData->getNodeVector()[triangle.getNode(2)];

						geometryBoundingBox.extend(n1.getCoord(0), n1.getCoord(1), n1.getCoord(2));
						geometryBoundingBox.extend(n2.getCoord(0), n2.getCoord(1), n2.getCoord(2));
						geometryBoundingBox.extend(n3.getCoord(0), n3.getCoord(1), n3.getCoord(2));
					}
				}
			}
		}
	}

	return geometryBoundingBox;
}

BoundingBox MeshLineCalculator::determineBoundingBoxExtension(const BoundingBox &geometryBoundingBox)
{
	// Now extend the bounding box by the settings if needed
	double offsetXmin = 0.0, offsetXmax = 0.0, offsetYmin = 0.0, offsetYmax = 0.0, offsetZmin = 0.0, offsetZmax = 0.0;

	double deltaX = geometryBoundingBox.getXmax() - geometryBoundingBox.getXmin();
	double deltaY = geometryBoundingBox.getYmax() - geometryBoundingBox.getYmin();
	double deltaZ = geometryBoundingBox.getZmax() - geometryBoundingBox.getZmin();

	EntityPropertiesSelection* backgroundMode = dynamic_cast<EntityPropertiesSelection*>(getEntityMesh()->getProperties().getProperty("Background mode"));
	EntityPropertiesBoolean* extendFlag = dynamic_cast<EntityPropertiesBoolean*>(getEntityMesh()->getProperties().getProperty("Extend in all directions"));
	EntityPropertiesEntityList* backgroundMaterial = dynamic_cast<EntityPropertiesEntityList*>(getEntityMesh()->getProperties().getProperty("Background material"));
	EntityPropertiesDouble* boundaryDistanceAllAbs = dynamic_cast<EntityPropertiesDouble*>(getEntityMesh()->getProperties().getProperty("Boundary distance (abs)"));
	EntityPropertiesDouble* boundaryDistanceAllRel = dynamic_cast<EntityPropertiesDouble*>(getEntityMesh()->getProperties().getProperty("Boundary distance (rel)"));
	EntityPropertiesDouble* boundaryDistanceAbsXmin = dynamic_cast<EntityPropertiesDouble*>(getEntityMesh()->getProperties().getProperty("Boundary distance at xmin (abs)"));
	EntityPropertiesDouble* boundaryDistanceAbsXmax = dynamic_cast<EntityPropertiesDouble*>(getEntityMesh()->getProperties().getProperty("Boundary distance at xmax (abs)"));
	EntityPropertiesDouble* boundaryDistanceAbsYmin = dynamic_cast<EntityPropertiesDouble*>(getEntityMesh()->getProperties().getProperty("Boundary distance at ymin (abs)"));
	EntityPropertiesDouble* boundaryDistanceAbsYmax = dynamic_cast<EntityPropertiesDouble*>(getEntityMesh()->getProperties().getProperty("Boundary distance at ymax (abs)"));
	EntityPropertiesDouble* boundaryDistanceAbsZmin = dynamic_cast<EntityPropertiesDouble*>(getEntityMesh()->getProperties().getProperty("Boundary distance at zmin (abs)"));
	EntityPropertiesDouble* boundaryDistanceAbsZmax = dynamic_cast<EntityPropertiesDouble*>(getEntityMesh()->getProperties().getProperty("Boundary distance at zmax (abs)"));
	EntityPropertiesDouble* boundaryDistanceRelXmin = dynamic_cast<EntityPropertiesDouble*>(getEntityMesh()->getProperties().getProperty("Boundary distance at xmin (rel)"));
	EntityPropertiesDouble* boundaryDistanceRelXmax = dynamic_cast<EntityPropertiesDouble*>(getEntityMesh()->getProperties().getProperty("Boundary distance at xmax (rel)"));
	EntityPropertiesDouble* boundaryDistanceRelYmin = dynamic_cast<EntityPropertiesDouble*>(getEntityMesh()->getProperties().getProperty("Boundary distance at ymin (rel)"));
	EntityPropertiesDouble* boundaryDistanceRelYmax = dynamic_cast<EntityPropertiesDouble*>(getEntityMesh()->getProperties().getProperty("Boundary distance at ymax (rel)"));
	EntityPropertiesDouble* boundaryDistanceRelZmin = dynamic_cast<EntityPropertiesDouble*>(getEntityMesh()->getProperties().getProperty("Boundary distance at zmin (rel)"));
	EntityPropertiesDouble* boundaryDistanceRelZmax = dynamic_cast<EntityPropertiesDouble*>(getEntityMesh()->getProperties().getProperty("Boundary distance at zmax (rel)"));

	if (backgroundMode != nullptr && extendFlag != nullptr && backgroundMaterial != nullptr && boundaryDistanceAllAbs != nullptr && boundaryDistanceAllRel != nullptr
		&& boundaryDistanceAbsXmin != nullptr && boundaryDistanceAbsXmax != nullptr && boundaryDistanceAbsYmin != nullptr && boundaryDistanceAbsYmax != nullptr
		&& boundaryDistanceAbsZmin != nullptr && boundaryDistanceAbsZmax != nullptr
		&& boundaryDistanceRelXmin != nullptr && boundaryDistanceRelXmax != nullptr && boundaryDistanceRelYmin != nullptr && boundaryDistanceRelYmax != nullptr
		&& boundaryDistanceRelZmin != nullptr && boundaryDistanceRelZmax != nullptr)
	{
		if (backgroundMode->getValue() == "Extend relative")
		{
			if (extendFlag->getValue())
			{
				// Same relative extension in all directions
				offsetXmin = boundaryDistanceAllRel->getValue() * deltaX;
				offsetXmax = boundaryDistanceAllRel->getValue() * deltaX;
				offsetYmin = boundaryDistanceAllRel->getValue() * deltaY;
				offsetYmax = boundaryDistanceAllRel->getValue() * deltaY;
				offsetZmin = boundaryDistanceAllRel->getValue() * deltaZ;
				offsetZmax = boundaryDistanceAllRel->getValue() * deltaZ;
			}
			else
			{
				// Direction specific relative extension
				offsetXmin = boundaryDistanceRelXmin->getValue() * deltaX;
				offsetXmax = boundaryDistanceRelXmax->getValue() * deltaX;
				offsetYmin = boundaryDistanceRelYmin->getValue() * deltaY;
				offsetYmax = boundaryDistanceRelYmax->getValue() * deltaY;
				offsetZmin = boundaryDistanceRelZmin->getValue() * deltaZ;
				offsetZmax = boundaryDistanceRelZmax->getValue() * deltaZ;
			}
		}
		else if (backgroundMode->getValue() == "Extend absolute")
		{
			if (extendFlag->getValue())
			{
				// Same absolute extension in all directions
				offsetXmin = boundaryDistanceAllAbs->getValue();
				offsetXmax = boundaryDistanceAllAbs->getValue();
				offsetYmin = boundaryDistanceAllAbs->getValue();
				offsetYmax = boundaryDistanceAllAbs->getValue();
				offsetZmin = boundaryDistanceAllAbs->getValue();
				offsetZmax = boundaryDistanceAllAbs->getValue();
			}
			else
			{
				// Direction specific absolute extension
				offsetXmin = boundaryDistanceAbsXmin->getValue();
				offsetXmax = boundaryDistanceAbsXmax->getValue();
				offsetYmin = boundaryDistanceAbsYmin->getValue();
				offsetYmax = boundaryDistanceAbsYmax->getValue();
				offsetZmin = boundaryDistanceAbsZmin->getValue();
				offsetZmax = boundaryDistanceAbsZmax->getValue();
			}
		}
	}

	BoundingBox meshBoundingBox = geometryBoundingBox;
	meshBoundingBox.extend(geometryBoundingBox.getXmin() - offsetXmin, geometryBoundingBox.getXmax() + offsetXmax, 
						   geometryBoundingBox.getYmin() - offsetYmin, geometryBoundingBox.getYmax() + offsetYmax, 
						   geometryBoundingBox.getZmin() - offsetZmin, geometryBoundingBox.getZmax() + offsetZmax);

	return meshBoundingBox;
}

std::list<MeshLineCalculatorWeightedPoint> MeshLineCalculator::determineFixPlanes(int direction, double vx, double vy, double vz, double min, double max)
{
	std::list<MeshLineCalculatorWeightedPoint> weightedFixpointList;

	for (auto currentMeshEntity : meshEntities)
	{
		EntityGeometry* geometryEntity = dynamic_cast<EntityGeometry*>(currentMeshEntity);
		if (geometryEntity != nullptr)
		{
			// Determine the shape priority
			double meshPriority = 0.0;

			EntityPropertiesDouble* meshPriorityProperty = dynamic_cast<EntityPropertiesDouble*>(geometryEntity->getProperties().getProperty("Mesh priority"));
			if (meshPriorityProperty != nullptr) meshPriority = meshPriorityProperty->getValue();

			CartesianMeshMaterial* material = static_cast<CartesianMeshMaterial*>(geometryEntity->getData());
			if (material != nullptr)
			{
				meshPriority += material->getPriority();
			}

			const TopoDS_Shape& brep = geometryEntity->getBrep();
			if (!brep.IsNull() && (brep.ShapeType() != TopAbs_COMPOUND || brep.NbChildren() != 0))
			{
				appendFixPlanesFromBrep(brep, direction, vx, vy, vz, meshPriority, weightedFixpointList);
				continue;
			}

			EntityFacetData* facetData = geometryEntity->getFacets();
			if (facetData != nullptr)
			{
				for (auto triangle : facetData->getTriangleList())
				{
					Geometry::Node n1 = facetData->getNodeVector()[triangle.getNode(0)];
					Geometry::Node n2 = facetData->getNodeVector()[triangle.getNode(1)];
					Geometry::Node n3 = facetData->getNodeVector()[triangle.getNode(2)];

					double nx, ny, nz;
					calculateTriangleNormal(n1, n2, n3, nx, ny, nz);

					if (isParallelOrAntiparallel(nx, ny, nz, vx, vy, vz, angleToleranceDeg))
					{
						// The triangle normal is parallel to the current mesh direction -> store the triangle
						double triangleArea = calculateTriangleArea(n1, n2, n3);
						double location = (n1.getCoord(direction) + n2.getCoord(direction) + n3.getCoord(direction)) / 3.0;

						MeshLineCalculatorWeightedPoint fixPoint;
						fixPoint.area     = triangleArea;
						fixPoint.coord    = location;
						fixPoint.priority = meshPriority;

						weightedFixpointList.push_back(fixPoint);
					}
				}
			}
		}
	}

	// Finally, we sort the list according to the position (the sort function sorts for the first element in the pair (and the second element if the values in the first are identical)
	weightedFixpointList.sort(
		[](const MeshLineCalculatorWeightedPoint& a,
			const MeshLineCalculatorWeightedPoint& b)
		{
			return a.coord < b.coord;
		}
	);

	// CAD fix planes can extend beyond the bounds computed from the triangles.
	if (!weightedFixpointList.empty())
	{
		min = std::min(min, weightedFixpointList.front().coord);
		max = std::max(max, weightedFixpointList.back().coord);
	}
	weightedFixpointList.push_front({ min, 1.0, DBL_MAX });
	weightedFixpointList.push_back({ max, 1.0, DBL_MAX });
	return weightedFixpointList;
}

void MeshLineCalculator::calculateTriangleNormal(Geometry::Node& n1, Geometry::Node& n2, Geometry::Node& n3, double& nx, double& ny, double& nz)
{
	// Triangle edge vectors
	double ux = n2.getCoord(0) - n1.getCoord(0);
	double uy = n2.getCoord(1) - n1.getCoord(1);
	double uz = n2.getCoord(2) - n1.getCoord(2);

	double vx = n3.getCoord(0) - n1.getCoord(0);
	double vy = n3.getCoord(1) - n1.getCoord(1);
	double vz = n3.getCoord(2) - n1.getCoord(2);

	// Cross-product u x v
	nx = uy * vz - uz * vy;
	ny = uz * vx - ux * vz;
	nz = ux * vy - uy * vx;

	// Normalize normal vector
	double length = std::sqrt(nx * nx + ny * ny + nz * nz);

	if (length > 0.0)
	{
		nx /= length;
		ny /= length;
		nz /= length;
	}
}

void MeshLineCalculator::appendFixPlanesFromBrep(const TopoDS_Shape& brep, int direction, double vx, double vy, double vz,
	double meshPriority, std::list<MeshLineCalculatorWeightedPoint>& fixPlanes)
{
	TopTools_IndexedMapOfShape faces;
	TopExp::MapShapes(brep, TopAbs_FACE, faces);

	for (Standard_Integer i = 1; i <= faces.Extent(); ++i)
	{
		const TopoDS_Face& face = TopoDS::Face(faces(i));
		const BRepAdaptor_Surface surface(face);
		const GeomAbs_SurfaceType surfaceType = surface.GetType();
		std::array<double, 5> locations;
		int locationCount = 0;
		std::optional<double> center;
		const gp_Dir gridDirection(vx, vy, vz);

		switch (surfaceType)
		{
		case GeomAbs_Plane:
		{
			const gp_Dir normal = surface.Plane().Axis().Direction();
			if (!isParallelOrAntiparallel(normal.X(), normal.Y(), normal.Z(), vx, vy, vz, angleToleranceDeg))
				continue;
			break;
		}
		case GeomAbs_Cylinder:
		case GeomAbs_Torus:
		{
			const gp_Ax1 axis = surfaceType == GeomAbs_Cylinder ? surface.Cylinder().Axis() : surface.Torus().Axis();
			const gp_Dir axisDirection = axis.Direction();
			const double angularTolerance = Precision::Angular();
			if (!axisDirection.IsParallel(gp::DX(), angularTolerance) && !axisDirection.IsParallel(gp::DY(), angularTolerance)
				&& !axisDirection.IsParallel(gp::DZ(), angularTolerance))
				continue;

			if (!axisDirection.IsParallel(gridDirection, angularTolerance))
				center = axis.Location().Coord(direction + 1);
			break;
		}
		case GeomAbs_Sphere:
			center = surface.Sphere().Location().Coord(direction + 1);
			break;
		default:
			continue;
		}

		if (surfaceType != GeomAbs_Plane)
		{
			Bnd_Box box;
			if (surfaceType == GeomAbs_Torus)
			{
				// The torus bounds come from the trimming edges and the stationary
				// points of the relevant coordinate on the surface.
				TopTools_IndexedMapOfShape edges;
				TopExp::MapShapes(face, TopAbs_EDGE, edges);
				for (Standard_Integer edge = 1; edge <= edges.Extent(); ++edge)
					BRepBndLib::AddOptimal(edges(edge), box, false, false);

				const BRepTopAdaptor_FClass2d classifier(face, Precision::PConfusion());
				const auto addStationaryPoint = [&](double u, double v, bool inner)
				{
					const TopAbs_State state = classifier.Perform(gp_Pnt2d(u, v));
					if (state == TopAbs_IN || state == TopAbs_ON)
					{
						const gp_Pnt point = surface.Value(u, v);
						box.Add(point);
						if (inner)
							locations[locationCount++] = point.Coord(direction + 1);
					}
				};

				if (center)
				{
					const gp_Ax3 position = surface.Torus().Position();
					const double u = std::atan2(gridDirection.Dot(position.YDirection()), gridDirection.Dot(position.XDirection()));
					for (double oppositeU : { u, u + M_PI })
					{
						addStationaryPoint(oppositeU, 0.0, false);
						addStationaryPoint(oppositeU, M_PI, true);
					}
				}
				else
				{
					// An axial extremum is constant along its entire U circle.
					// If that circle crosses the trim, its value is already in the edge bounds.
					const double u = (surface.FirstUParameter() + surface.LastUParameter()) / 2.0;
					addStationaryPoint(u, M_PI / 2.0, false);
					addStationaryPoint(u, 3.0 * M_PI / 2.0, false);
				}
			}
			else
			{
				BRepBndLib::AddOptimal(face, box, false, false);
			}
			if (box.IsVoid() || box.IsOpen())
				continue;

			const double lower = box.CornerMin().Coord(direction + 1);
			const double upper = box.CornerMax().Coord(direction + 1);
			locations[locationCount++] = lower;
			if (upper != lower)
				locations[locationCount++] = upper;

			if (center && *center != lower && *center != upper)
				locations[locationCount++] = *center;

		}

		GProp_GProps properties;
		BRepGProp::SurfaceProperties(face, properties);
		const double area = properties.Mass();
		if (area > 0.0 && std::isfinite(area))
		{
			if (surfaceType == GeomAbs_Plane)
				locations[locationCount++] = properties.CentreOfMass().Coord(direction + 1);

			const auto end = locations.begin() + locationCount;
			std::sort(locations.begin(), end);
			const auto uniqueEnd = std::unique(locations.begin(), end);
			for (auto location = locations.begin(); location != uniqueEnd; ++location)
			{
				fixPlanes.push_back({ *location, area, meshPriority });
			}
		}
	}
}

bool MeshLineCalculator::isParallelOrAntiparallel(double nx, double ny, double nz, double vx, double vy, double vz,	double deltaAngleDeg)
{
	double deltaAngleRad  = deltaAngleDeg * M_PI / 180.0;

	double nLen = std::sqrt(nx * nx + ny * ny + nz * nz);
	double vLen = std::sqrt(vx * vx + vy * vy + vz * vz);

	if (nLen == 0.0 || vLen == 0.0)
		return false;

	double dot = nx * vx + ny * vy + nz * vz;

	// calculate the cos between the two vectors
	double cosAngle = dot / (nLen * vLen);

	// Handle numerical inaccuracies
	if (cosAngle > 1.0) cosAngle = 1.0;
	if (cosAngle < -1.0) cosAngle = -1.0;

	// parallel or antiparallel:
	// parallel      -> cosAngle close to 1
	// antiparallel  -> cosAngle close to -1

	double limit = std::cos(deltaAngleRad);

	return std::abs(cosAngle) >= limit;
}

double MeshLineCalculator::calculateTriangleArea(Geometry::Node& n1, Geometry::Node& n2, Geometry::Node& n3)
{
	// Triangle edge vectors
	double ux = n2.getCoord(0) - n1.getCoord(0);
	double uy = n2.getCoord(1) - n1.getCoord(1);
	double uz = n2.getCoord(2) - n1.getCoord(2);

	double vx = n3.getCoord(0) - n1.getCoord(0);
	double vy = n3.getCoord(1) - n1.getCoord(1);
	double vz = n3.getCoord(2) - n1.getCoord(2);

	// Cross-product u x v
	double cx = uy * vz - uz * vy;
	double cy = uz * vx - ux * vz;
	double cz = ux * vy - uy * vx;

	// magniture of Cross-product
	double crossLength = std::sqrt(cx * cx + cy * cy + cz * cz);

	// Area of triangle
	return 0.5 * crossLength;
}

std::list<MeshLineCalculatorWeightedPoint> MeshLineCalculator::mergeValuesAndAveragePositions(const std::list<MeshLineCalculatorWeightedPoint>& input, double tolerance)
{
	if (input.empty())
		return {};

	std::list<MeshLineCalculatorWeightedPoint> result;

	auto it = input.begin();

	// Start first group
	double weightedCoordSum = it->coord * it->area;
	double weightSum = it->area;
	double groupCenter = it->coord;
	double weightPriority = it->priority;

	++it;

	for (; it != input.end(); ++it)
	{
		double coord = it->coord;
		double weight = it->area;
		double priority = it->priority;

		// Check whether current value belongs to the current group
		if (std::abs(coord - groupCenter) <= tolerance)
		{
			weightedCoordSum += coord * weight;
			weightSum += weight;
			weightPriority = std::max(weightPriority, priority);

			// Update group center using weighted average
			groupCenter = weightedCoordSum / weightSum;
		}
		else
		{
			// Store completed group
			MeshLineCalculatorWeightedPoint point;
			point.area = weightSum;
			point.coord = weightedCoordSum / weightSum;
			point.priority = weightPriority;
			result.push_back(point);

			// Start new group
			weightedCoordSum = coord * weight;
			weightSum = weight;
			groupCenter = coord;
			weightPriority = priority;
		}
	}

	// Store last group
	MeshLineCalculatorWeightedPoint point;
	point.area = weightSum;
	point.coord = weightedCoordSum / weightSum;
	point.priority = weightPriority;
	result.push_back(point);

	return result;
}

std::list<MeshLineCalculatorWeightedPoint> MeshLineCalculator::mergeWeightedPoints(std::list<MeshLineCalculatorWeightedPoint> input, double tolerance)
{
	if (input.empty())
		return {};

	std::list<MeshLineCalculatorWeightedPoint> result;

	auto it = input.begin();

	// Start first group
	double areaSum = it->area;
	double maxPriority = it->priority;

	double weightedCoordSum = it->coord * it->area;
	double priorityAreaSum = it->area;

	double groupCenter = it->coord;

	++it;

	for (; it != input.end(); ++it)
	{
		// Check whether current point belongs to current group
		if (std::abs(it->coord - groupCenter) <= tolerance)
		{
			areaSum += it->area;

			if (it->priority > maxPriority)
			{
				// New highest priority: discard previous coordinate average
				maxPriority = it->priority;
				weightedCoordSum = it->coord * it->area;
				priorityAreaSum = it->area;
			}
			else if (it->priority == maxPriority)
			{
				// Same highest priority: include in weighted coordinate average
				weightedCoordSum += it->coord * it->area;
				priorityAreaSum += it->area;
			}

			// Update group center based on selected highest-priority points
			groupCenter = weightedCoordSum / priorityAreaSum;
		}
		else
		{
			// Store completed group
			MeshLineCalculatorWeightedPoint point;
			point.coord = weightedCoordSum / priorityAreaSum;
			point.area = areaSum;
			point.priority = maxPriority;

			result.push_back(point);

			// Start new group
			areaSum = it->area;
			maxPriority = it->priority;

			weightedCoordSum = it->coord * it->area;
			priorityAreaSum = it->area;

			groupCenter = it->coord;
		}
	}

	// Store last group
	MeshLineCalculatorWeightedPoint point;
	point.coord = weightedCoordSum / priorityAreaSum;
	point.area = areaSum;
	point.priority = maxPriority;
	result.push_back(point);

	return result;
}

std::vector<MeshLineCalculatorStepRange> MeshLineCalculator::determineDensityRanges(int direction, double boundingBoxMin, double boundingBoxMax, double baseStepWidth)
{
	std::vector<MeshLineCalculatorStepRange> ranges;

	// Add the background step width
	addRange(ranges, boundingBoxMin, boundingBoxMax, baseStepWidth);

	// Loop through all solids and determine the bounds and the local stepwidth. Add this as density range
	for (auto currentMeshEntity : meshEntities)
	{
		EntityGeometry* geometryEntity = dynamic_cast<EntityGeometry*>(currentMeshEntity);
		if (geometryEntity != nullptr)
		{
			double xmin(0.0), xmax(0.0), ymin(0.0), ymax(0.0), zmin(0.0), zmax(0.0);
			geometryEntity->getEntityBox(xmin, xmax, ymin, ymax, zmin, zmax);

			double stepWidth = getVolumeMeshStepWidth(direction, geometryEntity, baseStepWidth);

			switch(direction)
			{
			case 0:
				addRange(ranges, xmin, xmax, stepWidth);
				break;
			case 1:
				addRange(ranges, ymin, ymax, stepWidth);
				break;
			case 2:
				addRange(ranges, zmin, zmax, stepWidth);
				break;
			default:
				assert(0); // Invalid direction
			}
		}
	}

	// Add edge refinements to the existing one-dimensional density profile.
	for (const auto& edge : edgeRefinements)
	{
		const double stepWidth = edge.stepWidth[direction];
		if (edge.parallelAxis == direction || !(stepWidth > 0.0) || !std::isfinite(stepWidth))
			continue;

		const BoundingBox& box = edge.boundingBox;
		const double lower[3] = { box.getXmin(), box.getYmin(), box.getZmin() };
		const double upper[3] = { box.getXmax(), box.getYmax(), box.getZmax() };

		double rangeMin = lower[direction];
		double rangeMax = upper[direction];

		// Transverse to an axis-aligned edge, refine one step on either side.
		// Also give collapsed projections of general edges a nonzero width.
		if (edge.parallelAxis >= 0 || rangeMax - rangeMin <= geometryTolerance)
		{
			rangeMin -= stepWidth;
			rangeMax += stepWidth;
		}

		// addRange clips to the existing domain and keeps the smaller step.
		addRange(ranges, rangeMin, rangeMax, stepWidth);
	}

	return ranges;
}

double MeshLineCalculator::getVolumeMeshStepWidth(int direction, EntityBase* entity, double baseStepWidth)
{

	EntityPropertiesBoolean* anisotropicEdgeLength = dynamic_cast<EntityPropertiesBoolean*>(entity->getProperties().getProperty("Anisotropic edge length"));
	bool anisotropicStepSettings = anisotropicEdgeLength == nullptr ? false : anisotropicEdgeLength->getValue();

	std::string edgeLengthPropertyName = "Maximum edge length";

	if (anisotropicStepSettings)
	{
		switch (direction)
		{
			case 0: edgeLengthPropertyName = "Maximum edge length X"; break;
			case 1: edgeLengthPropertyName = "Maximum edge length Y"; break;
			case 2: edgeLengthPropertyName = "Maximum edge length Z"; break;
			default:
				assert(0); // Unknown direction
		}
	}

	// Determine the base mesh step width for this entity (if specified)
	EntityPropertiesDouble* meshStepWidth = dynamic_cast<EntityPropertiesDouble*>(entity->getProperties().getProperty(edgeLengthPropertyName));
	if (meshStepWidth == nullptr)
	{
		// This is for backward compatibility with oder models only.
		meshStepWidth = dynamic_cast<EntityPropertiesDouble*>(entity->getProperties().getProperty("Mesh step width"));
	}

	double shapeMeshStepWidth = baseStepWidth;

	if (meshStepWidth != nullptr)
	{
		if (meshStepWidth->getValue() > 0.0)
		{
			shapeMeshStepWidth = meshStepWidth->getValue();
		}
	}

	if (problemType != nullptr)
	{
		EntityGeometry* geometryEntity = dynamic_cast<EntityGeometry*>(entity);
		if (geometryEntity != nullptr)
		{
			CartesianMeshMaterial* material = static_cast<CartesianMeshMaterial*>(geometryEntity->getData());
			if (material != nullptr)
			{
				if (problemType->getMaterialBaseStepWidth(material) != 0.0)
				{
					shapeMeshStepWidth = std::min(shapeMeshStepWidth, problemType->getMaterialBaseStepWidth(material));
				}
			}
		}
	}

	return shapeMeshStepWidth;
}

void MeshLineCalculator::addRange(std::vector<MeshLineCalculatorStepRange>& ranges, double newMin, double newMax, double newStep)
{
	newStep *= 1.001; // Add some tolerance for the mesh density requirement

	if (ranges.empty())
	{
		MeshLineCalculatorStepRange newRange;
		newRange.min = newMin;
		newRange.max = newMax;
		newRange.step = newStep;

		ranges.push_back(newRange);

		return;
	}

	if (newMax <= newMin)
		return;

	std::vector<MeshLineCalculatorStepRange> result;

	for (const auto& r : ranges)
	{
		// No overlap
		if (r.max <= newMin || r.min >= newMax)
		{
			result.push_back(r);
			continue;
		}

		// Part before new range
		if (r.min < newMin)
		{
			result.push_back({ r.min, newMin, r.step });
		}

		// Overlapping part
		double overlapMin = std::max(r.min, newMin);
		double overlapMax = std::min(r.max, newMax);

		result.push_back({
			overlapMin,
			overlapMax,
			std::min(r.step, newStep)
			});

		// Part after new range
		if (r.max > newMax)
		{
			result.push_back({ newMax, r.max, r.step });
		}
	}

	std::sort(result.begin(), result.end(),
		[](const MeshLineCalculatorStepRange& a, const MeshLineCalculatorStepRange& b)
		{
			return a.min < b.min;
		});

	// Merge neighboring ranges with same step size
	ranges.clear();

	for (const auto& r : result)
	{
		if (!ranges.empty() &&
			std::abs(ranges.back().step - r.step) < geometryTolerance
			&& std::abs(ranges.back().max - r.min) < geometryTolerance)
		{
			ranges.back().max = r.max;
		}
		else
		{
			ranges.push_back(r);
		}
	}
}

double MeshLineCalculator::densityIntegral(double a, double b, const std::vector<MeshLineCalculatorStepRange>& ranges)
{
	double sum = 0.0;

	for (const auto& r : ranges)
	{
		double x0 = std::max(a, r.min);
		double x1 = std::min(b, r.max);

		if (x1 > x0 + geometryTolerance && r.step > 0.0)
			sum += (x1 - x0) / r.step;  
	}

	return sum;
}

double MeshLineCalculator::findPositionForDensity(double a, double b, double targetDensity, const std::vector<MeshLineCalculatorStepRange>& ranges)
{
	double accumulated = 0.0;
	double last = a;

	std::vector<MeshLineCalculatorStepRange> localRanges;

	for (const auto& r : ranges)
	{
		double x0 = std::max(a, r.min);
		double x1 = std::min(b, r.max);

		if (x1 > x0 + geometryTolerance && r.step > 0.0)
			localRanges.push_back({ x0, x1, r.step });
	}

	std::sort(localRanges.begin(), localRanges.end(),
		[](const MeshLineCalculatorStepRange& a, const MeshLineCalculatorStepRange& b)
		{
			return a.min < b.min;
		});

	for (const auto& r : localRanges)
	{
		double segmentDensity = (r.max - r.min) / r.step;

		if (accumulated + segmentDensity >= targetDensity - geometryTolerance)
		{
			double remaining = targetDensity - accumulated;
			return r.min + remaining * r.step;
		}

		accumulated += segmentDensity;
		last = r.max;
	}

	return b;
}

std::vector<double> MeshLineCalculator::createDensityBasedGrid(std::vector<double> fixedLines, const std::vector<MeshLineCalculatorStepRange>& ranges)
{
	std::sort(fixedLines.begin(), fixedLines.end());

	std::vector<double> result;

	for (size_t i = 0; i + 1 < fixedLines.size(); ++i)
	{
		double x0 = fixedLines[i];
		double x1 = fixedLines[i + 1];

		if (result.empty())
			result.push_back(x0);

		double totalDensity = densityIntegral(x0, x1, ranges);

		int n = static_cast<int>(std::ceil(totalDensity));

		if (n < 1)
			n = 1;

		for (int k = 1; k < n; ++k)
		{
			double targetDensity =
				totalDensity * static_cast<double>(k) / static_cast<double>(n);

			double x = findPositionForDensity(x0, x1, targetDensity, ranges);

			if (x > x0 + geometryTolerance && x < x1 - geometryTolerance)
				result.push_back(x);
		}

		result.push_back(x1);
	}

	return result;
}

bool MeshLineCalculator::intervalViolatesStep(double x0, double x1, const std::vector<MeshLineCalculatorStepRange>& ranges)
{
	for (const auto& r : ranges)
	{
		double a = std::max(x0, r.min);
		double b = std::min(x1, r.max);

		if (b > a + geometryTolerance)
		{
			if (x1 - x0 > r.step + geometryTolerance)
				return true;
		}
	}

	return false;
}

void MeshLineCalculator::refineUntilValid(std::vector<double>& grid, const std::vector<MeshLineCalculatorStepRange>& ranges)
{
	bool changed = true;

	while (changed)
	{
		changed = false;

		std::vector<double> refined;
		refined.push_back(grid.front());

		for (size_t i = 0; i + 1 < grid.size(); ++i)
		{
			double x0 = grid[i];
			double x1 = grid[i + 1];

			if (intervalViolatesStep(x0, x1, ranges))
			{
				refined.push_back(0.5 * (x0 + x1));
				changed = true;
			}

			refined.push_back(x1);
		}

		grid = std::move(refined);
	}
}

std::vector<double> MeshLineCalculator::determineMeshLines(const std::list<MeshLineCalculatorWeightedPoint>& fixPlanes, const std::vector<MeshLineCalculatorStepRange>& densityRanges)
{
	// First, we store the fix plane positions as initial mesh lines in a vector
	std::vector<double> baseMeshLines;
	baseMeshLines.reserve(fixPlanes.size());

	for (auto &point : fixPlanes)
	{
		baseMeshLines.push_back(point.coord);
	}

	// Now run the iterative line insertion
	std::vector<double> meshLines = createDensityBasedGrid(baseMeshLines, densityRanges);
	refineUntilValid(meshLines, densityRanges);

	return meshLines;
}

std::vector<double> MeshLineCalculator::splitGrowing(double length, double neighborStep, double ratio)
{
	double firstMax = neighborStep * ratio;

	int n = 1;
	double maxSum = firstMax;

	while (maxSum < length - geometryTolerance)
	{
		++n;
		maxSum += firstMax * std::pow(ratio, n - 1);
	}

	std::vector<double> stgeometryTolerance(n);

	double scale = length / maxSum;

	for (int i = 0; i < n; ++i)
		stgeometryTolerance[i] = scale * firstMax * std::pow(ratio, i);

	return stgeometryTolerance;
}

std::vector<double> MeshLineCalculator::equilibrateMeshLines(std::vector<double> meshLines, double meshEquilibrationRatio)
{
	if (meshLines.size() < 3)
		return meshLines;

	std::sort(meshLines.begin(), meshLines.end());

	bool changed = true;

	while (changed)
	{
		changed = false;

		for (size_t i = 0; i + 2 < meshLines.size(); ++i)
		{
			double x0 = meshLines[i];
			double x1 = meshLines[i + 1];
			double x2 = meshLines[i + 2];

			double h0 = x1 - x0;
			double h1 = x2 - x1;

			if (h1 > meshEquilibrationRatio * h0 + geometryTolerance)
			{
				auto stgeometryTolerance = splitGrowing(h1, h0, meshEquilibrationRatio);

				std::vector<double> newPoints;
				double x = x1;

				for (size_t k = 0; k + 1 < stgeometryTolerance.size(); ++k)
				{
					x += stgeometryTolerance[k];
					newPoints.push_back(x);
				}

				meshLines.insert(meshLines.begin() + i + 2,
					newPoints.begin(),
					newPoints.end());

				changed = true;
				break;
			}

			if (h0 > meshEquilibrationRatio * h1 + geometryTolerance)
			{
				auto stgeometryTolerance = splitGrowing(h0, h1, meshEquilibrationRatio);

				std::vector<double> newPoints;
				double x = x1;

				for (size_t k = 0; k + 1 < stgeometryTolerance.size(); ++k)
				{
					x -= stgeometryTolerance[k];
					newPoints.push_back(x);
				}

				std::reverse(newPoints.begin(), newPoints.end());

				meshLines.insert(meshLines.begin() + i + 1,
					newPoints.begin(),
					newPoints.end());

				changed = true;
				break;
			}
		}
	}

	return meshLines;
}

void MeshLineCalculator::determineEdgeRefinments(double baseStepWidth)
{
	edgeRefinements.clear();

	if (problemType == nullptr)
		return;

	// Determine global settings for edge refinement
	EntityPropertiesBoolean* globalEdgeRefinementProperty       = dynamic_cast<EntityPropertiesBoolean*>(meshEntity->getProperties().getProperty("Edge singularity refinement"));
	EntityPropertiesDouble*  globalEdgeRefinementFactorProperty = dynamic_cast<EntityPropertiesDouble*>(meshEntity->getProperties().getProperty("Edge refinement factor"));

	bool globalEdgeRefinement         = globalEdgeRefinementProperty == nullptr ? false : globalEdgeRefinementProperty->getValue();
	double globalEdgeRefinementFactor = globalEdgeRefinementFactorProperty == nullptr ? 1.0 : globalEdgeRefinementFactorProperty->getValue();

	for (auto currentMeshEntity : meshEntities)
	{
		EntityGeometry* geometryEntity = dynamic_cast<EntityGeometry*>(currentMeshEntity);
		if (geometryEntity != nullptr)
		{
			EntityPropertiesSelection* meshRefinement = dynamic_cast<EntityPropertiesSelection*>(geometryEntity->getProperties().getProperty("Mesh refinement"));
			EntityPropertiesBoolean* localEdgeRefinementProperty = dynamic_cast<EntityPropertiesBoolean*>(geometryEntity->getProperties().getProperty("Edge singularity refinement"));
			EntityPropertiesDouble* localEdgeRefinementFactorProperty = dynamic_cast<EntityPropertiesDouble*>(geometryEntity->getProperties().getProperty("Edge refinement factor"));

			bool localEdgeRefinement = localEdgeRefinementProperty == nullptr ? false : localEdgeRefinementProperty->getValue();
			double localEdgeRefinementFactor = localEdgeRefinementFactorProperty == nullptr ? 1.0 : localEdgeRefinementFactorProperty->getValue();

			if (meshRefinement == nullptr || meshRefinement->getValue() == "Global setting")
			{
				localEdgeRefinement = globalEdgeRefinement;
				localEdgeRefinementFactor = globalEdgeRefinementFactor;
			}

			CartesianMeshMaterial* material = static_cast<CartesianMeshMaterial*>(geometryEntity->getData());
			if (material != nullptr)
			{
				if (problemType->applyEdgeRefinement(material) && localEdgeRefinement)
				{
					// Now we apply the edge refinement to the edges of this shape. Process all edges

					TopoDS_Shape brep = geometryEntity->getBrep();

					double edgeStepWidthX = getVolumeMeshStepWidth(0, geometryEntity, baseStepWidth) / localEdgeRefinementFactor;
					double edgeStepWidthY = getVolumeMeshStepWidth(1, geometryEntity, baseStepWidth) / localEdgeRefinementFactor;
					double edgeStepWidthZ = getVolumeMeshStepWidth(2, geometryEntity, baseStepWidth) / localEdgeRefinementFactor;

					appendEdgeRefinementsFromBrep(brep, edgeStepWidthX, edgeStepWidthY, edgeStepWidthZ);
				}
			}
		}
	}
}

void MeshLineCalculator::appendEdgeRefinementsFromBrep(const TopoDS_Shape& brep, double edgeStepWidthX, double edgeStepWidthY, double edgeStepWidthZ)
{
	const std::array<double, 3> stepWidths = { edgeStepWidthX, edgeStepWidthY, edgeStepWidthZ };

	if (brep.IsNull() || std::none_of(stepWidths.begin(), stepWidths.end(),
		[](double step) { return step > 0.0 && std::isfinite(step); }))
	{
		return;
	}

	const double cosTolerance =
		std::cos(angleToleranceDeg * std::acos(-1.0) / 180.0);

	TopTools_IndexedMapOfShape edges;
	TopExp::MapShapes(brep, TopAbs_EDGE, edges);

	for (Standard_Integer i = 1; i <= edges.Extent(); ++i)
	{
		const TopoDS_Edge edge = TopoDS::Edge(edges(i));

		if (BRep_Tool::Degenerated(edge))
			continue;

		// Bounding box of the complete edge geometry.
		Bnd_Box occBox;
		BRepBndLib::AddOptimal(edge, occBox, false, false);

		if (occBox.IsVoid() || occBox.IsOpen())
			continue;

		double xmin, ymin, zmin, xmax, ymax, zmax;
		occBox.Get(xmin, ymin, zmin, xmax, ymax, zmax);

		MeshLineCalculatorEdgeRefinement refinement;
		refinement.boundingBox.extend(
			xmin, xmax, ymin, ymax, zmin, zmax);

		refinement.stepWidth = stepWidths;
		refinement.parallelAxis = -1;

		const BRepAdaptor_Curve curve(edge);

		if (curve.GetType() == GeomAbs_Line)
		{
			const gp_Dir direction = curve.Line().Direction();

			if (std::abs(direction.X()) >= cosTolerance)
				refinement.parallelAxis = 0;
			else if (std::abs(direction.Y()) >= cosTolerance)
				refinement.parallelAxis = 1;
			else if (std::abs(direction.Z()) >= cosTolerance)
				refinement.parallelAxis = 2;
		}

		edgeRefinements.push_back(refinement);
	}
}
