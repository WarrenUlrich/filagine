#pragma once

#include <filagine/nodes/CameraNode.hpp>
#include <filagine/nodes/EnvironmentNode.hpp>
#include <filagine/nodes/LightNode.hpp>
#include <filagine/nodes/MeshNode.hpp>
#include <filagine/nodes/Node.hpp>
#include <filagine/ui/editor_state.hpp>

#include <imgui.h>
#include <math/vec3.h>

namespace filagine::ui {

class InspectorPanel {
public:
	void draw(EditorState &state) {
		ImGui::Begin("Inspector");

		if (!state.selected) {
			ImGui::TextDisabled("No node selected");
			ImGui::End();
			return;
		}

		auto *n = state.selected;

		drawHeader(n);
		ImGui::Separator();
		drawTransform(n);

		if (auto *cam = dynamic_cast<CameraNode *>(n))
			drawCamera(cam);
		if (auto *dir = dynamic_cast<DirectionalLightNode *>(n))
			drawDirectionalLight(dir);
		if (auto *pt = dynamic_cast<PointLightNode *>(n))
			drawPointLight(pt);
		if (auto *mesh = dynamic_cast<MeshNode *>(n))
			drawMesh(mesh);
		if (auto *env = dynamic_cast<EnvironmentNode *>(n))
			drawEnvironment(env);

		ImGui::End();
	}

private:
	void drawHeader(Node *n) {
		static char name_buf[256];
		auto &name = n->getName();
		std::snprintf(name_buf, sizeof(name_buf), "%s", name.c_str());
		ImGui::SetNextItemWidth(-1);
		if (ImGui::InputText("##Name", name_buf, sizeof(name_buf),
		                     ImGuiInputTextFlags_EnterReturnsTrue))
			n->setName(name_buf);
	}

	void drawTransform(Node *n) {
		if (!ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen))
			return;

		auto pos = n->getPosition();
		auto rot = n->getRotation();
		auto scl = n->getScale();

		if (ImGui::DragFloat3("Position", &pos.x, 0.05f))
			n->setPosition(pos);
		if (ImGui::DragFloat3("Rotation", &rot.x, 0.01f))
			n->setRotation(rot);
		if (ImGui::DragFloat3("Scale", &scl.x, 0.01f))
			n->setScale(scl);
	}

	void drawCamera(CameraNode *cam) {
		if (!ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen))
			return;

		ImGui::DragFloat("FOV", &cam->fovDegrees, 0.5f, 1.0f, 179.0f);
		ImGui::DragFloat("Near", &cam->nearClip, 0.01f, 0.001f, 100.0f);
		ImGui::DragFloat("Far", &cam->farClip, 1.0f, 1.0f, 100000.0f);
	}

	void drawDirectionalLight(DirectionalLightNode *light) {
		if (!ImGui::CollapsingHeader("Directional Light", ImGuiTreeNodeFlags_DefaultOpen))
			return;

		ImGui::ColorEdit3("Color", &light->color.x);
		ImGui::DragFloat("Intensity", &light->intensity, 100.0f, 0.0f, 500000.0f);
		ImGui::DragFloat3("Direction", &light->direction.x, 0.01f);
		ImGui::Checkbox("Cast Shadows", &light->castShadows);
	}

	void drawPointLight(PointLightNode *light) {
		if (!ImGui::CollapsingHeader("Point Light", ImGuiTreeNodeFlags_DefaultOpen))
			return;

		ImGui::ColorEdit3("Color", &light->color.x);
		ImGui::DragFloat("Intensity", &light->intensity, 100.0f, 0.0f, 500000.0f);
		ImGui::DragFloat("Falloff", &light->falloff, 0.1f, 0.0f, 1000.0f);
		ImGui::Checkbox("Cast Shadows", &light->castShadows);
	}

	void drawMesh(MeshNode *mesh) {
		if (!ImGui::CollapsingHeader("Mesh", ImGuiTreeNodeFlags_DefaultOpen))
			return;

		ImGui::Text("Renderable: %s", mesh->hasRenderable() ? "Yes" : "No");
		auto res = mesh->mesh();
		if (res && res->valid()) {
			if (res->kind == MeshResource::Kind::glb_file) {
				ImGui::Text("Type: GLB");
				ImGui::Text("Path: %s", res->glbPath.c_str());
				if (auto *asset = mesh->glbAsset()) {
					ImGui::Text("Entities: %zu", asset->getEntityCount());
					ImGui::Text("Renderables: %zu", asset->getRenderableEntityCount());
				}
			} else {
				ImGui::Text("Type: CPU");
				ImGui::Text("Vertices: %zu", res->positions.size());
				ImGui::Text("Indices: %zu", res->indices.size());
			}
		}
	}

	void drawEnvironment(EnvironmentNode *env) {
		if (!ImGui::CollapsingHeader("Environment", ImGuiTreeNodeFlags_DefaultOpen))
			return;

		ImGui::DragFloat("IBL Intensity", &env->iblIntensity, 100.0f, 0.0f, 200000.0f);
		ImGui::Checkbox("Show Sun", &env->showSun);

		if (ImGui::TreeNode("Post Processing")) {
			const char *aa_names[] = {"None", "FXAA"};
			int aa = static_cast<int>(env->antiAliasing);
			if (ImGui::Combo("Anti-Aliasing", &aa, aa_names, 2))
				env->antiAliasing = static_cast<filament::View::AntiAliasing>(aa);

			ImGui::Checkbox("MSAA", &env->msaaOptions.enabled);
			ImGui::Checkbox("AO", &env->aoOptions.enabled);
			ImGui::Checkbox("Bloom", &env->bloomOptions.enabled);
			ImGui::Checkbox("Fog", &env->fogOptions.enabled);
			ImGui::TreePop();
		}
	}
};

} // namespace filagine::ui
