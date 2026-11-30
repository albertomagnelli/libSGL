#include <sgl/engine/RenderSystem.hpp>

#include <sgl/engine/RenderSort.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

#include <sgl/Render2d.hpp>
#include <sgl/TextLayout.hpp>
#include <sgl/Render3d.hpp>
#include <sgl/Window.hpp>

namespace sgl::engine {
namespace {

const Camera* FindPrimaryCamera(const scene::Scene& scene, const bool is3d) {
    const Camera* fallback = nullptr;
    for (const ecs::Entity entity : scene.registry.entities()) {
        const Camera* camera = scene.registry.tryGet<Camera>(entity);
        if (camera == nullptr || camera->is3d != is3d) continue;
        if (camera->primary) return camera;
        if (fallback == nullptr) fallback = camera;
    }
    return fallback;
}

vec2 ViewportSize() {
    return vec2(static_cast<f32>(std::max(GetScreenWidth(), 1)),
                static_cast<f32>(std::max(GetScreenHeight(), 1)));
}

}  // namespace

void RenderSystem::collectCameras(const scene::Scene& scene, const vec2 viewport) {
    m_settings.camera = Camera3d{};

    if (const Camera* camera = FindPrimaryCamera(scene, true)) {
        m_settings.camera = camera->camera3d;
    }

    m_view2d = mat3(1.0f);
    if (const Camera* camera = FindPrimaryCamera(scene, false)) {
        if (!camera->pixelSpace) {
            m_view2d = camera->camera2d.viewMatrix(
                viewport.x > 0.0f && viewport.y > 0.0f ? viewport : ViewportSize());
        }
    }
}

void RenderSystem::collectLights(const scene::Scene& scene) {
    m_settings.lights = {};
    m_settings.lightCount = 0;
    m_settings.shadowLight = DirectionalLight{};

    bool hasDirectional = false;
    for (const ecs::Entity entity : scene.registry.entities()) {
        const Light* light = scene.registry.tryGet<Light>(entity);
        if (light == nullptr) continue;

        if (light->data.type == LightType::Directional && !hasDirectional) {
            m_settings.shadowLight.direction = light->data.direction;
            m_settings.shadowLight.color = light->data.color;
            m_settings.shadowLight.intensity = light->data.intensity;
            hasDirectional = true;
            continue;
        }

        if (m_settings.lightCount < m_settings.lights.size()) {
            m_settings.lights[m_settings.lightCount++] = light->data;
        }
    }
}

void RenderSystem::collectMeshes(scene::Scene& scene) {
    struct MeshDraw {
        const Mesh* mesh{nullptr};
        mat4 transform{1.0f};
        const Material* material{nullptr};
    };

    std::vector<MeshDraw> draws;
    std::vector<MeshSortKey> keys;

    const mat4 view = m_settings.camera.viewMatrix();
    for (auto [entity, renderer, transform] : scene.registry.view<MeshRenderer, ecs::Transform>()) {
        (void)entity;
        if (!renderer.visible || !renderer.mesh) continue;

        const Material* material = renderer.material ? renderer.material.get() : nullptr;
        if (material == nullptr) {
            const auto& meshMaterial = renderer.mesh->getMaterial();
            material = meshMaterial ? meshMaterial.get() : nullptr;
        }

        const vec3 worldPosition(transform.world[3]);
        const f32 viewDepth = (view * vec4(worldPosition, 1.0f)).z;

        draws.push_back(MeshDraw{renderer.mesh.get(), transform.world, material});
        keys.push_back(MeshSortKey{material != nullptr && material->isTransparent(), viewDepth});
    }

    m_batch3d.clear();
    BeginBatch3d(&m_batch3d);
    for (const std::size_t index : SortMeshIndices(keys)) {
        const MeshDraw& draw = draws[index];
        if (draw.material != nullptr) {
            DrawMesh(*draw.mesh, draw.transform, *draw.material);
        } else {
            DrawMesh(*draw.mesh, draw.transform);
        }
    }
    EndBatch3d();
}

void RenderSystem::collectSprites(scene::Scene& scene) {
    struct SpriteDraw {
        const Texture2d* texture{nullptr};
        Rectangle source{};
        vec2 position{0.0f};
        Color tint{WHITE};
    };

    std::vector<SpriteDraw> draws;
    std::vector<SpriteSortKey> keys;

    for (auto [entity, renderer, transform] : scene.registry.view<SpriteRenderer, ecs::Transform>()) {
        (void)entity;
        if (!renderer.visible || !renderer.texture) continue;

        Rectangle source = renderer.source;
        if (source.width <= 0.0f || source.height <= 0.0f) {
            source = Rectangle{0.0f, 0.0f, static_cast<f32>(renderer.texture->getWidth()),
                               static_cast<f32>(renderer.texture->getHeight())};
        }

        const vec2 position(transform.world[3][0], transform.world[3][1]);
        draws.push_back(SpriteDraw{renderer.texture.get(), source, position, renderer.tint});
        keys.push_back(SpriteSortKey{renderer.sortingOrder, position.y});
    }

    m_batch2d.clear();
    BeginBatch2d(&m_batch2d);
    for (const std::size_t index : SortSpriteIndices(keys)) {
        const SpriteDraw& draw = draws[index];
        DrawTexture(*draw.texture, draw.source, draw.position, draw.tint);
    }
    EndBatch2d();
}

void RenderSystem::collectText(scene::Scene& scene) {
    const Font2d* font = GetDefaultFont2d();
    if (font == nullptr) return;

    for (auto [entity, text, transform] : scene.registry.view<Text2d, ecs::Transform>()) {
        (void)entity;
        if (!text.visible || text.text.empty() || text.size <= 0.0f) continue;

        const vec2 position(transform.world[3][0], transform.world[3][1]);
        const TextLayoutResult layout = LayoutText(*font, text.text, text.size, text.options);
        for (const TextLine& line : layout.lines) {
            DrawText(*font, line.text, position + line.offset, text.size, text.color);
        }
    }
}

std::shared_ptr<Texture2d> RenderSystem::getOrCreateTexture(const Image& image) {
    const auto found = m_textureCache.find(&image);
    if (found != m_textureCache.end()) return found->second;

    auto texture = std::make_shared<Texture2d>(Texture2d::FromImage(image));
    m_textureCache.emplace(&image, texture);
    return texture;
}

void RenderSystem::onRender(scene::Scene& scene, FrameGraph& graph) {
    ecs::TransformSystem::update(scene.registry);

    collectCameras(scene, graph.getViewport());
    collectLights(scene);
    collectMeshes(scene);
    collectSprites(scene);
    // Text landet im gleichen 2D-Batch, nach den Sprites.
    BeginBatch2d(&m_batch2d);
    collectText(scene);
    EndBatch2d();

    graph.setSettings(m_settings);
    if (!m_batch3d.isEmpty()) graph.submit3d(m_batch3d);
    if (!m_batch2d.isEmpty()) graph.submit2d(m_batch2d, m_view2d);
}

}  // namespace sgl::engine
