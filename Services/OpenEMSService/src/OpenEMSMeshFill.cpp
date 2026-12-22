// @otlicense
// File: OpenEMSMeshFill.cpp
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

#include "OpenEMSMeshFill.h"

#include "OTCartesianMesh/CartesianMeshFill.h"
#include "OTModelEntities/EntityMeshCartesianData.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <map>
#include <stdexcept>
#include <unordered_map>

namespace
{
	using Point = std::array<double, 3>;
	using Grid = std::array<const std::vector<double>*, 3>;

	struct Face
	{
		size_t node;
		uint32_t component;
		int normal; // Signed axis: +/-1, +/-2, +/-3.
	};

	// Label face-connected PEC regions while streaming XY planes. A new
	// component can join several earlier ones; retain just its boundary quads.
	class PecSurface
	{
	public:
		explicit PecSurface(const Grid& grid) : m_grid(grid),
			m_nx(grid[0]->size() - 1), m_ny(grid[1]->size() - 1),
			m_stride{ 1, m_nx + 1, (m_nx + 1) * (m_ny + 1) },
			m_labels(m_nx * m_ny, 0) {}

		void addPlane(size_t z, const std::vector<CartesianMeshFill::ItemIndex>& plane,
			const std::vector<OpenEMSMeshFill::Material>& materials)
		{
			for (size_t y = 0; y < m_ny; y++)
			{
				for (size_t x = 0; x < m_nx; x++)
				{
					const size_t i = x + m_nx * y;
					const size_t node = x + m_stride[1] * y + m_stride[2] * z;
					// Before overwriting this entry it still belongs to the previous plane.
					const uint32_t previous[] = { x ? m_labels[i - 1] : 0, y ? m_labels[i - m_nx] : 0, m_labels[i] };
					uint32_t label = 0;
					if (materials[plane[i]].pec)
					{
						for (uint32_t neighbor : previous)
						{
							if (!neighbor) continue;
							const uint32_t other = root(neighbor);
							if (label) m_parent[other] = label;
							else label = other;
						}
						if (!label)
						{
							if (m_parent.size() > UINT32_MAX) throw std::overflow_error("Too many PEC components");
							label = static_cast<uint32_t>(m_parent.size());
							m_parent.push_back(label);
						}
					}
					m_labels[i] = label;
					if (!label && !previous[0] && !previous[1] && !previous[2]) continue;

					const size_t cell[] = { x, y, z };
					for (int axis = 0; axis < 3; axis++)
					{
						if (label && !previous[axis]) m_faces.push_back({ node, label, -(axis + 1) });
						if (!label && previous[axis]) m_faces.push_back({ node, previous[axis], axis + 1 });
						if (label && cell[axis] + 2 == m_grid[axis]->size())
						{
							m_faces.push_back({ node + m_stride[axis], label, axis + 1 });
						}
					}
				}
			}
		}

		size_t write(const std::filesystem::path& directory, double clearance)
		{
			for (auto& face : m_faces) face.component = root(face.component);
			std::sort(m_faces.begin(), m_faces.end(), [](const Face& a, const Face& b) {
				return a.component < b.component;
			});
			size_t count = 0;
			for (size_t first = 0; first < m_faces.size();)
			{
				size_t end = first + 1;
				while (end < m_faces.size() && m_faces[end].component == m_faces[first].component) end++;
				writeSolid(directory / ("pec_" + std::to_string(count++) + ".stl"), first, end, clearance);
				first = end;
			}
			return count;
		}

	private:
		uint32_t root(uint32_t label)
		{
			while (m_parent[label] != label)
			{
				m_parent[label] = m_parent[m_parent[label]];
				label = m_parent[label];
			}
			return label;
		}

		std::array<size_t, 4> corners(const Face& face) const
		{
			const int axis = std::abs(face.normal) - 1;
			const size_t u = m_stride[(axis + (face.normal > 0 ? 1 : 2)) % 3];
			const size_t v = m_stride[(axis + (face.normal > 0 ? 2 : 1)) % 3];
			return { face.node, face.node + u, face.node + u + v, face.node + v };
		}

