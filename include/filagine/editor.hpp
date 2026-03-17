#pragma once

#include <filagine/engine_runtime.hpp>
#include <filagine/imgui/imgui_helper.hpp>
#include <filagine/nodes/CameraNode.hpp>
#include <filagine/nodes/SceneTree.hpp>
#include <filagine/ui/console.hpp>
#include <filagine/ui/editor_state.hpp>
#include <filagine/ui/hierarchy_panel.hpp>
#include <filagine/ui/inspector_panel.hpp>
#include <filagine/ui/toolbar.hpp>

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <utility>

namespace filagine {

class Editor {
	struct camera_state {
		filament::math::float3 pos{0.f, 2.f, 5.f};
		float pitch = -0.2f, yaw = 0.f;
		float speed = 4.f, boost = 12.f, sens = 0.005f;
		void reset() {
			pos = {0.f, 2.f, 5.f};
			pitch = -0.2f;
			yaw = 0.f;
		}
	};

	struct input_state {
		bool look{}, pan{}, ignoreWarp{};
		int mx{}, my{}, gx{}, gy{}, rx{}, ry{};
		int f{}, b{}, l{}, r{}, u{}, d{}, boost{};
		void resetKeys() { f = b = l = r = u = d = boost = 0; }
	};

	camera_state cam;
	input_state inp;
	bool layoutInit{};
	int sceneVpX = 0, sceneVpY = 0, sceneVpW = 1, sceneVpH = 1;
	bool sceneVpHovered = true;

	EngineRuntime rt;
	std::unique_ptr<imgui::ImGuiHelper> imguiCtx;

	ui::EditorState state;
	ui::Toolbar toolbar;
	ui::HierarchyPanel hierarchy;
	ui::InspectorPanel inspector;

public:
	int run() {
		EngineRuntime::RuntimeOptions opts;
		opts.windowTitle = "filagine";

		EngineRuntime::RuntimeHooks hooks;
		hooks.onInitialized = [this](auto &r) {
			imguiCtx = std::make_unique<imgui::ImGuiHelper>(r.engine(), r.view(), r.window());
			sceneVpW = std::max(1, r.windowWidth());
			sceneVpH = std::max(1, r.windowHeight());
			setupCamera(r);
			ui::Console::instance().info("Editor initialized");
		};
		hooks.onEvent = [this](auto &, const auto &e, bool &) {
			imguiCtx->processEvent(e);
			if (shouldDispatch(e))
				handleInput(e);
		};
		hooks.shouldDispatchSceneEvent = [this](auto &, const auto &e) {
			return shouldDispatch(e);
		};
		hooks.getSceneViewport = [this](auto &) {
			return EngineRuntime::SceneViewport{sceneVpX, sceneVpY, sceneVpW, sceneVpH};
		};
		hooks.onBeforeUpdate = [this](auto &r, float dt, float) {
			updateCamera(dt);
			imguiCtx->update(dt, r.windowWidth(), r.windowHeight(), 1.0f);
			drawUi();
		};
		hooks.onRenderOverlay = [this](auto &r) { imguiCtx->render(r.engine(), r.renderer()); };
		hooks.onFrameSkipped = [](auto &) { ImGui::EndFrame(); };
		hooks.onShutdown = [this](auto &) { imguiCtx.reset(); };

		return rt.run(opts, hooks);
	}

private:
	filament::math::float3 forward() const {
		using namespace filament::math;
		return normalize(float3{-std::sin(cam.yaw) * std::cos(cam.pitch), std::sin(cam.pitch),
		                        -std::cos(cam.yaw) * std::cos(cam.pitch)});
	}

	filament::math::float3 right() const {
		using namespace filament::math;
		return normalize(cross(forward(), float3{0.f, 1.f, 0.f}));
	}

	void applyCamera() {
		if (auto *c = rt.tree().findFirst<CameraNode>()) {
			c->setPosition(cam.pos);
			c->setRotation({cam.pitch, cam.yaw, 0.f});
		}
	}

	void setupCamera(EngineRuntime &r) {
		auto *c = r.tree().findFirst<CameraNode>();
		if (!c) {
			auto nc = std::make_shared<CameraNode>(r.engine(), "Main Camera");
			r.tree().addNode(nc);
			c = nc.get();
		}
		c->setCamera(r.camera());
		cam.reset();
		applyCamera();
	}

