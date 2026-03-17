#pragma once

#include <filagine/resources/mesh_resource.hpp>
#include <filagine/resources/resource_loader.hpp>

#include <filagine/nodes/CameraNode.hpp>
#include <filagine/nodes/SceneTree.hpp>

#include <filament/Camera.h>
#include <filament/Color.h>
#include <filament/Engine.h>
#include <filament/IndirectLight.h>
#include <filament/Material.h>
#include <filament/MaterialInstance.h>
#include <filament/Renderer.h>
#include <filament/Scene.h>
#include <filament/Skybox.h>
#include <filament/SwapChain.h>
#include <filament/View.h>
#include <filament/Viewport.h>

#include <math/vec3.h>

#include <utils/Entity.h>
#include <utils/EntityManager.h>

#include <SDL.h>
#include <SDL_syswm.h>

#include <algorithm>
#include <cstdio>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace filagine {

class EngineRuntime {
public:
	struct SceneViewport {
		int x = 0;
		int y = 0;
		int width = 0;
		int height = 0;
	};

	struct RuntimeOptions {
		const char *windowTitle = "Filament — Engine Runtime";
		bool createDefaultScene = true;
		bool registerDefaultSystems = true;
	};

	struct RuntimeHooks {
		std::function<void(EngineRuntime &)> onInitialized;
		std::function<void(EngineRuntime &, const SDL_Event &, bool &running)> onEvent;
		std::function<bool(EngineRuntime &, const SDL_Event &)> shouldDispatchSceneEvent;
		std::function<void(EngineRuntime &, float dt, float elapsed)> onBeforeUpdate;
		std::function<void(EngineRuntime &, float dt, float elapsed)> onAfterUpdate;
#ifndef FILAGINE_GAME_BUILD
		std::function<SceneViewport(EngineRuntime &)> getSceneViewport;
#endif
		std::function<void(EngineRuntime &)> onRenderOverlay;
		std::function<void(EngineRuntime &)> onFrameSkipped;
		std::function<void(EngineRuntime &)> onShutdown;
	};

	~EngineRuntime() { shutdown(); }

	int run() { return run(RuntimeOptions{}, RuntimeHooks{}); }

	int run(const RuntimeOptions &options, const RuntimeHooks &hooks = {}) {
		if (!initialize(options)) {
			if (hooks.onShutdown)
				hooks.onShutdown(*this);
			shutdown();
			return 1;
		}

		if (hooks.onInitialized)
			hooks.onInitialized(*this);

		bool running = true;
		Uint64 last_counter = SDL_GetPerformanceCounter();
		const Uint64 frequency = SDL_GetPerformanceFrequency();
		float elapsed_time = 0.0f;

		while (running) {
			const Uint64 now = SDL_GetPerformanceCounter();
			const float dt = std::min(float(now - last_counter) / float(frequency), 0.1f);
			last_counter = now;
			elapsed_time += dt;

			SDL_Event event;
			while (SDL_PollEvent(&event)) {
				processEvent(event, running, hooks);
			}

			if (_pendingSurfaceRefresh) {
				refreshWindowSurface(_pendingSwapChainRecreate);
				_pendingSurfaceRefresh = false;
				_pendingSwapChainRecreate = false;
			}

			if (_windowMinimized) {
				SDL_Delay(16);
				continue;
			}

			update(dt, elapsed_time, hooks);
			renderFrame(hooks);
		}

		if (hooks.onShutdown)
			hooks.onShutdown(*this);

		shutdown();
		return 0;
	}

	bool initialize() { return initialize(RuntimeOptions{}); }

	bool initialize(const RuntimeOptions &options) {
		if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
			std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
			return false;
		}

		_window = SDL_CreateWindow(options.windowTitle, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
		                           kWindowWidth, kWindowHeight,
		                           SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);

		if (!_window)
			return false;

		_engine = filament::Engine::create();
		if (!_engine)
			return false;

		_swapChain = _engine->createSwapChain(getNativeWindow(_window));
		_renderer = _engine->createRenderer();
		_view = _engine->createView();
		_scene = _engine->createScene();

		_cameraEntity = utils::EntityManager::get().create();
		_camera = _engine->createCamera(_cameraEntity);

		_view->setScene(_scene);
		refreshWindowSurface(false);

		_pbrMaterial = buildPbrMaterial(_engine);
		if (!_pbrMaterial) {
			std::fprintf(stderr, "Material failed\n");
			return false;
		}

