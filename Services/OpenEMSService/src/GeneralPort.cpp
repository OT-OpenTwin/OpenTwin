// @otlicense
// File: GeneralPort.cpp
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

#include "GeneralPort.h"
#include "OTModelEntities/EntityFacetData.h"

#include <cmath>
#include <sstream>
#include <stdexcept>

CartesianFIT2D::MagneticWalls GeneralPort::magneticWalls(const CartesianPortMask& mask, size_t uCells, size_t vCells,
	const std::function<std::string(int, const std::string&)>& boundary)
{
	// Only inherit PMC where the cropped mask reaches a physical mesh wall.
	// Internal cuts and conductors keep the default PEC constraint.
	const int u = (mask.getNormalDirection() + 1) % 3, v = (mask.getNormalDirection() + 2) % 3;
	return {
		mask.getUBegin() == 0 && boundary(u, "min") == "PMC",
		mask.getUEnd() == uCells && boundary(u, "max") == "PMC",
		mask.getVBegin() == 0 && boundary(v, "min") == "PMC",
		mask.getVEnd() == vCells && boundary(v, "max") == "PMC"
	};
}

double GeneralPort::modeFrequency(EntityBase& port, EntityBase& solver)
{
	auto frequency = dynamic_cast<EntityPropertiesDouble*>(port.getProperties().getProperty("Mode frequency"));
	double f = frequency ? frequency->getValue() : 0.;
	if (f == 0.)
	{
		auto minF = dynamic_cast<EntityPropertiesDouble*>(solver.getProperties().getProperty("Fmin"));
		auto maxF = dynamic_cast<EntityPropertiesDouble*>(solver.getProperties().getProperty("Fmax"));
		if (minF && maxF) f = 0.5 * (minF->getValue() + maxF->getValue());
	}
	if (!(f > 0.) || !std::isfinite(f)) throw std::runtime_error("Set a positive mode frequency or solver frequency range.");
	return f;
}

GeneralPort::Plane GeneralPort::determinePlane(const CartesianPortMask::Selection& selection, double step, bool invert)
{
	Plane plane{ -1, 0., false };
	for (const auto& body : selection)
	{
		auto& nodes = body.first->getNodeVector();
		for (auto& triangle : body.first->getTriangleList())
		{
			if (!body.second.count(triangle.getFaceId())) continue;
			auto& p = nodes.at(triangle.getNode(0));
			auto& q = nodes.at(triangle.getNode(1));
			auto& r = nodes.at(triangle.getNode(2));
			double a[3], b[3], n[3];
			for (int d = 0; d < 3; ++d)
			{
				a[d] = q.getCoord(d) - p.getCoord(d);
				b[d] = r.getCoord(d) - p.getCoord(d);
			}
			int axis = 0;
			for (int d = 0; d < 3; ++d)
			{
				const int u = (d + 1) % 3, v = (d + 2) % 3;
				n[d] = a[u] * b[v] - a[v] * b[u];
				if (std::abs(n[d]) > std::abs(n[axis])) axis = d;
			}
			if (n[axis] == 0.) continue;
			// CAD normals point outwards. Excite into the body by default.
			const bool positive = (n[axis] < 0.) != invert;
			if (plane.normal < 0) plane = { axis, p.getCoord(axis), positive };
			if (axis != plane.normal || std::abs(p.getCoord(axis) - plane.position) > step * 1.e-4 ||
				std::abs(a[axis]) > step * 1.e-4 || std::abs(b[axis]) > step * 1.e-4)
				throw std::runtime_error("Select coplanar faces perpendicular to X, Y or Z.");
			if (positive != plane.positive)
				throw std::runtime_error("The selected faces point in opposite directions. Select faces on the same side.");
		}
	}
	if (plane.normal < 0) throw std::runtime_error("No usable port triangles found.");
	return plane;
}

size_t GeneralPort::pmlLayers(const std::string& boundary)
{
	if (boundary == "PML") return 8;
	if (boundary.rfind("PML_", 0) != 0 || boundary.size() <= 4 || boundary.find_first_not_of("0123456789", 4) != std::string::npos)
		return 0;
	return std::stoul(boundary.substr(4));
}

