#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · RenderSystem
//
// Uebersetzt Render-Components (MeshRenderer/SpriteRenderer) und
// Transform-Komponenten in Batches und reicht sie an den FrameGraph weiter.
// Kamera und Lichter werden aus Camera-/Light-Components aufgebaut.
// ─────────────────────────────────────────────────────────────────────────────

#include <memory>
#include <unordered_map>

#include <flecs.h>

#include "sgl/engine/FrameGraph.hpp"
#include "sgl/engine/RenderComponents.hpp"
#include "sgl/scene/Scene.hpp"

namespace sgl::engine {

class RenderSystem {
public:
    void onRender(scene::Scene& scene, FrameGraph& graph);

    [[nodiscard]] const Render3dSettings& getSettings() const noexcept { return m_settings; }
    [[nodiscard]] const Batch3d& getBatch3d() const noexcept { return m_batch3d; }
    [[nodiscard]] const Batch2d& getBatch2d() const noexcept { return m_batch2d; }
    [[nodiscard]] const mat3& getView2d() const noexcept { return m_view2d; }

    // Teilt Texturen pro Image-Objekt. Das Image muss den Cache ueberleben.
    [[nodiscard]] std::shared_ptr<Texture2d> getOrCreateTexture(const Image& image);
    void clearTextureCache() noexcept { m_textureCache.clear(); }

private:
    void collectCameras(const scene::Scene& scene, vec2 viewport);
    void collectLights(const scene::Scene& scene);
    void collectMeshes(scene::Scene& scene);
    void collectSprites(scene::Scene& scene);
    void collectText(scene::Scene& scene);

    Render3dSettings m_settings{};
    Batch3d          m_batch3d;
    Batch2d          m_batch2d;
    mat3             m_view2d{1.0f};
    std::unordered_map<const Image*, std::shared_ptr<Texture2d>> m_textureCache;
};

[[nodiscard]] std::shared_ptr<RenderSystem> RegisterRenderSystem(
    flecs::world& world, scene::Scene& scene, FrameGraph& graph,
    std::shared_ptr<RenderSystem> system = {});

}  // namespace sgl::engine
