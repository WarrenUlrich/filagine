#pragma once

#include <filament/Engine.h>
#include <filament/Scene.h>
#include <filament/TransformManager.h>

#include <math/mat4.h>
#include <math/vec3.h>

#include <utils/Entity.h>
#include <utils/EntityManager.h>

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace filagine {

class Node {
public:
	explicit Node(filament::Engine *engine, std::string name = "Node")
	    : _engine(engine), _name(std::move(name)) {
		_entity = utils::EntityManager::get().create();
		auto &tcm = _engine->getTransformManager();
		tcm.create(_entity);
	}

	virtual ~Node() {
		for (auto &child : _children)
			child->_parent = nullptr;
		_children.clear();

		if (_engine) {
			_engine->getTransformManager().destroy(_entity);
			_engine->destroy(_entity);
		}
		utils::EntityManager::get().destroy(_entity);
	}

	Node(const Node &) = delete;
	Node &operator=(const Node &) = delete;

	[[nodiscard]] const std::string &getName() const { return _name; }
	void setName(std::string name) { _name = std::move(name); }
	[[nodiscard]] utils::Entity entity() const { return _entity; }
	[[nodiscard]] filament::Engine *getEngine() const { return _engine; }

	void setPosition(filament::math::float3 pos) {
		_position = pos;
		flushTransform();
	}

	void setRotation(filament::math::float3 euler) {
		_rotation = euler;
		flushTransform();
	}
	
	void setScale(filament::math::float3 s) {
		_scale = s;
		flushTransform();
	}
	
	void setTransform(filament::math::float3 pos, filament::math::float3 rot,
	                  filament::math::float3 s) {
		_position = pos;
		_rotation = rot;
		_scale = s;
		flushTransform();
	}

	[[nodiscard]] filament::math::float3 getPosition() const { return _position; }
	[[nodiscard]] filament::math::float3 getRotation() const { return _rotation; }
	[[nodiscard]] filament::math::float3 getScale() const { return _scale; }

	[[nodiscard]] filament::math::mat4f getLocalTransform() const { return buildMatrix(); }

	[[nodiscard]] filament::math::mat4f getWorldTransform() const {
		auto &tcm = _engine->getTransformManager();
		auto i = tcm.getInstance(_entity);
		return i ? tcm.getWorldTransform(i) : buildMatrix();
	}

	// ── Hierarchy ──────────────────────────────────────────────────────
	void addChild(std::shared_ptr<Node> child) {
		if (!child || child.get() == this)
			return;
		if (child->_parent)
			child->_parent->removeChild(child);

		child->_parent = this;
		_children.push_back(child);

		auto &tcm = _engine->getTransformManager();
		auto pi = tcm.getInstance(_entity);
		auto ci = tcm.getInstance(child->_entity);
		if (pi && ci)
			tcm.setParent(ci, pi);

		if (_scene)
			child->addToScene(_scene);
	}

	void removeChild(const std::shared_ptr<Node> &child) {
		auto it = std::find(_children.begin(), _children.end(), child);
		if (it == _children.end())
			return;

		if (_scene)
			child->removeFromScene(_scene);

		auto &tcm = _engine->getTransformManager();
		auto ci = tcm.getInstance(child->_entity);
		if (ci)
			tcm.setParent(ci, {});

		child->_parent = nullptr;
		_children.erase(it);
	}

	[[nodiscard]] Node *getParent() const { return _parent; }
	[[nodiscard]] const std::vector<std::shared_ptr<Node>> &getChildren() const {
		return _children;
	}

	/// Find the shared_ptr for a direct child given its raw pointer.
	[[nodiscard]] std::shared_ptr<Node> getChildShared(Node *raw) const {
		for (auto &c : _children)
			if (c.get() == raw)
				return c;
		return nullptr;
	}

	// ── Scene membership ───────────────────────────────────────────────
	virtual void addToScene(filament::Scene *scene) {
		_scene = scene;
		for (auto &child : _children)
			child->addToScene(scene);
	}

	virtual void removeFromScene(filament::Scene *scene) {
		for (auto &child : _children)
			child->removeFromScene(scene);
		_scene = nullptr;
	}

	virtual void ready() {}
	virtual void process(float) {}

	void processTree(float dt) {
		process(dt);
		for (auto &child : _children)
			child->processTree(dt);
	}

	template <typename T> T *findFirst() {
		if (auto *p = dynamic_cast<T *>(this))
			return p;
		for (auto &c : _children)
			if (auto *found = c->template findFirst<T>())
				return found;
		return nullptr;
	}

	template <typename T> void findAll(std::vector<T *> &out) {
		if (auto *p = dynamic_cast<T *>(this))
			out.push_back(p);
		for (auto &c : _children)
			c->template findAll<T>(out);
	}

	Node *findByName(const std::string &target) {
		if (_name == target)
			return this;
		for (auto &c : _children)
			if (auto *found = c->findByName(target))
				return found;
		return nullptr;
	}

protected:
	[[nodiscard]] filament::math::mat4f buildMatrix() const {
		using namespace filament::math;
		return mat4f::translation(_position) *
		       mat4f{mat3f::eulerZYX(_rotation.z, _rotation.y, _rotation.x)} *
		       mat4f::scaling(_scale);
	}

	void flushTransform() {
		auto &tcm = _engine->getTransformManager();
		auto i = tcm.getInstance(_entity);
		if (i)
			tcm.setTransform(i, buildMatrix());
	}

	filament::Engine *_engine;
	utils::Entity _entity{};
	std::string _name;
	Node *_parent = nullptr;
	std::vector<std::shared_ptr<Node>> _children;
	filament::Scene *_scene = nullptr;

	filament::math::float3 _position{0, 0, 0};
	filament::math::float3 _rotation{0, 0, 0};
	filament::math::float3 _scale{1, 1, 1};
};

} // namespace filagine
