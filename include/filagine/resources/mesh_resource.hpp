#pragma once

#include <filagine/resources/resource.hpp>

#include <filament/Box.h>

#include <math/vec3.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

namespace filagine {

class MeshResource : public Resource {
public:
	enum class Kind {
		cpu,
		glb_file,
	};

	Kind kind = Kind::cpu;
	std::vector<filament::math::float3> positions;
	std::vector<filament::math::float3> normals;
	std::vector<uint32_t> indices;
	filament::Box aabb{};
	std::string glbPath;

	[[nodiscard]] bool valid() const {
		if (kind == Kind::glb_file)
			return !glbPath.empty();
		return !positions.empty() && positions.size() == normals.size() && !indices.empty();
	}

	static std::shared_ptr<MeshResource> make(std::vector<filament::math::float3> positions,
	                                          std::vector<filament::math::float3> normals,
	                                          std::vector<uint32_t> indices,
	                                          filament::Box aabb = {}) {
		auto mesh = std::make_shared<MeshResource>();
		mesh->kind = Kind::cpu;
		mesh->positions = std::move(positions);
		mesh->normals = std::move(normals);
		mesh->indices = std::move(indices);
		mesh->aabb = aabb;
		return mesh;
	}

	static std::shared_ptr<MeshResource> makeGlb(std::string path) {
		auto mesh = std::make_shared<MeshResource>();
		mesh->kind = Kind::glb_file;
		mesh->glbPath = std::move(path);
		return mesh;
	}

	static std::shared_ptr<MeshResource> makeSphere(float radius, int stacks, int slices) {
		return std::make_shared<MeshResource>(createSphere(radius, stacks, slices));
	}

	static std::shared_ptr<MeshResource> makePlane(float size) {
		return std::make_shared<MeshResource>(createPlane(size));
	}

	static std::shared_ptr<MeshResource> makeCube(float size) {
		return std::make_shared<MeshResource>(createCube(size));
	}

private:
	static MeshResource createSphere(float radius, int stacks, int slices) {
		MeshResource resource;
		const int vertex_count = (stacks + 1) * (slices + 1);
		const int index_count = stacks * slices * 6;

		resource.positions.resize(static_cast<size_t>(vertex_count));
		resource.normals.resize(static_cast<size_t>(vertex_count));
		resource.indices.resize(static_cast<size_t>(index_count));
		resource.aabb = {{0.0f, 0.0f, 0.0f}, {radius, radius, radius}};

		for (int i = 0; i <= stacks; ++i) {
			const float phi =
			    std::numbers::pi_v<float> * static_cast<float>(i) / static_cast<float>(stacks);
			const float sin_phi = std::sin(phi);
			const float cos_phi = std::cos(phi);

			for (int j = 0; j <= slices; ++j) {
				const float theta =
				    2.0f * std::numbers::pi_v<float> * static_cast<float>(j) / static_cast<float>(slices);
				const int vertex_index = i * (slices + 1) + j;
				filament::math::float3 normal{sin_phi * std::cos(theta), cos_phi,
				                              sin_phi * std::sin(theta)};
				resource.normals[static_cast<size_t>(vertex_index)] = normal;
				resource.positions[static_cast<size_t>(vertex_index)] = normal * radius;
			}
		}

		int index_write = 0;
		for (int i = 0; i < stacks; ++i) {
			for (int j = 0; j < slices; ++j) {
				const uint32_t a = static_cast<uint32_t>(i * (slices + 1) + j);
				const uint32_t b = static_cast<uint32_t>(a + slices + 1);

				resource.indices[static_cast<size_t>(index_write++)] = a;
				resource.indices[static_cast<size_t>(index_write++)] = a + 1;
				resource.indices[static_cast<size_t>(index_write++)] = b;
				resource.indices[static_cast<size_t>(index_write++)] = a + 1;
				resource.indices[static_cast<size_t>(index_write++)] = b + 1;
				resource.indices[static_cast<size_t>(index_write++)] = b;
			}
		}

		return resource;
	}