		// Create the scene tree (requires a running engine).
		_tree = std::make_unique<filagine::SceneTree>(_engine);

		if (options.createDefaultScene) {
			createDefaultScene();
		}

		bindViewToEnvironment();
		_tree->addToScene(_scene);

		_renderer->setClearOptions({.clearColor = {0.05f, 0.05f, 0.1f, 1.0f}, .clear = true});

		const float safe_height = std::max(1, _windowHeight);
		const float aspect =
		    static_cast<float>(std::max(1, _windowWidth)) / static_cast<float>(safe_height);
		applyCamera(aspect);
		return true;
	}

	void shutdown() {
		if (!_engine) {
			if (_window) {
				SDL_DestroyWindow(_window);
				_window = nullptr;
			}
			SDL_Quit();
			return;
		}

		// Clear scene references to environment resources before destroying nodes.
		if (_scene) {
			_scene->setSkybox(nullptr);
			_scene->setIndirectLight(nullptr);
		}

		if (_tree) {
			_tree->removeFromScene(_scene);
			_tree.reset();
		}

		for (auto *mi : _materialInstances)
			_engine->destroy(mi);
		_materialInstances.clear();

		if (_pbrMaterial) {
			_engine->destroy(_pbrMaterial);
			_pbrMaterial = nullptr;
		}

		if (_cameraEntity) {
			_engine->destroyCameraComponent(_cameraEntity);
			utils::EntityManager::get().destroy(_cameraEntity);
			_cameraEntity = {};
		}

		if (_view) {
			_engine->destroy(_view);
			_view = nullptr;
		}

		if (_scene) {
			_engine->destroy(_scene);
			_scene = nullptr;
		}

		if (_renderer) {
			_engine->destroy(_renderer);
			_renderer = nullptr;
		}

		if (_swapChain) {
			_engine->destroy(_swapChain);
			_swapChain = nullptr;
		}

		filament::Engine::destroy(&_engine);

		if (_window) {
			SDL_DestroyWindow(_window);
			_window = nullptr;
		}

		SDL_Quit();
	}

	filagine::SceneTree &tree() { return *_tree; }
	const filagine::SceneTree &tree() const { return *_tree; }

	filament::Engine *engine() const { return _engine; }
	filament::Renderer *renderer() const { return _renderer; }
	filament::View *view() const { return _view; }
	filament::Scene *scene() const { return _scene; }
	filament::Camera *camera() const { return _camera; }
	SDL_Window *window() const { return _window; }

	int windowWidth() const { return _windowWidth; }
	int windowHeight() const { return _windowHeight; }
	bool windowMinimized() const { return _windowMinimized; }

private:
	void createDefaultScene();
	filament::MaterialInstance *createPbrInstance(filament::math::float3 base_color,
	                                              filament::RgbType color_type, float metallic,
	                                              float roughness, float reflectance);

	void processEvent(const SDL_Event &event, bool &running, const RuntimeHooks &hooks);
	void update(float dt, float elapsed_time, const RuntimeHooks &hooks);
	void renderFrame(const RuntimeHooks &hooks);
	void applyCamera(float aspect);
	SceneViewport getActiveViewport(const RuntimeHooks &hooks);
	void refreshWindowSurface(bool recreate_swap_chain);
	void bindViewToEnvironment();

	SDL_Window *_window = nullptr;
	filament::Engine *_engine = nullptr;
	filament::SwapChain *_swapChain = nullptr;
	filament::Renderer *_renderer = nullptr;
	filament::View *_view = nullptr;
	filament::Scene *_scene = nullptr;
	filament::Camera *_camera = nullptr;
	utils::Entity _cameraEntity{};

	filament::Material *_pbrMaterial = nullptr;
	std::vector<filament::MaterialInstance *> _materialInstances;

	static constexpr int kWindowWidth = 1280;
	static constexpr int kWindowHeight = 720;
	int _windowWidth = kWindowWidth;
	int _windowHeight = kWindowHeight;
	bool _windowMinimized = false;
	bool _pendingSurfaceRefresh = false;
	bool _pendingSwapChainRecreate = false;

	std::unique_ptr<filagine::SceneTree> _tree;

	static void *getNativeWindow(SDL_Window *window) {
		SDL_SysWMinfo info;
		SDL_VERSION(&info.version);
		SDL_GetWindowWMInfo(window, &info);

#if defined(__linux__)
		return reinterpret_cast<void *>(info.info.x11.window);
#elif defined(__APPLE__)
		return info.info.cocoa.window;
#elif defined(_WIN32)
		return reinterpret_cast<void *>(info.info.win.window);
#else
		return nullptr;
#endif
	}
};

