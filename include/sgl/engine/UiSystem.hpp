#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · UiSystem (Retained-Mode-Ergaenzung)
//
// UiElement-Components beschreiben Panels, Labels, Buttons, Checkboxen und
// Slider. UiSystem loest Anker gegen den Viewport auf und zeichnet ueber die
// bestehende Ui2d-API. Immediate-Mode-Ui2d bleibt fuer Debug-HUDs erhalten.
// ─────────────────────────────────────────────────────────────────────────────

#include <memory>
#include <string>
#include <string_view>

#include <flecs.h>

#include "sgl/Ui2d.hpp"
#include "sgl/scene/Scene.hpp"

namespace sgl::engine {

class FrameGraph;

enum class UiAnchor {
    TopLeft,
    TopCenter,
    TopRight,
    Center,
    BottomLeft,
    BottomCenter,
    BottomRight,
};

enum class UiElementType {
    Panel,
    Label,
    Button,
    Checkbox,
    Slider,
};

struct UiElement {
    UiElementType type{UiElementType::Label};
    std::string   id;
    std::string   text;
    Rectangle     rect{0.0f, 0.0f, 120.0f, 32.0f};
    UiAnchor      anchor{UiAnchor::TopLeft};
    vec2          offset{0.0f};

    bool visible{true};
    bool enabled{true};
    bool checked{false};
    f32  value{0.0f};
    f32  minValue{0.0f};
    f32  maxValue{1.0f};
};

// rect.x/rect.y sind bei rechten/unteren Ankern der Abstand zur Kante.
[[nodiscard]] Rectangle ResolveUiRect(const UiElement& element, vec2 viewport);

class UiSystem {
public:
    void onRender(scene::Scene& scene, FrameGraph& graph);

    [[nodiscard]] const std::string& getLastClicked() const noexcept { return m_lastClicked; }
    [[nodiscard]] bool consumeClick(std::string_view id);

    void setViewport(vec2 viewport) noexcept { m_viewportOverride = viewport; }
    [[nodiscard]] Ui2d& getUi() noexcept { return m_ui; }

private:
    Ui2d    m_ui;
    Batch2d m_batch2d;
    vec2    m_viewportOverride{-1.0f, -1.0f};
    std::string m_lastClicked;
};

[[nodiscard]] std::shared_ptr<UiSystem> RegisterUiSystem(
    flecs::world& world, scene::Scene& scene, FrameGraph& graph,
    std::shared_ptr<UiSystem> system = {});

}  // namespace sgl::engine
