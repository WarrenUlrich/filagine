#pragma once

#include <filament/Engine.h>
#include <filament/Material.h>
#include <filament/MaterialInstance.h>
#include <filament/Texture.h>
#include <filament/VertexBuffer.h>
#include <filament/IndexBuffer.h>
#include <filament/RenderableManager.h>
#include <filament/Renderer.h>
#include <filament/Scene.h>
#include <filament/Camera.h>
#include <filament/View.h>
#include <filament/TextureSampler.h>
#include <filament/Viewport.h>
#include <utils/Entity.h>
#include <utils/EntityManager.h>
#include <SDL.h>

#include <imgui.h>
#include <backends/imgui_impl_sdl2.h>

#include <backend/DriverEnums.h>

#include <cstring>
#include <cstdlib>

#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

struct ImDrawData;

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc23-extensions"
#endif
inline constexpr uint8_t UI_BLIT_MATERIAL_UIBLIT_DATA[] = {
#embed "ui_blit_material.bin"
};
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

inline constexpr uint32_t UI_BLIT_MATERIAL_UIBLIT_SIZE =
    static_cast<uint32_t>(sizeof(UI_BLIT_MATERIAL_UIBLIT_DATA));

namespace filagine {
namespace imgui {

class ImGuiHelper {
public:
    ImGuiHelper(filament::Engine* engine, filament::View*, SDL_Window* window)
        : _engine(engine) {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGui::StyleColorsDark();

        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;

        ImGui_ImplSDL2_InitForOther(window);

        _flipVertical = (engine->getBackend() == filament::backend::Backend::OPENGL);

        _material = filament::Material::Builder()
            .package(UI_BLIT_MATERIAL_UIBLIT_DATA, UI_BLIT_MATERIAL_UIBLIT_SIZE)
            .build(*engine);

        unsigned char* pixels;
        int width;
        int height;
        io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

        _texture = filament::Texture::Builder()
            .width(width)
            .height(height)
            .levels(1)
            .format(filament::Texture::InternalFormat::RGBA8)
            .sampler(filament::Texture::Sampler::SAMPLER_2D)
            .build(*engine);

        const size_t atlas_size = static_cast<size_t>(width) * static_cast<size_t>(height) * 4u;
        void* atlas_copy = std::malloc(atlas_size);
        std::memcpy(atlas_copy, pixels, atlas_size);

        filament::Texture::PixelBufferDescriptor pb(
            atlas_copy, atlas_size,
            filament::Texture::Format::RGBA, filament::Texture::Type::UBYTE,
            [](void* buffer, size_t, void*) {
                std::free(buffer);
            });

        _texture->setImage(*engine, 0, std::move(pb));
        io.Fonts->SetTexID(reinterpret_cast<ImTextureID>(_texture));

        filament::TextureSampler sampler(
            filament::TextureSampler::MinFilter::LINEAR,
            filament::TextureSampler::MagFilter::LINEAR);
        _material->setDefaultParameter("albedo", _texture, sampler);

        _uiScene = engine->createScene();
        _uiView = engine->createView();
        _uiView->setScene(_uiScene);
        _uiView->setPostProcessingEnabled(false);
        _uiView->setBlendMode(filament::View::BlendMode::TRANSLUCENT);
        _uiView->setShadowingEnabled(false);

        _uiCameraEntity = utils::EntityManager::get().create();
        _uiCamera = engine->createCamera(_uiCameraEntity);
        _uiView->setCamera(_uiCamera);

        _renderable = utils::EntityManager::get().create();
        _uiScene->addEntity(_renderable);
    }