	void updateCamera(float dt) {
		using namespace filament::math;
		if (!inp.look)
			return applyCamera();

		float3 move{};
		if (inp.f) move += forward();
		if (inp.b) move -= forward();
		if (inp.r) move += right();
		if (inp.l) move -= right();
		if (inp.u) move += float3{0.f, 1.f, 0.f};
		if (inp.d) move -= float3{0.f, 1.f, 0.f};

		if (dot(move, move) > 0.f)
			cam.pos += normalize(move) * ((inp.boost ? cam.boost : cam.speed) * dt);
		applyCamera();
	}

	void handleInput(const SDL_Event &e) {
		using namespace filament::math;

		auto toggleKey = [&](auto sym, int val) {
			if (!inp.look) return;
			switch (sym) {
			case SDLK_w: inp.f = val; break;
			case SDLK_s: inp.b = val; break;
			case SDLK_a: inp.l = val; break;
			case SDLK_d: inp.r = val; break;
			case SDLK_q: inp.d = val; break;
			case SDLK_e: inp.u = val; break;
			case SDLK_LSHIFT: case SDLK_RSHIFT: inp.boost = val; break;
			}
		};

		auto setCapture = [&](bool active, bool hide, int *rx = nullptr, int *ry = nullptr) {
			SDL_CaptureMouse(active ? SDL_TRUE : SDL_FALSE);
			SDL_ShowCursor(hide ? SDL_DISABLE : SDL_ENABLE);
			if (hide) ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
			else      ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
			if (rx && ry && rt.window()) {
				inp.ignoreWarp = true;
				SDL_WarpMouseInWindow(rt.window(), *rx, *ry);
			}
		};

		switch (e.type) {
		case SDL_KEYDOWN:
			if (e.key.keysym.sym == SDLK_r) { cam.reset(); applyCamera(); }
			else toggleKey(e.key.keysym.sym, 1);
			break;
		case SDL_KEYUP:
			toggleKey(e.key.keysym.sym, 0);
			break;
		case SDL_MOUSEBUTTONDOWN:
			inp.mx = e.button.x;
			inp.my = e.button.y;
			if (e.button.button == SDL_BUTTON_RIGHT) {
				inp.look = true;
				inp.gx = inp.rx = inp.mx;
				inp.gy = inp.ry = inp.my;
				inp.ignoreWarp = false;
				setCapture(true, true);
			} else if (e.button.button == SDL_BUTTON_MIDDLE) {
				inp.pan = true;
				setCapture(true, true);
			}
			break;
		case SDL_MOUSEBUTTONUP:
			if (e.button.button == SDL_BUTTON_RIGHT) {
				inp.look = false;
				inp.resetKeys();
				setCapture(inp.pan, inp.pan, &inp.rx, &inp.ry);
			} else if (e.button.button == SDL_BUTTON_MIDDLE) {
				inp.pan = false;
				setCapture(inp.look, inp.look);
			}
			break;
		case SDL_MOUSEMOTION:
			if (inp.look) {
				if (std::exchange(inp.ignoreWarp, false)) break;
				cam.yaw = std::fmod(cam.yaw - (e.motion.x - inp.gx) * cam.sens,
				                    2.f * std::numbers::pi_v<float>);
				cam.pitch = std::clamp(cam.pitch - (e.motion.y - inp.gy) * cam.sens, -1.5f, 1.5f);
				if (rt.window()) {
					inp.ignoreWarp = true;
					SDL_WarpMouseInWindow(rt.window(), inp.gx, inp.gy);
				}
			} else if (inp.pan) {
				cam.pos += right() * ((inp.mx - e.motion.x) * 0.01f) +
				           float3{0.f, 1.f, 0.f} * ((e.motion.y - inp.my) * 0.01f);
			}
			inp.mx = e.motion.x;
			inp.my = e.motion.y;
			break;
		case SDL_MOUSEWHEEL:
			cam.pos += forward() * (e.wheel.y * 0.75f);
			break;
		}
		applyCamera();
	}

	void drawUi() {
		beginDockspace();

		hierarchy.draw(rt.tree(), state);
		inspector.draw(state);
		ui::Console::instance().draw();
		drawScenePanel();

		if (toolbar.showDemo)
			ImGui::ShowDemoWindow(&toolbar.showDemo);
	}