	static MeshResource createPlane(float size) {
		MeshResource resource;
		resource.positions = {
		    {-size, 0.0f, -size},
		    {size, 0.0f, -size},
		    {size, 0.0f, size},
		    {-size, 0.0f, size},
		};
		resource.normals = {
		    {0.0f, 1.0f, 0.0f},
		    {0.0f, 1.0f, 0.0f},
		    {0.0f, 1.0f, 0.0f},
		    {0.0f, 1.0f, 0.0f},
		};
		resource.indices = {0, 3, 2, 0, 2, 1};
		resource.aabb = {{0.0f, 0.0f, 0.0f}, {size, 0.01f, size}};
		return resource;
	}

	static MeshResource createCube(float size) {
		MeshResource resource;
		const float h = size * 0.5f;

		constexpr int vertex_count = 24;
		resource.positions.resize(vertex_count);
		resource.normals.resize(vertex_count);
		resource.indices.resize(36);
		resource.aabb = {{-h, -h, -h}, {h, h, h}};

		resource.positions[0] = {-h, h, -h};
		resource.normals[0] = {0, 1, 0};
		resource.positions[1] = {h, h, -h};
		resource.normals[1] = {0, 1, 0};
		resource.positions[2] = {h, h, h};
		resource.normals[2] = {0, 1, 0};
		resource.positions[3] = {-h, h, h};
		resource.normals[3] = {0, 1, 0};
		resource.positions[4] = {-h, -h, h};
		resource.normals[4] = {0, -1, 0};
		resource.positions[5] = {h, -h, h};
		resource.normals[5] = {0, -1, 0};
		resource.positions[6] = {h, -h, -h};
		resource.normals[6] = {0, -1, 0};
		resource.positions[7] = {-h, -h, -h};
		resource.normals[7] = {0, -1, 0};
		resource.positions[8] = {-h, -h, h};
		resource.normals[8] = {0, 0, 1};
		resource.positions[9] = {h, -h, h};
		resource.normals[9] = {0, 0, 1};
		resource.positions[10] = {h, h, h};
		resource.normals[10] = {0, 0, 1};
		resource.positions[11] = {-h, h, h};
		resource.normals[11] = {0, 0, 1};
		resource.positions[12] = {h, -h, -h};
		resource.normals[12] = {0, 0, -1};
		resource.positions[13] = {-h, -h, -h};
		resource.normals[13] = {0, 0, -1};
		resource.positions[14] = {-h, h, -h};
		resource.normals[14] = {0, 0, -1};
		resource.positions[15] = {h, h, -h};
		resource.normals[15] = {0, 0, -1};
		resource.positions[16] = {h, -h, h};
		resource.normals[16] = {1, 0, 0};
		resource.positions[17] = {h, -h, -h};
		resource.normals[17] = {1, 0, 0};
		resource.positions[18] = {h, h, -h};
		resource.normals[18] = {1, 0, 0};
		resource.positions[19] = {h, h, h};
		resource.normals[19] = {1, 0, 0};
		resource.positions[20] = {-h, -h, -h};
		resource.normals[20] = {-1, 0, 0};
		resource.positions[21] = {-h, -h, h};
		resource.normals[21] = {-1, 0, 0};
		resource.positions[22] = {-h, h, h};
		resource.normals[22] = {-1, 0, 0};
		resource.positions[23] = {-h, h, -h};
		resource.normals[23] = {-1, 0, 0};

		int idx = 0;
		for (int face = 0; face < 6; ++face) {
			const uint32_t base = static_cast<uint32_t>(face * 4);
			resource.indices[static_cast<size_t>(idx++)] = base;
			resource.indices[static_cast<size_t>(idx++)] = base + 1;
			resource.indices[static_cast<size_t>(idx++)] = base + 2;
			resource.indices[static_cast<size_t>(idx++)] = base;
			resource.indices[static_cast<size_t>(idx++)] = base + 2;
			resource.indices[static_cast<size_t>(idx++)] = base + 3;
		}

		return resource;
	}
};

} // namespace filagine
