#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · FrameGraph (Skelett)
//
// Buendelt 3D- und 2D-Batches in einem Frame. In dieser Ausbaustufe delegiert
// der Graph nur an die bestehenden Renderer-Aufrufe; spaetere Phasen haengen
// hier Shadow-/PostProcess-/UI-Paesse ein, ohne die Aufrufer zu aendern.
// ─────────────────────────────────────────────────────────────────────────────

#include <cstddef>
#include <utility>
#include <vector>

#include "sgl/Render2d.hpp"
#include "sgl/Render3d.hpp"

namespace sgl {

class ShaderBackground;

namespace engine {

class FrameGraph {
public:
    FrameGraph() = default;

    FrameGraph(const FrameGraph&) = delete;
    FrameGraph& operator=(const FrameGraph&) = delete;

    void beginFrame(const Render3dSettings& settings);
    void submit3d(const Batch3d& batch);
    void submit2d(const Batch2d& batch, const mat3& transform = mat3(1.0f));
    void endFrame();

    // Systeme (z. B. RenderSystem) koennen die Einstellungen waehrend eines
    // aktiven Frames aktualisieren, bevor endFrame() rendert.
    void setSettings(const Render3dSettings& settings) noexcept;
    [[nodiscard]] const Render3dSettings& getSettings() const noexcept { return m_settings; }

    // Post-Processing wird als Graph-Zustand gehalten. Render3d fuehrt die
    // Kette aus; der Graph bestimmt Einstellungen und Aktivierung.
    void setPostProcess(const PostProcessSettings& settings) noexcept;
    void setPostProcessEnabled(bool enabled) noexcept;
    [[nodiscard]] const PostProcessSettings& getPostProcess() const noexcept {
        return m_postProcess;
    }
    [[nodiscard]] bool isPostProcessEnabled() const noexcept { return m_postProcessEnabled; }

    // Optionaler Vollbild-Hintergrund aus einem Fragment-Shader. Der Zeiger
    // bleibt über Frames erhalten und wird bei setSettings() nicht
    // überschrieben, damit der RenderSystem seine eigenen Settings einreichen
    // kann.
    void setShaderBackground(const ShaderBackground* background) noexcept;
    [[nodiscard]] const ShaderBackground* getShaderBackground() const noexcept {
        return m_shaderBackground;
    }

    // Framebuffer-/Viewportgroesse des aktuellen Frames; RenderSystem nutzt sie
    // fuer 2D-Kameras, statt global GetScreenWidth/Height zu lesen.
    void setViewport(vec2 viewport) noexcept { m_viewport = viewport; }
    [[nodiscard]] vec2 getViewport() const noexcept { return m_viewport; }

    [[nodiscard]] bool isActive() const noexcept { return m_active; }
    [[nodiscard]] std::size_t batchCount3d() const noexcept { return m_batches3d.size(); }
    [[nodiscard]] std::size_t batchCount2d() const noexcept { return m_batches2d.size(); }

private:
    Render3dSettings m_settings{};
    PostProcessSettings m_postProcess{};
    bool m_postProcessEnabled{false};
    const ShaderBackground* m_shaderBackground{nullptr};
    vec2 m_viewport{0.0f};
    std::vector<const Batch3d*> m_batches3d;
    std::vector<std::pair<const Batch2d*, mat3>> m_batches2d;
    bool m_active{false};
};

}  // namespace engine
}  // namespace sgl
