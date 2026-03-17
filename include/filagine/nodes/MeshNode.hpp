#pragma once

#include <filagine/resources/mesh_resource.hpp>
#include <filagine/nodes/Node.hpp>

#include <filament/Box.h>
#include <filament/Engine.h>
#include <filament/IndexBuffer.h>
#include <filament/MaterialInstance.h>
#include <filament/RenderableManager.h>
#include <filament/VertexBuffer.h>

#include <gltfio/AssetLoader.h>
#include <gltfio/FilamentAsset.h>
#include <gltfio/MaterialProvider.h>
#include <gltfio/ResourceLoader.h>
#include <gltfio/TextureProvider.h>
#include <gltfio/materials/uberarchive.h>

#include <geometry/SurfaceOrientation.h>
#include <math/quat.h>
#include <utils/EntityManager.h>

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace filagine {

class MeshNode : public Node {
public:
	explicit MeshNode(filament::Engine *engine, std::string name = "MeshNode")
	    : Node(engine, std::move(name)) {}

	~MeshNode() override {
		destroyRenderable();
	}

	/// Load a GLB file. Material instances come from the glTF material provider.
	void setGlbMesh(std::shared_ptr<filagine::MeshResource> mesh) {
		_meshResource = std::move(mesh);
		_materialInstance = nullptr; // GLB provides its own materials
		rebuildRenderable();
	}

	/// Set a CPU-generated mesh with an explicit material instance.
	void setMesh(std::shared_ptr<filagine::MeshResource> mesh, filament::MaterialInstance *mi) {
		_meshResource = std::move(mesh);
		_materialInstance = mi;
		rebuildRenderable();
	}

	/// Build (or rebuild) the filament renderable on this node's entity.
	void rebuildRenderable() {
		destroyRenderable();

		if (!_meshResource || !_meshResource->valid())
			return;

		if (_meshResource->kind == filagine::MeshResource::Kind::glb_file) {
			if (!createGlbRenderable())
				return;
		} else {
			if (!_materialInstance)
				return;

			if (!createGpuMesh())
				return;

			filament::RenderableManager::Builder(1)
			    .geometry(0, filament::RenderableManager::PrimitiveType::TRIANGLES,
			              _vertexBuffer, _indexBuffer, 0, _indexCount)
			    .material(0, _materialInstance)
			    .boundingBox(_aabb)
			    .receiveShadows(_receiveShadows)
			    .castShadows(_castShadows)
			    .culling(true)
			    .build(*_engine, _entity);

			_hasRenderable = true;
			_renderEntity = _entity;
		}
	}

	void setMaterial(filament::MaterialInstance *mi) {
		_materialInstance = mi;
		if (_hasRenderable) {
			auto &rm = _engine->getRenderableManager();
			auto i = rm.getInstance(_renderEntity);
			if (i) {
				const size_t primitive_count = rm.getPrimitiveCount(i);
				for (size_t p = 0; p < primitive_count; ++p)
					rm.setMaterialInstanceAt(i, p, mi);
			}
		}
	}

	void setCastShadows(bool v) { _castShadows = v; }
	void setReceiveShadows(bool v) { _receiveShadows = v; }

	[[nodiscard]] bool hasRenderable() const { return _hasRenderable; }
	[[nodiscard]] filament::MaterialInstance *materialInstance() const {
		return _materialInstance;
	}
	[[nodiscard]] std::shared_ptr<filagine::MeshResource> mesh() const { return _meshResource; }
	[[nodiscard]] filament::gltfio::FilamentAsset *glbAsset() const { return _glbAsset; }

	// ── Scene membership ───────────────────────────────────────────────
	void addToScene(filament::Scene *scene) override {
		if (_hasRenderable) {
			if (_glbAsset) {
				scene->addEntities(_glbAsset->getEntities(), _glbAsset->getEntityCount());
			} else {
				scene->addEntity(_renderEntity);
			}
		}
		Node::addToScene(scene);
	}

	void removeFromScene(filament::Scene *scene) override {
		if (_glbAsset) {
			scene->removeEntities(_glbAsset->getEntities(), _glbAsset->getEntityCount());
		} else {
			scene->remove(_renderEntity);
		}
		Node::removeFromScene(scene);
	}

private:
	static void free_buffer(void *buffer, size_t, void *) {
		::operator delete(buffer);
	}

	void destroyRenderable() {
		if (!_engine) {
			_hasRenderable = false;
			_renderEntity = _entity;
			_vertexBuffer = nullptr;
			_indexBuffer = nullptr;
			_indexCount = 0;
			_aabb = {};
			return;
		}

		auto &rm = _engine->getRenderableManager();
		if (_hasRenderable && !_glbAsset) {
			rm.destroy(_renderEntity);
		}
		_hasRenderable = false;

		destroyGpuMesh();
		destroyGlb();

		_renderEntity = _entity;
	}

	void destroyGlb() {
		if (_glbAssetLoader) {
			if (_glbAsset)
				_glbAssetLoader->destroyAsset(_glbAsset);
			filament::gltfio::AssetLoader::destroy(&_glbAssetLoader);
		}
		_glbAsset = nullptr;
		_glbAssetLoader = nullptr;

		if (_glbMaterialProvider) {
			_glbMaterialProvider->destroyMaterials();
			delete _glbMaterialProvider;
			_glbMaterialProvider = nullptr;
		}

		if (_glbStbDecoder) {
			delete _glbStbDecoder;
			_glbStbDecoder = nullptr;
		}

		if (_glbKtx2Decoder) {
			delete _glbKtx2Decoder;
			_glbKtx2Decoder = nullptr;
		}
	}

	void destroyGpuMesh() {
		if (!_engine) {
			_vertexBuffer = nullptr;
			_indexBuffer = nullptr;
			_indexCount = 0;
			_aabb = {};
			return;
		}

		if (_vertexBuffer) {
			_engine->destroy(_vertexBuffer);
			_vertexBuffer = nullptr;
		}

		if (_indexBuffer) {
			_engine->destroy(_indexBuffer);
			_indexBuffer = nullptr;
		}

		_indexCount = 0;
		_aabb = {};
	}

	bool createGlbRenderable() {
		if (!_engine || !_meshResource || _meshResource->glbPath.empty())
			return false;

		// Read the GLB file into memory
		std::ifstream file(_meshResource->glbPath, std::ios::binary | std::ios::ate);
		if (!file.is_open())
			return false;

		const auto size = file.tellg();
		if (size <= 0)
			return false;

		std::vector<uint8_t> buffer(static_cast<size_t>(size));
		file.seekg(0, std::ios::beg);
		file.read(reinterpret_cast<char *>(buffer.data()), size);
		file.close();

		// Create the ubershader material provider
		_glbMaterialProvider = filament::gltfio::createUbershaderProvider(
		    _engine, UBERARCHIVE_DEFAULT_DATA, UBERARCHIVE_DEFAULT_SIZE);
		if (!_glbMaterialProvider)
			return false;

		// Create the asset loader
		filament::gltfio::AssetConfiguration config{};
		config.engine = _engine;
		config.materials = _glbMaterialProvider;
		_glbAssetLoader = filament::gltfio::AssetLoader::create(config);
		if (!_glbAssetLoader) {
			destroyGlb();
			return false;
		}

		// Parse the GLB
		_glbAsset = _glbAssetLoader->createAsset(buffer.data(), static_cast<uint32_t>(buffer.size()));
		if (!_glbAsset) {
			destroyGlb();
			return false;
		}

		// Load resources (vertex/index buffers, textures)
		_glbStbDecoder = filament::gltfio::createStbProvider(_engine);
		_glbKtx2Decoder = filament::gltfio::createKtx2Provider(_engine);

		filament::gltfio::ResourceConfiguration resConfig{};
		resConfig.engine = _engine;
		resConfig.normalizeSkinningWeights = true;
		filament::gltfio::ResourceLoader resourceLoader(resConfig);
		resourceLoader.addTextureProvider("image/png", _glbStbDecoder);
		resourceLoader.addTextureProvider("image/jpeg", _glbStbDecoder);
		resourceLoader.addTextureProvider("image/ktx2", _glbKtx2Decoder);
		resourceLoader.loadResources(_glbAsset);

		_glbAsset->releaseSourceData();

		// Parent the asset root under this node's transform
		auto &tcm = _engine->getTransformManager();
		auto parent = tcm.getInstance(_entity);
		auto assetRoot = tcm.getInstance(_glbAsset->getRoot());
		if (parent && assetRoot)
			tcm.setParent(assetRoot, parent);

		// Apply shadow settings to all renderables
		const auto *renderables = _glbAsset->getRenderableEntities();
		const size_t count = _glbAsset->getRenderableEntityCount();
		auto &renderMgr = _engine->getRenderableManager();
		for (size_t i = 0; i < count; ++i) {
			auto ri = renderMgr.getInstance(renderables[i]);
			if (ri) {
				renderMgr.setCastShadows(ri, _castShadows);
				renderMgr.setReceiveShadows(ri, _receiveShadows);
			}
		}

		_hasRenderable = true;
		_renderEntity = _glbAsset->getRoot();

		// Store the bounding box from the asset
		auto aabb = _glbAsset->getBoundingBox();
		_aabb = {aabb.center(), aabb.extent()};

		return true;
	}

	bool createGpuMesh() {
		if (!_engine || !_meshResource || !_meshResource->valid())
			return false;

		const size_t vertex_count = _meshResource->positions.size();
		const size_t index_count = _meshResource->indices.size();

		auto positions = std::make_unique<filament::math::float3[]>(vertex_count);
		auto normals = std::make_unique<filament::math::float3[]>(vertex_count);
		std::copy(_meshResource->positions.begin(), _meshResource->positions.end(), positions.get());
		std::copy(_meshResource->normals.begin(), _meshResource->normals.end(), normals.get());

		auto *orientation = filament::geometry::SurfaceOrientation::Builder()
		                        .vertexCount(vertex_count)
		                        .normals(normals.get())
		                        .build();
		if (!orientation)
			return false;

		auto tangents = std::make_unique<filament::math::quatf[]>(vertex_count);
		orientation->getQuats(tangents.get(), vertex_count);
		delete orientation;

		_vertexBuffer = filament::VertexBuffer::Builder()
		                     .vertexCount(static_cast<uint32_t>(vertex_count))
		                     .bufferCount(2)
		                     .attribute(filament::VertexAttribute::POSITION, 0,
		                                filament::VertexBuffer::AttributeType::FLOAT3)
		                     .attribute(filament::VertexAttribute::TANGENTS, 1,
		                                filament::VertexBuffer::AttributeType::FLOAT4)
		                     .build(*_engine);
		if (!_vertexBuffer)
			return false;

		_vertexBuffer->setBufferAt(
		    *_engine, 0,
		    filament::VertexBuffer::BufferDescriptor(positions.release(),
		                                             vertex_count * sizeof(filament::math::float3),
		                                             free_buffer));

		_vertexBuffer->setBufferAt(
		    *_engine, 1,
		    filament::VertexBuffer::BufferDescriptor(tangents.release(),
		                                             vertex_count * sizeof(filament::math::quatf),
		                                             free_buffer));

		const uint32_t max_index =
		    *std::max_element(_meshResource->indices.begin(), _meshResource->indices.end());
		const bool use_u16 = max_index <= static_cast<uint32_t>(std::numeric_limits<uint16_t>::max());

		_indexBuffer = filament::IndexBuffer::Builder()
		                    .indexCount(static_cast<uint32_t>(index_count))
		                    .bufferType(use_u16 ? filament::IndexBuffer::IndexType::USHORT
		                                        : filament::IndexBuffer::IndexType::UINT)
		                    .build(*_engine);
		if (!_indexBuffer) {
			destroyGpuMesh();
			return false;
		}

		if (use_u16) {
			auto indices = std::make_unique<uint16_t[]>(index_count);
			for (size_t i = 0; i < index_count; ++i)
				indices[i] = static_cast<uint16_t>(_meshResource->indices[i]);
			_indexBuffer->setBuffer(
			    *_engine,
			    filament::IndexBuffer::BufferDescriptor(indices.release(),
			                                           index_count * sizeof(uint16_t), free_buffer));
		} else {
			auto indices = std::make_unique<uint32_t[]>(index_count);
			std::copy(_meshResource->indices.begin(), _meshResource->indices.end(), indices.get());
			_indexBuffer->setBuffer(
			    *_engine,
			    filament::IndexBuffer::BufferDescriptor(indices.release(),
			                                           index_count * sizeof(uint32_t), free_buffer));
		}

		_indexCount = static_cast<uint32_t>(index_count);
		_aabb = _meshResource->aabb;
		return true;
	}

	std::shared_ptr<filagine::MeshResource> _meshResource;
	utils::Entity _renderEntity = _entity;
	filament::VertexBuffer *_vertexBuffer = nullptr;
	filament::IndexBuffer *_indexBuffer = nullptr;
	uint32_t _indexCount = 0;
	filament::Box _aabb{};
	filament::MaterialInstance *_materialInstance = nullptr;

	// gltfio objects (owned, for GLB loading)
	filament::gltfio::AssetLoader *_glbAssetLoader = nullptr;
	filament::gltfio::FilamentAsset *_glbAsset = nullptr;
	filament::gltfio::MaterialProvider *_glbMaterialProvider = nullptr;
	filament::gltfio::TextureProvider *_glbStbDecoder = nullptr;
	filament::gltfio::TextureProvider *_glbKtx2Decoder = nullptr;

	bool _hasRenderable = false;
	bool _castShadows = true;
	bool _receiveShadows = true;
};

} // namespace filagine