    ~ImGuiHelper() {
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext();

        _engine->getRenderableManager().destroy(_renderable);

        for (auto vb : _vertexBuffers) _engine->destroy(vb);
        for (auto ib : _indexBuffers) _engine->destroy(ib);
        for (auto mi : _materialInstances) _engine->destroy(mi);

        _engine->destroy(_renderable);
        utils::EntityManager::get().destroy(1, &_renderable);

        _engine->destroy(_texture);
        _engine->destroy(_material);

        _engine->destroyCameraComponent(_uiCameraEntity);
        utils::EntityManager::get().destroy(1, &_uiCameraEntity);

        _engine->destroy(_uiView);
        _engine->destroy(_uiScene);
    }

    void update(float delta_time, int window_width, int window_height, float dpi) {
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2((float)window_width, (float)window_height);
        io.DisplayFramebufferScale = ImVec2(dpi, dpi);
        io.DeltaTime = delta_time;

        _uiView->setViewport({0, 0, (uint32_t)(window_width * dpi), (uint32_t)(window_height * dpi)});
        if (_flipVertical) {
            _uiCamera->setProjection(filament::Camera::Projection::ORTHO,
                                      0.0, double(window_width),
                                      0.0, double(window_height),
                                      0.0, 1.0);
        } else {
            _uiCamera->setProjection(filament::Camera::Projection::ORTHO,
                                      0.0, double(window_width),
                                      double(window_height), 0.0,
                                      0.0, 1.0);
        }

        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();
    }

    void render(filament::Engine* engine, filament::Renderer* renderer) {
        ImGui::Render();
        ImDrawData* draw_data = ImGui::GetDrawData();

        if (!draw_data) return;

        int fb_width = (int)(draw_data->DisplaySize.x * draw_data->FramebufferScale.x);
        int fb_height = (int)(draw_data->DisplaySize.y * draw_data->FramebufferScale.y);
        if (fb_width <= 0 || fb_height <= 0) return;

        draw_data->ScaleClipRects(ImGui::GetIO().DisplayFramebufferScale);

        auto is_visible_cmd = [fb_width, fb_height](const ImDrawCmd* pcmd) {
            if (pcmd->UserCallback || pcmd->ElemCount == 0) {
                return false;
            }
            const int clip_left = std::max(0, static_cast<int>(pcmd->ClipRect.x));
            const int clip_top = std::max(0, static_cast<int>(pcmd->ClipRect.y));
            const int clip_right = std::min(fb_width, static_cast<int>(pcmd->ClipRect.z));
            const int clip_bottom = std::min(fb_height, static_cast<int>(pcmd->ClipRect.w));
            return (clip_right > clip_left) && (clip_bottom > clip_top);
        };

        createBuffers(draw_data->CmdListsCount);

        auto& rm = _engine->getRenderableManager();
        rm.destroy(_renderable);

        size_t primitive_count = 0;
        for (int n = 0; n < draw_data->CmdListsCount; n++) {
            const ImDrawList* cmd_list = draw_data->CmdLists[n];
            for (int cmd_i = 0; cmd_i < cmd_list->CmdBuffer.Size; cmd_i++) {
                const ImDrawCmd* pcmd = &cmd_list->CmdBuffer[cmd_i];
                if (is_visible_cmd(pcmd)) {
                    primitive_count++;
                }
            }
        }

        if (primitive_count == 0) return;

        filament::RenderableManager::Builder rbuilder(primitive_count);
        rbuilder.boundingBox({{0, 0, 0}, {10000, 10000, 10000}})
            .culling(false)
            .receiveShadows(false)
            .castShadows(false);

        int primitive_index = 0;
        size_t material_index = 0;

        filament::TextureSampler sampler(
            filament::TextureSampler::MinFilter::LINEAR,
            filament::TextureSampler::MagFilter::LINEAR);

        for (int n = 0; n < draw_data->CmdListsCount; n++) {
            const ImDrawList* cmd_list = draw_data->CmdLists[n];

            populateVertexData(n,
                cmd_list->VtxBuffer.Size * sizeof(ImDrawVert), cmd_list->VtxBuffer.Data,
                cmd_list->IdxBuffer.Size * sizeof(ImDrawIdx), cmd_list->IdxBuffer.Data);

            for (int cmd_i = 0; cmd_i < cmd_list->CmdBuffer.Size; cmd_i++) {
                const ImDrawCmd* pcmd = &cmd_list->CmdBuffer[cmd_i];

                if (pcmd->UserCallback) {
                    pcmd->UserCallback(cmd_list, pcmd);
                } else {
                    if (!is_visible_cmd(pcmd)) {
                        continue;
                    }

                    if (material_index == _materialInstances.size()) {
                        _materialInstances.push_back(_material->createInstance());
                    }
                    filament::MaterialInstance* mi = _materialInstances[material_index++];

                    const int clip_left = std::max(0, static_cast<int>(pcmd->ClipRect.x));
                    const int clip_top = std::max(0, static_cast<int>(pcmd->ClipRect.y));
                    const int clip_right = std::min(fb_width, static_cast<int>(pcmd->ClipRect.z));
                    const int clip_bottom = std::min(fb_height, static_cast<int>(pcmd->ClipRect.w));
                    const int clip_width = clip_right - clip_left;
                    const int clip_height = clip_bottom - clip_top;

                    if (clip_width <= 0 || clip_height <= 0) {
                        continue;
                    }

                    const uint32_t scissor_left = static_cast<uint32_t>(clip_left);
                    const uint32_t scissor_bottom = static_cast<uint32_t>(
                        std::max(0, _flipVertical ? clip_top : (fb_height - clip_bottom)));
                    const uint32_t scissor_width = static_cast<uint32_t>(clip_width);
                    const uint32_t scissor_height = static_cast<uint32_t>(clip_height);

                    mi->setScissor(scissor_left, scissor_bottom, scissor_width, scissor_height);

                    filament::Texture* draw_texture = _texture;
                    if (pcmd->GetTexID()) {
                        draw_texture = reinterpret_cast<filament::Texture*>(pcmd->GetTexID());
                    }

                    mi->setParameter("albedo", draw_texture, sampler);

                    rbuilder.geometry(primitive_index, filament::RenderableManager::PrimitiveType::TRIANGLES,
                                    _vertexBuffers[n], _indexBuffers[n],
                                    pcmd->IdxOffset, pcmd->ElemCount)
                            .blendOrder(primitive_index, primitive_index)
                            .material(primitive_index, mi);

                    primitive_index++;
                }
            }
        }

        if (primitive_index > 0) {
            rbuilder.build(*_engine, _renderable);
        }

        renderer->render(_uiView);
    }

