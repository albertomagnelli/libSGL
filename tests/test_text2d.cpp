#include <catch_amalgamated.hpp>

#include <sgl/engine/RenderSystem.hpp>
#include <sgl/Render2d.hpp>

using namespace sgl;
using namespace sgl::scene;
using namespace sgl::engine;
using sgl::scene::Scene;

TEST_CASE("Text2d hat sinnvolle Defaults", "[engine][text]") {
    const Text2d text;
    REQUIRE(text.text.empty());
    REQUIRE(text.size == 16.0f);
    REQUIRE(text.color.r == WHITE.r);
    REQUIRE(text.visible);
    REQUIRE(text.options.maxWidth == 0.0f);
}

TEST_CASE("RenderSystem verarbeitet Text2d ohne Absturz", "[engine][text]") {
    Scene scene;
    const Entity entity = scene.createEntity("Label");
    Text2d& text = entity.ensure<Text2d>();
    text.text = "Hallo\nWelt";
    text.size = 18.0f;
    entity.ensure<Transform>().position = vec3(10.0f, 20.0f, 0.0f);

    RenderSystem system;
    FrameGraph graph;
    graph.beginFrame(Render3dSettings{});
    system.onRender(scene, graph);

    // Ohne Default-Font (kein Fenster) wird nichts gezeichnet; mit Font
    // entstehen 2D-Kommandos.
    if (g_defaultFont.isValid()) {
        REQUIRE(system.getBatch2d().getCommandCount() > 0);
    }

    // Nach dem Hinzufügen von Transform kann flecs die Komponente verschieben;
    // die alte Referenz `text` ist dann ungültig. Daher frisch holen.
    entity.ensure<Text2d>().visible = false;
    system.onRender(scene, graph);
    REQUIRE(system.getBatch2d().getCommandCount() == 0);
}
