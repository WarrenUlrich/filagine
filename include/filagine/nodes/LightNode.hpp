#pragma once

#include <filagine/nodes/Node.hpp>

#include <filament/LightManager.h>

#include <math/vec3.h>

#include <string>
#include <utility>

namespace filagine {

class DirectionalLightNode : public Node {
public:
	explicit DirectionalLightNode(filament::Engine *engine,
	                              std::string name = "DirectionalLight")
	    : Node(engine, std::move(name)) {}

	filament::math::float3 color{1.0f, 0.95f, 0.85f};
	float intensity = 110000.0f;
	filament::math::float3 direction{0.6f, -1.0f, -0.8f};
	bool castShadows = true;

	void build() {
		if (_built)
			_engine->getLightManager().destroy(_entity);

		filament::LightManager::Builder(filament::LightManager::Type::DIRECTIONAL)
		    .color(color)
		    .intensity(intensity)
		    .direction(direction)
		    .castShadows(castShadows)
		    .build(*_engine, _entity);

		_built = true;
	}

	/// Called every frame via process_tree – pushes latest values to filament.
	void process(float dt) override {
		if (!_built)
			return;
		auto &lm = _engine->getLightManager();
		auto i = lm.getInstance(_entity);
		if (i) {
			lm.setDirection(i, direction);
			lm.setColor(i, color);
			lm.setIntensity(i, intensity);
		}
		Node::process(dt);
	}

	void addToScene(filament::Scene *scene) override {
		if (!_built)
			build();
		scene->addEntity(_entity);
		Node::addToScene(scene);
	}

	void removeFromScene(filament::Scene *scene) override {
		scene->remove(_entity);
		Node::removeFromScene(scene);
	}

private:
	bool _built = false;
};

class PointLightNode : public Node {
public:
	explicit PointLightNode(filament::Engine *engine, std::string name = "PointLight")
	    : Node(engine, std::move(name)) {}

	filament::math::float3 color{1.0f, 1.0f, 1.0f};
	float intensity = 100000.0f;
	float falloff = 10.0f;
	bool castShadows = false;

	void build() {
		if (_built)
			_engine->getLightManager().destroy(_entity);

		filament::LightManager::Builder(filament::LightManager::Type::POINT)
		    .color(color)
		    .intensity(intensity)
		    .falloff(falloff)
		    .castShadows(castShadows)
		    .build(*_engine, _entity);

		_built = true;
	}

	void process(float dt) override {
		if (!_built)
			return;
		auto &lm = _engine->getLightManager();
		auto i = lm.getInstance(_entity);
		if (i) {
			lm.setColor(i, color);
			lm.setIntensity(i, intensity);
			lm.setFalloff(i, falloff);
		}
		Node::process(dt);
	}

	void addToScene(filament::Scene *scene) override {
		if (!_built)
			build();
		scene->addEntity(_entity);
		Node::addToScene(scene);
	}

	void removeFromScene(filament::Scene *scene) override {
		scene->remove(_entity);
		Node::removeFromScene(scene);
	}

private:
	bool _built = false;
};

} // namespace filagine