    void processEvent(const SDL_Event& event) {
        ImGui_ImplSDL2_ProcessEvent(&event);
    }

private:
    void createBuffers(size_t num_cmd_lists) {
        size_t prev_size = _vertexBuffers.size();
        if (num_cmd_lists > prev_size) {
            _vertexCapacities.resize(num_cmd_lists, 0);
            _indexCapacities.resize(num_cmd_lists, 0);
        }

        for (size_t i = prev_size; i < num_cmd_lists; ++i) {
            ensureBufferCapacity(i, 1024, 2048);
        }
    }

    void populateVertexData(int buffer_index, int vb_size_in_bytes, const void* vb_data,
                            int ib_size_in_bytes, const void* ib_data) {
        const size_t vertex_count = static_cast<size_t>(vb_size_in_bytes) / sizeof(ImDrawVert);
        const size_t index_count = static_cast<size_t>(ib_size_in_bytes) / sizeof(ImDrawIdx);
        ensureBufferCapacity(static_cast<size_t>(buffer_index), vertex_count, index_count);

        void* vb_copy = std::malloc(static_cast<size_t>(vb_size_in_bytes));
        std::memcpy(vb_copy, vb_data, static_cast<size_t>(vb_size_in_bytes));

        void* ib_copy = std::malloc(static_cast<size_t>(ib_size_in_bytes));
        std::memcpy(ib_copy, ib_data, static_cast<size_t>(ib_size_in_bytes));

        _vertexBuffers[buffer_index]->setBufferAt(*_engine, 0,
            filament::VertexBuffer::BufferDescriptor(
                vb_copy, static_cast<size_t>(vb_size_in_bytes),
                [](void* buffer, size_t, void*) {
                    std::free(buffer);
                }));
        _indexBuffers[buffer_index]->setBuffer(*_engine,
            filament::IndexBuffer::BufferDescriptor(
                ib_copy, static_cast<size_t>(ib_size_in_bytes),
                [](void* buffer, size_t, void*) {
                    std::free(buffer);
                }));
    }