void GeneralPort::validateBoundary(const std::string& port, const Plane& plane, const std::vector<double>& lines,
	const std::string& boundary, double minimumStep)
{
	const std::string side = std::string(1, "XYZ"[plane.normal]) + (plane.positive ? "min" : "max");
	if (lines.size() < 2) throw std::runtime_error(port + ": missing port grid.");
	const double expected = plane.positive ? lines.front() : lines.back();
	if (!std::isfinite(plane.position) || std::abs(plane.position - expected) > 1.e-4 * minimumStep)
	{
		std::ostringstream message;
		message << port << ": the selected port face at " << plane.position << " must lie on " << side
			<< " (" << expected << ") and point into the mesh. Check port direction and mesh boundaries.";
		throw std::runtime_error(message.str());
	}
	if (!pmlLayers(boundary))
		throw std::runtime_error(port + ": " + side + " requires a PML boundary condition (currently " + boundary + ").");
}

namespace
{
	using namespace GeneralPort;
	size_t matchingCells(bool positive, size_t first, size_t count, const std::vector<char>& mask,
		const Cells& reference, const std::vector<OpenEMSMeshFill::Material>& materials, const ReadLayer& readLayer)
	{
		if (!count || mask.size() != reference.size()) throw std::runtime_error("Invalid port cross section.");
		Cells layer;
		for (size_t offset = 1; offset < count; ++offset)
		{
			readLayer(positive ? first + offset : first - offset, layer);
			if (layer.size() != mask.size()) throw std::runtime_error("Inconsistent mesh cross section.");
			for (size_t i = 0; i < mask.size(); ++i)
			{
				if (!mask[i] || reference[i] == layer[i]) continue;
				const auto& a = materials.at(reference[i]);
				const auto& b = materials.at(layer[i]);
				if (a.pec != b.pec || (!a.pec && (a.epsilon != b.epsilon || a.mu != b.mu || a.conductivity != b.conductivity)))
					return offset;
			}
		}
		return count;
	}
}

void GeneralPort::positionPort(Section& section, const std::vector<double>& extendedLines, size_t depth, size_t offset)
{
	if (depth <= offset || extendedLines.size() <= depth + 1) throw std::runtime_error("Insufficient grid depth for waveguide port.");
	auto position = [&](size_t index) {
		return extendedLines[section.plane.positive ? index : extendedLines.size() - 1 - index];
	};
	section.excitationPosition = position(offset);
	section.measurementPosition = position(depth);
}

void GeneralPort::validateHomogeneity(const std::string& port, const Plane& plane, const std::vector<double>& lines,
	size_t excitation, size_t measurement, const std::vector<char>& mask, const Cells& reference,
	const std::vector<OpenEMSMeshFill::Material>& materials, const std::function<void(size_t, Cells&)>& readLayer)
{
	const bool positive = plane.positive;
	if (excitation >= lines.size() || measurement == 0 || measurement >= lines.size() - 1 ||
		(positive ? measurement <= excitation : measurement >= excitation))
		throw std::runtime_error(port + ": insufficient mesh cells for the measurement plane and its adjacent H samples.");
	if (mask.size() != reference.size()) throw std::runtime_error(port + ": inconsistent port mask.");
	const size_t distance = positive ? measurement - excitation : excitation - measurement;
	// The first inward cell defines the mode. NODE_INTERPOLATE also uses
	// the cell immediately beyond the E measurement plane for the H probe.
	const auto offset = matchingCells(positive, positive ? excitation : excitation - 1, distance + 1,
		mask, reference, materials, readLayer);
	if (offset <= distance)
	{
		const size_t line = positive ? excitation + offset : excitation - offset;
		std::ostringstream message;
		message << port << ": material or PEC geometry changes at " << "XYZ"[plane.normal]
			<< " = " << lines[line] << " after " << offset << " homogeneous cells. The port needs "
			<< distance << " cells to the measurement plane plus one for the H probe. Extend the uniform port section.";
		throw std::runtime_error(message.str());
	}
}