		void writeSolid(const std::filesystem::path& path, size_t first, size_t end, double clearance) const
		{
			// For Cartesian normals moveMergedNodesOutward reduces to one signed
			// clearance per incident axis. Grid node IDs replace fuzzy point merging.
			std::unordered_map<size_t, std::array<int, 3>> offsets;
			for (size_t i = first; i < end; i++)
			{
				const auto& face = m_faces[i];
				const int sign = face.normal > 0 ? 1 : -1;
				for (auto node : corners(face))
				{
					int& offset = offsets[node][std::abs(face.normal) - 1];
					if (offset && offset != sign)
					{
						throw std::runtime_error("Self-contact in PEC surface. Refine the mesh or select Geometry (STL).");
					}
					offset = sign;
				}
			}

			std::ofstream out;
			out.exceptions(std::ios::badbit | std::ios::failbit);
			out.open(path);
			out << std::scientific << std::setprecision(9) << "solid pec\n";
			for (size_t i = first; i < end; i++)
			{
				const auto& face = m_faces[i];
				Point normal{};
				normal[std::abs(face.normal) - 1] = face.normal > 0 ? 1. : -1.;
				const auto nodes = corners(face);
				std::array<Point, 4> points;
				for (size_t j = 0; j < nodes.size(); j++)
				{
					const auto& offset = offsets.at(nodes[j]);
					for (int axis = 0; axis < 3; axis++)
					{
						const auto& lines = *m_grid[axis];
						const double value = lines[(nodes[j] / m_stride[axis]) % lines.size()];
						const double moved = value + clearance * offset[axis];
						if (offset[axis] && (static_cast<float>(moved) - value) * offset[axis] <= 0.)
						{
							throw std::runtime_error("Insufficient STL precision for PEC clearance. Move the model closer to the origin.");
						}
						points[j][axis] = moved;
					}
				}
				for (int j = 1; j <= 2; j++)
				{
					out << "  facet normal " << normal[0] << ' ' << normal[1] << ' ' << normal[2] << "\n    outer loop\n";
					for (int k : { 0, j, j + 1 })
					{
						out << "      vertex " << points[k][0] << ' ' << points[k][1] << ' ' << points[k][2] << '\n';
					}
					out << "    endloop\n  endfacet\n";
				}
			}
			out << "endsolid pec\n";
			out.close();
		}

		Grid m_grid;
		size_t m_nx, m_ny;
		std::array<size_t, 3> m_stride;
		std::vector<uint32_t> m_labels;
		std::vector<uint32_t> m_parent{ 0 };
		std::vector<Face> m_faces;
	};
}

void OpenEMSMeshFill::Extension::request(int axis, bool positive, size_t count)
{
	auto& side = cells.at(2 * axis + (positive ? 0 : 1));
	side = std::max(side, count);
}

void OpenEMSMeshFill::Extension::requestMicrostrip(int axis, bool positive, double height, double betaPerUnit, size_t pml)
{
	if (!(height > 0.) || !std::isfinite(height) || !(betaPerUnit > 0.) || !std::isfinite(betaPerUnit))
		throw std::invalid_argument("Invalid microstrip height or propagation constant.");
	auto& side = grading.at(2 * axis + (positive ? 0 : 1));
	side.length = std::max(side.length, 6. * height);
	const double limit = 2. * std::acos(-1.) / (40. * betaPerUnit);
	side.maxStep = side.maxStep ? std::min(side.maxStep, limit) : limit;
	side.pml = std::max({ side.pml, pml, size_t(12) });
}

void OpenEMSMeshFill::Extension::prepare(int axis, const std::vector<double>& original)
{
	if (original.size() < 2) throw std::invalid_argument("Missing Cartesian grid interval");
	for (int end = 0; end < 2; ++end)
	{
		const auto face = 2 * axis + end;
		auto& side = grading.at(face);
		if (!side.pml) continue;
		auto& offsets = side.offsets;
		offsets.clear();
		const auto i = end ? original.size() - 2 : 0;
		double step = original[i+1] - original[i];
		if (!(step > 0.) || !std::isfinite(step) || !(side.maxStep > 0.))
			throw std::invalid_argument("Invalid microstrip grid interval.");
		// Preserve the H-probe spacing at the original boundary. Grow only
		// between measurement and source, then continue uniformly into PML.
		double distance = 0.;
		do
		{
			if (!offsets.empty()) step = std::min(1.3 * step, side.maxStep);
			if (!(distance + step > distance)) throw std::runtime_error("Invalid microstrip extension.");
			distance += step;
			offsets.push_back(distance);
		} while (distance < side.length * (1. - 1.e-12));
		for (size_t j = 1; j <= side.pml + 2; ++j) offsets.push_back(distance + j * step);
		cells[face] = offsets.size();
	}
}