    void ensureBufferCapacity(size_t index, size_t min_vertex_count, size_t min_index_count) {
        constexpr size_t k_max_indexable_vertices = static_cast<size_t>(std::numeric_limits<ImDrawIdx>::max()) + 1;
        const size_t vertex_capacity = std::max<size_t>(1, std::min(min_vertex_count, k_max_indexable_vertices));
        const size_t index_capacity = std::max<size_t>(1, min_index_count);

        const bool need_vertex_recreate = index >= _vertexBuffers.size() || vertex_capacity > _vertexCapacities[index];
        const bool need_index_recreate = index >= _indexBuffers.size() || index_capacity > _indexCapacities[index];

        if (!need_vertex_recreate && !need_index_recreate) {
            return;
        }

        filament::VertexBuffer* old_vb = (index < _vertexBuffers.size()) ? _vertexBuffers[index] : nullptr;
        filament::IndexBuffer* old_ib = (index < _indexBuffers.size()) ? _indexBuffers[index] : nullptr;

        filament::VertexBuffer* vb = filament::VertexBuffer::Builder()
            .vertexCount(vertex_capacity)
            .bufferCount(1)
            .attribute(filament::VertexAttribute::POSITION, 0, filament::VertexBuffer::AttributeType::FLOAT2, 0, sizeof(ImDrawVert))
            .attribute(filament::VertexAttribute::UV0, 0, filament::VertexBuffer::AttributeType::FLOAT2, 8, sizeof(ImDrawVert))
            .attribute(filament::VertexAttribute::COLOR, 0, filament::VertexBuffer::AttributeType::UBYTE4, 16, sizeof(ImDrawVert))
            .normalized(filament::VertexAttribute::COLOR)
            .build(*_engine);

        filament::IndexBuffer* ib = filament::IndexBuffer::Builder()
            .indexCount(index_capacity)
            .bufferType(sizeof(ImDrawIdx) == 2 ? filament::IndexBuffer::IndexType::USHORT : filament::IndexBuffer::IndexType::UINT)
            .build(*_engine);

        if (index >= _vertexBuffers.size()) {
            _vertexBuffers.push_back(vb);
            _indexBuffers.push_back(ib);
            _vertexCapacities.push_back(vertex_capacity);
            _indexCapacities.push_back(index_capacity);
        } else {
            _vertexBuffers[index] = vb;
            _indexBuffers[index] = ib;
            _vertexCapacities[index] = vertex_capacity;
            _indexCapacities[index] = index_capacity;

            if (old_vb) _engine->destroy(old_vb);
            if (old_ib) _engine->destroy(old_ib);
        }
    }

    filament::Engine* _engine;
    
    filament::Scene* _uiScene;
    filament::View* _uiView;
    filament::Camera* _uiCamera;
    utils::Entity _uiCameraEntity;
    
    filament::Material* _material = nullptr;
    filament::Texture* _texture = nullptr;
    bool _flipVertical = false;

    std::vector<filament::MaterialInstance*> _materialInstances;
    std::vector<filament::VertexBuffer*> _vertexBuffers;
    std::vector<filament::IndexBuffer*> _indexBuffers;
    std::vector<size_t> _vertexCapacities;
    std::vector<size_t> _indexCapacities;
    
    utils::Entity _renderable;
};

} // namespace ui
} // namespace filagine