	void beginDockspace() {
		auto *vp = ImGui::GetMainViewport();
		ImGui::SetNextWindowPos(vp->Pos);
		ImGui::SetNextWindowSize(vp->Size);
		ImGui::SetNextWindowViewport(vp->ID);

		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.f, 0.f});
		ImGui::Begin("EditorHost", nullptr,
		             ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoTitleBar |
		                 ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
		                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus |
		                 ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_MenuBar |
		                 ImGuiWindowFlags_NoBackground);
		ImGui::PopStyleVar(3);

		toolbar.draw(state);

		auto dock_id = ImGui::GetID("Dock");
		ImGui::PushStyleColor(ImGuiCol_DockingEmptyBg, {0.f, 0.f, 0.f, 0.f});
		ImGui::PushStyleColor(ImGuiCol_WindowBg, {0.f, 0.f, 0.f, 0.f});
		ImGui::DockSpace(dock_id, {0.f, 0.f}, ImGuiDockNodeFlags_PassthruCentralNode);
		ImGui::PopStyleColor(2);

		if (!std::exchange(layoutInit, true)) {
			ImGui::DockBuilderRemoveNode(dock_id);
			ImGui::DockBuilderAddNode(dock_id, ImGuiDockNodeFlags_PassthruCentralNode);
			ImGui::DockBuilderSetNodeSize(dock_id, vp->Size);
			auto main = dock_id;
			ImGui::DockBuilderDockWindow(
			    "Hierarchy", ImGui::DockBuilderSplitNode(main, ImGuiDir_Left, 0.18f, nullptr, &main));
			ImGui::DockBuilderDockWindow(
			    "Inspector", ImGui::DockBuilderSplitNode(main, ImGuiDir_Right, 0.24f, nullptr, &main));
			ImGui::DockBuilderDockWindow(
			    "Console", ImGui::DockBuilderSplitNode(main, ImGuiDir_Down, 0.24f, nullptr, &main));
			ImGui::DockBuilderDockWindow("Scene", main);
			ImGui::DockBuilderFinish(dock_id);
		}
		ImGui::End();
	}

	void drawScenePanel() {
		ImGui::SetNextWindowBgAlpha(0.f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.f, 0.f});
		ImGui::Begin("Scene", nullptr,
		             ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
		                 ImGuiWindowFlags_NoBackground);

		auto [vx, vy] = ImGui::GetCursorScreenPos();
		auto [vw, vh] = ImGui::GetContentRegionAvail();
		auto [mx, my] = ImGui::GetMainViewport()->Pos;

		ImGui::Dummy({std::max(1.f, vw), std::max(1.f, vh)});
		bool hov = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
		ImGui::End();
		ImGui::PopStyleVar();

		sceneVpX = static_cast<int>(vx - mx);
		sceneVpY = static_cast<int>(vy - my);
		sceneVpW = std::max(1, static_cast<int>(vw));
		sceneVpH = std::max(1, static_cast<int>(vh));
		sceneVpHovered = hov;
	}

	bool shouldDispatch(const SDL_Event &e) const {
		auto type = e.type;
		bool is_mouse = type >= SDL_MOUSEMOTION && type <= SDL_MOUSEWHEEL;
		bool is_key = type == SDL_KEYDOWN || type == SDL_KEYUP || type == SDL_TEXTINPUT;

		if ((inp.look || inp.pan) && (is_mouse || is_key))
			return true;

		if (is_mouse) {
			int mx = 0, my = 0;
			if (type == SDL_MOUSEMOTION)          { mx = e.motion.x; my = e.motion.y; }
			else if (type == SDL_MOUSEBUTTONDOWN ||
			         type == SDL_MOUSEBUTTONUP)   { mx = e.button.x; my = e.button.y; }
			else                                    SDL_GetMouseState(&mx, &my);

			return mx >= sceneVpX && my >= sceneVpY &&
			       mx < (sceneVpX + sceneVpW) && my < (sceneVpY + sceneVpH) &&
			       sceneVpHovered;
		}

		if (is_key)
			return sceneVpHovered && !ImGui::GetIO().WantTextInput;
		return true;
	}
};

} // namespace filagine