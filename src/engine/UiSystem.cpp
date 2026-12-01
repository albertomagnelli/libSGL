#include <sgl/engine/UiSystem.hpp>

#include <algorithm>
#include <string>

#include <sgl/Render2d.hpp>
#include <sgl/Window.hpp>
#include <sgl/engine/FrameGraph.hpp>

namespace sgl::engine {

Rectangle ResolveUiRect(const UiElement& element, const vec2 viewport) {
    Rectangle rect = element.rect;

    switch (element.anchor) {
    case UiAnchor::TopLeft:
        break;
    case UiAnchor::TopCenter:
        rect.x = (viewport.x - rect.width) * 0.5f + rect.x;
        break;
    case UiAnchor::TopRight:
        rect.x = viewport.x - rect.width - rect.x;
        break;
    case UiAnchor::Center:
        rect.x = (viewport.x - rect.width) * 0.5f + rect.x;
        rect.y = (viewport.y - rect.height) * 0.5f + rect.y;
        break;
    case UiAnchor::BottomLeft:
        rect.y = viewport.y - rect.height - rect.y;
        break;
    case UiAnchor::BottomCenter:
        rect.x = (viewport.x - rect.width) * 0.5f + rect.x;
        rect.y = viewport.y - rect.height - rect.y;
        break;
    case UiAnchor::BottomRight:
        rect.x = viewport.x - rect.width - rect.x;
        rect.y = viewport.y - rect.height - rect.y;
        break;
    }

    rect.x += element.offset.x;
    rect.y += element.offset.y;
    return rect;
}

bool UiSystem::consumeClick(const std::string_view id) {
    if (m_lastClicked != id) return false;
    m_lastClicked.clear();
    return true;
}

void UiSystem::onRender(scene::Scene& scene, FrameGraph& graph) {
    m_lastClicked.clear();

    vec2 viewport = m_viewportOverride;
    if (viewport.x <= 0.0f || viewport.y <= 0.0f) {
        viewport = vec2(static_cast<f32>(std::max(GetScreenWidth(), 1)),
                        static_cast<f32>(std::max(GetScreenHeight(), 1)));
    }

    m_ui.setFont(GetDefaultFont2d());

    m_batch2d.clear();
    BeginBatch2d(&m_batch2d);

    scene.world.each([&](flecs::entity entity, UiElement& element) {
        if (!element.visible) return;

        const Rectangle bounds = ResolveUiRect(element, viewport);
        const std::string id =
            element.id.empty() ? ("ui_" + std::to_string(entity.id())) : element.id;

        switch (element.type) {
        case UiElementType::Panel:
            m_ui.panel(bounds);
            break;
        case UiElementType::Label:
            m_ui.label(bounds, element.text);
            break;
        case UiElementType::Button:
            if (m_ui.button(id, bounds, element.text)) m_lastClicked = id;
            break;
        case UiElementType::Checkbox:
            if (m_ui.checkbox(id, bounds, element.text, element.checked)) m_lastClicked = id;
            break;
        case UiElementType::Slider:
            if (m_ui.slider(id, bounds, element.value, element.minValue, element.maxValue)) {
                m_lastClicked = id;
            }
            break;
        }
    });

    EndBatch2d();
    if (!m_batch2d.isEmpty()) graph.submit2d(m_batch2d);
}

std::shared_ptr<UiSystem> RegisterUiSystem(flecs::world& world, scene::Scene& scene,
                                           FrameGraph& graph, std::shared_ptr<UiSystem> system) {
    if (!system) system = std::make_shared<UiSystem>();
    world.system("UiSystem")
        .kind(scene.renderPhase())
        .run([system, &scene, &graph](flecs::iter&) { system->onRender(scene, graph); });
    return system;
}

}  // namespace sgl::engine