inline void EngineRuntime::refreshWindowSurface(bool recreate_swap_chain) {
	if (!_window || !_engine || !_view)
		return;

	int width = 0, height = 0;
	SDL_GetWindowSize(_window, &width, &height);

	_windowWidth = width;
	_windowHeight = height;
	_windowMinimized = (_windowWidth <= 0 || _windowHeight <= 0);

	if (_windowMinimized)
		return;

	if (recreate_swap_chain && _swapChain) {
		_engine->flushAndWait();
		_engine->destroy(_swapChain);
		_swapChain = _engine->createSwapChain(getNativeWindow(_window));
	}

	_view->setViewport(
	    {0, 0, static_cast<uint32_t>(_windowWidth), static_cast<uint32_t>(_windowHeight)});
}

inline EngineRuntime::SceneViewport EngineRuntime::getActiveViewport(const RuntimeHooks &hooks) {
	SceneViewport requested{0, 0, _windowWidth, _windowHeight};
#ifndef FILAGINE_GAME_BUILD
	if (hooks.getSceneViewport)
		requested = hooks.getSceneViewport(*this);
#endif

	const int viewport_x = std::clamp(requested.x, 0, std::max(0, _windowWidth - 1));
	const int viewport_y = std::clamp(requested.y, 0, std::max(0, _windowHeight - 1));
	const int max_width = std::max(1, _windowWidth - viewport_x);
	const int max_height = std::max(1, _windowHeight - viewport_y);
	const int viewport_width = std::clamp(requested.width, 1, max_width);
	const int viewport_height = std::clamp(requested.height, 1, max_height);

	return {viewport_x, viewport_y, viewport_width, viewport_height};
}

inline void EngineRuntime::createDefaultScene() {
	_tree = std::make_unique<filagine::SceneTree>(_engine, "Default Scene");

	auto camera = std::make_shared<filagine::CameraNode>(_engine, "Main Camera");
	camera->setCamera(_camera);
	camera->setPosition({0.0f, 2.0f, 5.0f});
	camera->setRotation({-.2f, 0.0f, 0.0f});
	_tree->addNode(camera);

	auto env = std::make_shared<filagine::EnvironmentNode>(_engine, "Environment");
	env->iblPath = assetPath("filament/bin/assets/ibl/lightroom_14b/lightroom_14b_ibl.ktx");
	env->skyboxPath = assetPath("filament/bin/assets/ibl/lightroom_14b/lightroom_14b_skybox.ktx");
	env->iblIntensity = 10000.0f;
	env->showSun = true;
	env->antiAliasing = filament::View::AntiAliasing::FXAA;
	env->aoOptions = {
	    .aoType = filament::AmbientOcclusionOptions::AmbientOcclusionType::GTAO,
	    .enabled = true,
	};
	env->msaaOptions = {.enabled = true, .sampleCount = 4};
	_tree->addNode(env);

	auto sun = std::make_shared<filagine::DirectionalLightNode>(_engine, "Sun");
	sun->color = {1.0f, 0.95f, 0.85f};
	sun->intensity = 110000.0f;
	sun->direction = {0.6f, -1.0f, -0.8f};
	sun->castShadows = true;
	_tree->addNode(sun);

	auto sphere = std::make_shared<filagine::MeshNode>(_engine, "Sphere");
	sphere->setPosition({0.0f, 1.0f, 0.0f});
	auto sphere_mesh = MeshResource::makeSphere(1.0f, 32, 64);
	auto *mi_gold =
	    createPbrInstance({1.0f, 0.765f, 0.336f}, filament::RgbType::sRGB, 1.0f, 0.18f, 0.5f);
	sphere->setMesh(std::move(sphere_mesh), mi_gold);
	_tree->addNode(sphere);

	auto monkey = std::make_shared<filagine::MeshNode>(_engine, "Monkey");
	monkey->setGlbMesh(MeshResource::makeGlb(assetPath("filament/bin/assets/monkey/monkey.glb")));
	monkey->setPosition({-2.0f, 0.0f, 0.0f});
	monkey->setRotation({0.0f, 1.57f, 0.0f});
	auto *mi_copper =
	    createPbrInstance({0.955f, 0.637f, 0.538f}, filament::RgbType::sRGB, 1.0f, 0.2f, 0.5f);
	monkey->setMaterial(mi_copper);
	_tree->addNode(monkey);

	auto ground = std::make_shared<filagine::MeshNode>(_engine, "Ground");
	ground->setCastShadows(false);
	auto ground_mesh = MeshResource::makePlane(10.0f);
	auto *mi_ground =
	    createPbrInstance({0.25f, 0.25f, 0.28f}, filament::RgbType::LINEAR, 0.0f, 0.8f, 0.35f);
	ground->setMesh(std::move(ground_mesh), mi_ground);
	_tree->addNode(ground);
}

