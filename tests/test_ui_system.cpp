#include <sgl/engine/FrameGraph.hpp>
#include <sgl/Render3d.hpp>
#include <catch_amalgamated.hpp>

#include <sgl/engine/UiSystem.hpp>

using namespace sgl;
using namespace sgl::scene;
using namespace sgl::engine;
using sgl::scene::Scene;

TEST_CASE("ResolveUiRect loest Anker gegen den Viewport auf", "[engine][ui]") {
    UiElement element;
    element.rect = Rectangle{10.0f, 20.0f, 100.0f, 40.0f};
    element.offset = vec2(5.0f, -5.0f);

    element.anchor = UiAnchor::TopLeft;
    REQUIRE(ResolveUiRect(element, vec2(800.0f, 600.0f)) ==
            Rectangle{15.0f, 15.0f, 100.0f, 40.0f});

    element.anchor = UiAnchor::TopRight;
    REQUIRE(ResolveUiRect(element, vec2(800.0f, 600.0f)) ==
            Rectangle{695.0f, 15.0f, 100.0f, 40.0f});

    element.anchor = UiAnchor::Center;
    REQUIRE(ResolveUiRect(element, vec2(800.0f, 600.0f)) ==
            Rectangle{365.0f, 295.0f, 100.0f, 40.0f});

    element.anchor = UiAnchor::BottomRight;
    REQUIRE(ResolveUiRect(element, vec2(800.0f, 600.0f)) ==
            Rectangle{695.0f, 535.0f, 100.0f, 40.0f});
}

TEST_CASE("UiSystem zeichnet retained Elemente in den FrameGraph", "[engine][ui]") {
    Scene scene;

    const Entity panel = scene.createEntity("Panel");
    UiElement& panelElement = panel.ensure<UiElement>();
    panelElement.type = UiElementType::Panel;
    panelElement.rect = Rectangle{0.0f, 0.0f, 200.0f, 100.0f};

    const Entity label = scene.createEntity("Label");
    UiElement& labelElement = label.ensure<UiElement>();
    labelElement.type = UiElementType::Label;
    labelElement.text = "Hallo";

    UiSystem system;
    system.setViewport(vec2(320.0f, 200.0f));

    FrameGraph graph;
    graph.beginFrame(Render3dSettings{});
    system.onRender(scene, graph);

    REQUIRE(graph.isActive());
    REQUIRE(graph.batchCount2d() == 1);
}

TEST_CASE("UiSystem meldet Button-Klicks", "[engine][ui]") {
    const InputState savedState = g_inputStats;
    Window* const savedWindow = g_actualWindow;

    g_actualWindow = nullptr;
    g_inputStats = {};

    Scene scene;
    const Entity button = scene.createEntity("Button");
    UiElement& element = button.ensure<UiElement>();
    element.type = UiElementType::Button;
    element.id = "start";
    element.rect = Rectangle{10.0f, 10.0f, 100.0f, 40.0f};

    UiSystem system;
    system.setViewport(vec2(320.0f, 200.0f));

    FrameGraph graph;
    graph.beginFrame(Render3dSettings{});

    g_inputStats.mousePosition = vec2(50.0f, 20.0f);
    g_inputStats.mouseButtonDown[0] = true;
    g_inputStats.mouseButtonPrevious[0] = false;
    system.onRender(scene, graph);
    REQUIRE(system.getLastClicked().empty());

    g_inputStats.mouseButtonDown[0] = false;
    g_inputStats.mouseButtonPrevious[0] = true;
    system.onRender(scene, graph);

    REQUIRE(system.getLastClicked() == "start");
    REQUIRE(system.consumeClick("start"));
    REQUIRE_FALSE(system.consumeClick("start"));

    g_inputStats = savedState;
    g_actualWindow = savedWindow;
}
