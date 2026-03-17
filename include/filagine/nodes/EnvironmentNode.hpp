#pragma once

#include <filagine/nodes/Node.hpp>

#include <filament/ColorGrading.h>
#include <filament/IndirectLight.h>
#include <filament/Skybox.h>
#include <filament/Texture.h>
#include <filament/View.h>

#include <ktxreader/Ktx1Reader.h>

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

namespace filagine {

class EnvironmentNode : public Node {
public:
	explicit EnvironmentNode(filament::Engine *engine, std::string name = "Environment")
	    : Node(engine, std::move(name)) {}

	~EnvironmentNode() override { destroyResources(); }

	void setView(filament::View *view) { _view = view; }
	[[nodiscard]] filament::View *getView() const { return _view; }

	std::string iblPath;
	std::string skyboxPath;
	float iblIntensity = 10000.0f;
	bool showSun = true;

	filament::View::AntiAliasing antiAliasing = filament::View::AntiAliasing::NONE;
	filament::View::TemporalAntiAliasingOptions taaOptions = {};
	filament::View::AmbientOcclusionOptions aoOptions = {};
	filament::View::MultiSampleAntiAliasingOptions msaaOptions = {};
	filament::View::DynamicResolutionOptions dynamicResolutionOptions = {};
	filament::View::BloomOptions bloomOptions = {};
	filament::View::FogOptions fogOptions = {};
	filament::View::ScreenSpaceReflectionsOptions ssrOptions = {
	    .thickness = 0.1f, .bias = 0.01f, .maxDistance = 3.0f, .stride = 2.0f, .enabled = true};

	filament::Texture *iblTexture = nullptr;
	filament::Texture *skyTexture = nullptr;
	filament::IndirectLight *indirectLight = nullptr;
	filament::Skybox *skybox = nullptr;
	bool needsBuild = true;

	void process(float) override {
		syncResources();
		syncViewOptions();
	}

	void destroyResources() {
		if (!_engine)
			return;
		if (skybox) {
			_engine->destroy(skybox);
			skybox = nullptr;
		}
		if (indirectLight) {
			_engine->destroy(indirectLight);
			indirectLight = nullptr;
		}
		if (skyTexture) {
			_engine->destroy(skyTexture);
			skyTexture = nullptr;
		}
		if (iblTexture) {
			_engine->destroy(iblTexture);
			iblTexture = nullptr;
		}
		needsBuild = true;
	}

private:
	filament::View *_view = nullptr;

	void syncResources() {
		if (!needsBuild || !_scene)
			return;

		if (!iblTexture && !iblPath.empty()) {
			iblTexture = loadKtx(iblPath);
		}
		if (iblTexture && !indirectLight) {
			indirectLight = filament::IndirectLight::Builder()
			                    .reflections(iblTexture)
			                    .intensity(iblIntensity)
			                    .build(*_engine);
			_scene->setIndirectLight(indirectLight);
		}

		if (!skyTexture && !skyboxPath.empty()) {
			skyTexture = loadKtx(skyboxPath);
		}
		if (skyTexture && !skybox) {
			skybox = filament::Skybox::Builder().environment(skyTexture).showSun(showSun).build(*_engine);
			_scene->setSkybox(skybox);
		}

		needsBuild = false;
	}

	void syncViewOptions() {
		if (!_view)
			return;

		_view->setAmbientOcclusionOptions(aoOptions);
		_view->setMultiSampleAntiAliasingOptions(msaaOptions);
		_view->setAntiAliasing(antiAliasing);
		_view->setTemporalAntiAliasingOptions(taaOptions);
		_view->setDynamicResolutionOptions(dynamicResolutionOptions);
		_view->setBloomOptions(bloomOptions);
		_view->setFogOptions(fogOptions);
		_view->setScreenSpaceReflectionsOptions(ssrOptions);
	}

	filament::Texture *loadKtx(const std::string &path) {
		std::vector<uint8_t> bytes;
		{
			std::ifstream stream(path, std::ios::binary | std::ios::ate);
			if (!stream) {
				std::fprintf(stderr, "KTX fail: %s\n", path.c_str());
				return nullptr;
			}
			const auto size = stream.tellg();
			if (size <= 0)
				return nullptr;
			bytes.resize(static_cast<size_t>(size));
			stream.seekg(0);
			if (!stream.read(reinterpret_cast<char *>(bytes.data()), size))
				return nullptr;
		}
		return ktxreader::Ktx1Reader::createTexture(
		    _engine, new image::Ktx1Bundle(bytes.data(), static_cast<uint32_t>(bytes.size())), false);
	}
};

} // namespace filagine
