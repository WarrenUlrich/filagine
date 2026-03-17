#pragma once

#include <filagine/nodes/CameraNode.hpp>
#include <filagine/nodes/EnvironmentNode.hpp>
#include <filagine/nodes/LightNode.hpp>
#include <filagine/nodes/MeshNode.hpp>
#include <filagine/nodes/Node.hpp>

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace filagine {

class SceneTree {
public:
	explicit SceneTree(filament::Engine *engine, std::string name = "Untitled Scene")
	    : _name(std::move(name)), _root(std::make_shared<Node>(engine, "Root")) {}

	[[nodiscard]] const std::string &name() const { return _name; }
	void setName(std::string name) { _name = std::move(name); }

	[[nodiscard]] std::shared_ptr<Node> root() const { return _root; }

	void addNode(std::shared_ptr<Node> child) { _root->addChild(std::move(child)); }

	void addToScene(filament::Scene *scene) { _root->addToScene(scene); }
	void removeFromScene(filament::Scene *scene) { _root->removeFromScene(scene); }

	void process(float dt) { _root->processTree(dt); }

	template <typename T> T *findFirst() { return _root->template findFirst<T>(); }

	template <typename T> std::vector<T *> findAll() {
		std::vector<T *> out;
		_root->template findAll<T>(out);
		return out;
	}

	Node *findByName(const std::string &target) { return _root->findByName(target); }

private:
	std::string _name;
	std::shared_ptr<Node> _root;
};

} // namespace filagine
