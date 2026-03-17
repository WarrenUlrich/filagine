#pragma once

#include <filament/Engine.h>
#include <filament/Material.h>
#include <filament/Texture.h>

#include <filamat/MaterialBuilder.h>
#include <ktxreader/Ktx1Reader.h>

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

namespace filagine {

#ifndef FILAMENT_ENGINE_SOURCE_DIR
#define FILAMENT_ENGINE_SOURCE_DIR "."
#endif

inline std::string assetPath(const char *relative_path) {
	return std::string(FILAMENT_ENGINE_SOURCE_DIR) + "/" + relative_path;
}

inline bool readBinaryFile(const std::string &path, std::vector<uint8_t> &output) {
	std::ifstream stream(path, std::ios::binary | std::ios::ate);
	if (!stream) {
		return false;
	}

	const std::streamsize size = stream.tellg();
	if (size <= 0) {
		return false;
	}

	output.resize(static_cast<size_t>(size));
	stream.seekg(0);
	return stream.read(reinterpret_cast<char *>(output.data()), size).good();
}

inline filament::Texture *loadKtxTexture(filament::Engine *engine, const std::string &path,
                                           bool srgb) {
	std::vector<uint8_t> bytes;
	if (!readBinaryFile(path, bytes)) {
		std::fprintf(stderr, "KTX fail: %s\n", path.c_str());
		return nullptr;
	}

	return ktxreader::Ktx1Reader::createTexture(
	    engine, new image::Ktx1Bundle(bytes.data(), static_cast<uint32_t>(bytes.size())), srgb);
}

inline filament::Material *buildPbrMaterial(filament::Engine *engine) {
	using namespace filamat;

	MaterialBuilder::init();

	MaterialBuilder builder;
	builder.name("PBR")
	    .material(R"MAT(
            void material(inout MaterialInputs m) {
                prepareMaterial(m);
                m.baseColor   = vec4(materialParams.baseColor, 1.0);
                m.metallic    = materialParams.metallic;
                m.roughness   = materialParams.roughness;
                m.reflectance = materialParams.reflectance;
            })MAT")
	    .shading(MaterialBuilder::Shading::LIT)
	    .parameter("baseColor", MaterialBuilder::UniformType::FLOAT3)
	    .parameter("metallic", MaterialBuilder::UniformType::FLOAT)
	    .parameter("roughness", MaterialBuilder::UniformType::FLOAT)
	    .parameter("reflectance", MaterialBuilder::UniformType::FLOAT)
	    .reflectionMode(MaterialBuilder::ReflectionMode::SCREEN_SPACE)
	    .platform(MaterialBuilder::Platform::DESKTOP)
	    .targetApi(targetApiFromBackend(engine->getBackend()));

	auto package = builder.build(engine->getJobSystem());
	MaterialBuilder::shutdown();

	if (!package.isValid()) {
		return nullptr;
	}

	return filament::Material::Builder().package(package.getData(), package.getSize()).build(*engine);
}

} // namespace filagine