std::vector<double> OpenEMSMeshFill::Extension::lines(int axis, const std::vector<double>& original) const
{
	if (original.size() < 2) throw std::invalid_argument("Missing Cartesian grid interval");
	const size_t low = cells.at(2 * axis), high = cells.at(2 * axis + 1);
	std::vector<double> result;
	result.reserve(original.size() + low + high);
	auto offset = [&](int end, size_t i) {
		const auto& offsets = grading[2 * axis + end].offsets;
		const size_t k = end ? original.size() - 2 : 0;
		return offsets.empty() ? i * (original[k+1] - original[k]) : offsets.at(i-1);
	};
	for (size_t i = low; i > 0; --i) result.push_back(original.front() - offset(0, i));
	result.insert(result.end(), original.begin(), original.end());
	for (size_t i = 1; i <= high; ++i) result.push_back(original.back() + offset(1, i));
	return result;
}

void OpenEMSMeshFill::Extension::report(const Grid& original, const std::string& unit, std::ostream& command) const
{
	if (cells == std::array<size_t, 6>{}) return;
	size_t before = 1, after = 1;
	command << "print('Simulation domain automatically extended for waveguide ports:')\n";
	for (int axis = 0; axis < 3; ++axis)
	{
		const auto& grid = *original[axis];
		before *= grid.size() - 1;
		after *= grid.size() - 1 + cells[2 * axis] + cells[2 * axis + 1];
		for (int end = 0; end < 2; ++end)
		{
			const size_t count = cells[2 * axis + end];
			if (!count) continue;
			const size_t i = end ? grid.size() - 2 : 0;
			const auto& side = grading[2 * axis + end];
			const double length = side.offsets.empty() ? count * (grid[i+1] - grid[i]) : side.offsets.back();
			std::ostringstream distance;
			distance << (length < 0.01 ? std::scientific : std::fixed) << std::setprecision(2) << length;
			command << "print('  " << "XYZ"[axis] << (end ? "max" : "min") << ": " << count
				<< " additional cells (" << distance.str() << " " << unit << ")')\n";
		}
	}
	std::ostringstream increase;
	increase << std::fixed << std::setprecision(2) << 100. * (after - before) / before;
	command << "print('Total cells: " << before << " -> " << after << " (+" << increase.str()
		<< "%). Port reference planes remain unchanged.', flush=True)\n";
}