inline filament::MaterialInstance *
EngineRuntime::createPbrInstance(filament::math::float3 base_color, filament::RgbType color_type,
                                 float metallic, float roughness, float reflectance) {
	auto *mi = _pbrMaterial->createInstance();
	mi->setParameter("baseColor", color_type, base_color);
	mi->setParameter("metallic", metallic);
	mi->setParameter("roughness", roughness);
	mi->setParameter("reflectance", reflectance);
	_materialInstances.push_back(mi);
	return mi;
}

inline void EngineRuntime::processEvent(const SDL_Event &event, bool &running,
                                        const RuntimeHooks &hooks) {
	if (hooks.onEvent) {
		hooks.onEvent(*this, event, running);
		if (!running)
			return;
	}

	if (event.type == SDL_QUIT) {
		running = false;
		return;
	}

	if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE) {
		running = false;
		return;
	}

	if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
		_pendingSurfaceRefresh = true;
		_pendingSwapChainRecreate = true;
		return;
	}

	if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_RESIZED) {
		_pendingSurfaceRefresh = true;
		_pendingSwapChainRecreate = true;
		return;
	}

	if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_MINIMIZED) {
		_windowMinimized = true;
		return;
	}

	if (event.type == SDL_WINDOWEVENT && (event.window.event == SDL_WINDOWEVENT_RESTORED ||
	                                      event.window.event == SDL_WINDOWEVENT_MAXIMIZED ||
	                                      event.window.event == SDL_WINDOWEVENT_EXPOSED)) {
		_pendingSurfaceRefresh = true;
		_pendingSwapChainRecreate = true;
		return;
	}

	if (hooks.shouldDispatchSceneEvent && !hooks.shouldDispatchSceneEvent(*this, event))
		return;
}

inline void EngineRuntime::applyCamera(float aspect) {
	auto *cam = _tree->findFirst<filagine::CameraNode>();
	if (cam)
		cam->apply(aspect);
}

inline void EngineRuntime::bindViewToEnvironment() {
	auto *env = _tree->findFirst<filagine::EnvironmentNode>();
	if (env)
		env->setView(_view);
}

inline void EngineRuntime::update(float dt, float elapsed_time, const RuntimeHooks &hooks) {
	auto viewport = getActiveViewport(hooks);
	const float safe_height = std::max(1, viewport.height);
	const float aspect =
	    static_cast<float>(std::max(1, viewport.width)) / static_cast<float>(safe_height);

	if (hooks.onBeforeUpdate)
		hooks.onBeforeUpdate(*this, dt, elapsed_time);

	_tree->process(dt);
	applyCamera(aspect);

	if (hooks.onAfterUpdate)
		hooks.onAfterUpdate(*this, dt, elapsed_time);
}

inline void EngineRuntime::renderFrame(const RuntimeHooks &hooks) {
	if (_windowMinimized || !_swapChain)
		return;

	auto viewport = getActiveViewport(hooks);
	const int viewport_bottom = std::max(0, _windowHeight - (viewport.y + viewport.height));

	_view->setViewport({static_cast<int32_t>(viewport.x), static_cast<int32_t>(viewport_bottom),
	                    static_cast<uint32_t>(viewport.width),
	                    static_cast<uint32_t>(viewport.height)});

	auto *cam_node = _tree->findFirst<filagine::CameraNode>();
	auto *scene_cam = (cam_node && cam_node->camera()) ? cam_node->camera() : nullptr;

	if (scene_cam) {
		_view->setCamera(scene_cam);
	}
#ifndef FILAGINE_GAME_BUILD
	else if (_camera) {
		_view->setCamera(_camera);
	}
#endif

	if (_renderer->beginFrame(_swapChain)) {
		_renderer->render(_view);
		if (hooks.onRenderOverlay)
			hooks.onRenderOverlay(*this);
		_renderer->endFrame();
	} else {
		if (hooks.onFrameSkipped)
			hooks.onFrameSkipped(*this);
		SDL_Delay(1);
	}
}

} // namespace filagine
