#pragma once

#include <filagine/nodes/Node.hpp>

#include <filament/Camera.h>
#include <math/vec3.h>

namespace filagine {

class CameraNode : public Node {
public:
	explicit CameraNode(filament::Engine *engine, std::string name = "Camera")
	    : Node(engine, std::move(name)) {}

	void setCamera(filament::Camera *cam) { _camera = cam; }
	[[nodiscard]] filament::Camera *camera() const { return _camera; }

	float fovDegrees = 45.0f;
	float nearClip = 0.1f;
	float farClip = 1000.0f;

	void apply(float aspect) {
		if (!_camera)
			return;

		_camera->setProjection(fovDegrees, aspect, nearClip, farClip);
		_camera->setModelMatrix(getWorldTransform());
	}

private:
	filament::Camera *_camera = nullptr;
};

} // namespace filagine
