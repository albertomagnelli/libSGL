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
#include <vector>

#include <flecs.h>

#include "sgl/engine/ExtractSystem.hpp"
#include "sgl/engine/FrameGraph.hpp"
#include "sgl/engine/RenderComponents.hpp"
#include "sgl/StaticBatch2d.hpp"
#include "sgl/scene/Scene.hpp"

namespace sgl::engine {

class RenderSystem {
public:
    void onRender(scene::Scene& scene, FrameGraph& graph, flecs::world* stage = nullptr);

    [[nodiscard]] const Render3dSettings& getSettings() const noexcept { return m_settings; }
    [[nodiscard]] const Batch3d& getBatch3d() const noexcept { return m_batch3d; }
    [[nodiscard]] const Batch2d& getBatch2d() const noexcept { return m_batch2d; }
    [[nodiscard]] const mat3& getView2d() const noexcept { return m_view2d; }

    // Persistenter 3D-Batch der statischen Szene: bleibt unveraendert, solange
    // keine statische Instanz und keine Kameraenderung anliegt.
    [[nodiscard]] const Batch3d& staticBatch3d() const noexcept { return m_staticBatch3d; }
    [[nodiscard]] u64 staticBatchRebuilds() const noexcept { return m_staticBatchRebuilds; }

    // Teilt Texturen pro Image-Objekt. Das Image muss den Cache ueberleben.
    [[nodiscard]] std::shared_ptr<Texture2d> getOrCreateTexture(const Image& image);
    void clearTextureCache() noexcept { m_textureCache.clear(); }

    [[nodiscard]] std::size_t staticMeshCount() const noexcept { return m_extract.staticCount(); }
    [[nodiscard]] std::size_t dynamicMeshCount() const noexcept { return m_extract.dynamicCount(); }
    [[nodiscard]] std::size_t drawGroupCount() const noexcept { return m_extract.groupCount(); }
    [[nodiscard]] std::size_t textMeshCacheSize() const noexcept { return m_textCache.size(); }
    [[nodiscard]] StaticBatch2d& staticBatch2d() noexcept { return m_static2d; }
    [[nodiscard]] const StaticBatch2d& staticBatch2d() const noexcept { return m_static2d; }
    [[nodiscard]] const ExtractSystem& extractSystem() const noexcept { return m_extract; }
    [[nodiscard]] ExtractSystem& extractSystem() noexcept { return m_extract; }

private:
    struct MeshDraw {
        const Mesh* mesh{nullptr};
        const Material* material{nullptr};
        mat4 transform{1.0f};
        AssetId meshId{};
        AssetId materialId{};
        u32 group{kNoDrawGroup};
        RenderContentKind kind{RenderContentKind::Unknown};
    };

    void collectCameras(const scene::Scene& scene, vec2 viewport);
    void collectLights(const scene::Scene& scene);
    void collectMeshes(scene::Scene& scene, flecs::world* stage);
    void rebuildStaticBatch3d(const mat4& view);
    void collectStaticText3d(scene::Scene& scene);
    void collectText3d(scene::Scene& scene);
    void collectSprites(scene::Scene& scene);
    void collectText(scene::Scene& scene);

    Render3dSettings m_settings{};
    Batch3d          m_batch3d;
    Batch3d          m_staticBatch3d;
    Batch2d          m_batch2d;
    mat3             m_view2d{1.0f};
    bool             m_staticBatchValid{false};
    u64              m_staticBatchRevision{0};
    mat4             m_staticBatchView{1.0f};
    u64              m_staticBatchRebuilds{0};

    // Statische 3D-Texte (Text3d mit StaticRender) Teil des persistenten Batches:
    // dieselben Instanzdaten wie die statischen Mesh-Instanzen. Die shared_ptr
    // halten die Meshes des Text-Caches am Leben, solange der Batch sie zeigt.
    std::vector<MeshDraw>              m_staticTextDraws;
    std::vector<std::shared_ptr<Mesh>> m_staticTextMeshes;
    u64              m_staticTextSignature{0};
    u64              m_staticTextSignatureCached{0};

    std::unordered_map<const Image*, std::shared_ptr<Texture2d>> m_textureCache;
    ExtractSystem    m_extract;
    TextMeshCache3d  m_textCache;
    StaticBatch2d    m_static2d;
    std::shared_ptr<Material> m_defaultTextMaterial;
};

[[nodiscard]] std::shared_ptr<RenderSystem> RegisterRenderSystem(
    flecs::world& world, scene::Scene& scene, FrameGraph& graph,
    std::shared_ptr<RenderSystem> system = {});

}  // namespace sgl::engine