void OpenEMSMeshFill::writeGeometry(EntityMeshCartesianData& mesh, const std::vector<EntityMeshCartesianItem*>& items,
	const std::vector<Material>& materials, const std::string& directory, std::ostream& command, const Extension& extension)
{
	if (items.empty() || materials.size() != items.size() + 1 || !materials.front().pec)
	{
		throw std::invalid_argument("Incomplete Cartesian mesh material mapping");
	}
	const auto x = extension.lines(0, mesh.getMeshLinesX());
	const auto y = extension.lines(1, mesh.getMeshLinesY());
	const auto zLines = extension.lines(2, mesh.getMeshLinesZ());
	const Grid grid{ &x, &y, &zLines };
	for (auto lines : grid)
	{
		for (size_t i = 1; i < lines->size(); i++)
		{
			if (!(static_cast<float>((*lines)[i]) > static_cast<float>((*lines)[i - 1])))
			{
				throw std::runtime_error("Mesh lines collapse at HDF5 float precision. Select Geometry (STL).");
			}
		}
	}

	CartesianMeshFill fill(mesh, items);
	PecSurface surface(grid);
	const std::filesystem::path folder(directory);
	std::ofstream indices;
	indices.exceptions(std::ios::badbit | std::ios::failbit);
	indices.open(folder / "meshfill.bin", std::ios::binary);

	// Only used, distinct material tuples occupy slots in the uint8 database.
	// PEC is enforced separately by the higher-priority metal surfaces.
	using Properties = std::array<double, 4>;
	std::map<Properties, size_t> lookup;
	std::vector<Properties> table;
	std::vector<int> mapping(materials.size(), -1);
	std::vector<CartesianMeshFill::ItemIndex> plane;
	std::vector<uint8_t> bytes;
	// Clamp each coordinate independently so intersecting extensions also
	// replicate the original edge and corner cells. Keep streaming XY slices.
	const auto& pad = extension.cells;
	const size_t nx = mesh.getMeshLinesX().size() - 1, ny = mesh.getMeshLinesY().size() - 1;
	const size_t nz = mesh.getMeshLinesZ().size() - 1;
	std::vector<CartesianMeshFill::ItemIndex> source;
	for (size_t z = 0; z + 1 < zLines.size(); z++)
	{
		if (z == 0 || (z > pad[4] && z < pad[4] + nz))
		{
			const size_t original = z == 0 ? 0 : z - pad[4];
			if (!(pad[0] || pad[1] || pad[2] || pad[3])) fill.createPlaneFill(original, plane);
			else
			{
				fill.createPlaneFill(original, source);
				plane.resize((x.size() - 1) * (y.size() - 1));
				for (size_t j = 0; j + 1 < y.size(); ++j)
				{
					const size_t row = std::clamp(j, pad[2], pad[2] + ny - 1) - pad[2];
					const auto first = source.begin() + row * nx;
					auto dest = plane.begin() + j * (x.size() - 1);
					dest = std::fill_n(dest, pad[0], *first);
					dest = std::copy_n(first, nx, dest);
					std::fill_n(dest, pad[1], *(first + nx - 1));
				}
			}
		}
		surface.addPlane(z, plane, materials);
		bytes.resize(plane.size());
		for (size_t i = 0; i < plane.size(); i++)
		{
			int& id = mapping[plane[i]];
			if (id < 0)
			{
				const Material& m = materials[plane[i]];
				const Properties values = m.pec ? Properties{ 1., 1., 0., 0. } :
					Properties{ m.epsilon, m.mu, m.conductivity, m.density };
				auto entry = lookup.emplace(values, table.size());
				if (entry.second) table.push_back(values);
				if (table.size() > 256) throw std::runtime_error("CSXCAD DiscMaterial supports at most 256 material entries");
				id = static_cast<int>(entry.first->second);
			}
			bytes[i] = static_cast<uint8_t>(id);
		}
		indices.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
	}
	indices.close();

	const size_t solids = surface.write(folder, 1.e-3 * mesh.getSmallestStepWidth());
	command << "\n# Cartesian MeshFill: XYZ grid boundaries, ZYX cell indices (X fastest)\n"
		<< "import h5py\n"
		<< "material_table = np.array([\n";
	for (const auto& values : table)
	{
		command << "    [" << values[0] << ", " << values[1] << ", " << values[2] << ", " << values[3] << "],\n";
	}
	command << R"PY(], dtype=np.float32)
mesh_path = Path(Sim_Path) / 'meshfill.h5'
mesh_axes = [np.asarray(mesh.GetLines(axis)) for axis in range(3)]
nx, ny, nz = (len(lines) for lines in mesh_axes)
cell_shape = (nz-1, ny-1, nx-1)
print('Cartesian MeshFill:')
print(f'  Cells:       {nx-1} x {ny-1} x {nz-1} = {(nx-1)*(ny-1)*(nz-1):,}')
print(f'  Grid points: {nx} x {ny} x {nz} = {nx*ny*nz:,}')
print(f'  Materials:   {len(material_table)}')
with open(Path(Sim_Path) / 'meshfill.bin', 'rb') as raw, h5py.File(mesh_path, 'w') as h5:
    h5.attrs['Version'] = np.float64(2.)
    for axis, lines in zip('xyz', mesh_axes):
        h5['mesh/' + axis] = lines.astype(np.float32)
    cells = h5.create_dataset('DiscData', shape=cell_shape, dtype=np.uint8)
    cells.attrs['DB_Size'] = np.int32(len(material_table))
    for column, key in enumerate(('epsR', 'mueR', 'kappa', 'density')):
        cells.attrs[key] = material_table[:, column]
    cells.attrs['sigma'] = np.zeros(len(material_table), dtype=np.float32)
    for z in range(cell_shape[0]):
        cells[z] = np.fromfile(raw, dtype=np.uint8, count=cell_shape[1]*cell_shape[2]).reshape(cell_shape[1:])
    if raw.read(1):
        raise ValueError('MeshFill dimensions do not match the solver grid')
mesh_material = CSX.AddDiscMaterial('OpenTwinMeshFill', filename=str(mesh_path), filetype=0, scale=1.0, use_db_background=True)
mesh_material.AddBox([line[0] for line in mesh_axes], [line[-1] for line in mesh_axes], priority=1)
)PY";
	if (solids)
	{
		command << "mesh_pec = CSX.AddMetal('OpenTwinPEC')\n"
			<< "for solid in range(" << solids << "):\n"
			<< "    pec_file = Path(Sim_Path) / f'pec_{solid}.stl'\n"
			<< "    mesh_pec.AddPolyhedronReader(str(pec_file), priority=2).ReadFile()\n";
	}
}
