#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · RenderSystem
//
// Uebersetzt Render-Components (MeshRenderer/SpriteRenderer) und
// Transform-Komponenten in Batches und reicht sie an den FrameGraph weiter.
// Kamera und Lichter werden aus Camera-/Light-Components aufgebaut.
// ─────────────────────────────────────────────────────────────────────────────

#include "sgl/engine/FrameGraph.hpp"
#include "sgl/engine/RenderComponents.hpp"
#include "sgl/engine/System.hpp"
#include "sgl/scene/Scene.hpp"

namespace sgl::engine {

class RenderSystem final : public System {
public:
    void onRender(scene::Scene& scene, FrameGraph& graph) override;

    [[nodiscard]] const Render3dSettings& getSettings() const noexcept { return m_settings; }
    [[nodiscard]] const Batch3d& getBatch3d() const noexcept { return m_batch3d; }
    [[nodiscard]] const Batch2d& getBatch2d() const noexcept { return m_batch2d; }

private:
    void collectCameras(const scene::Scene& scene);
    void collectLights(const scene::Scene& scene);
    void collectMeshes(scene::Scene& scene);
    void collectSprites(scene::Scene& scene);
    void collectText(scene::Scene& scene);

    Render3dSettings m_settings{};
    Batch3d          m_batch3d;
    Batch2d          m_batch2d;
    mat3             m_view2d{1.0f};
};

}  // namespace sgl::engine
