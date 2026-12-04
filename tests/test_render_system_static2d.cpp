#include <catch_amalgamated.hpp>

#include <cstddef>

#include <sgl/engine.hpp>

using namespace sgl;

namespace {

std::size_t RenderFrameOnce(engine::FrameGraph& graph, engine::RenderSystem& renderSystem,
                            Scene& scene) {
    const std::size_t before = graph.batchCount2d();
    graph.beginFrame(Render3dSettings{});
    renderSystem.onRender(scene, graph);
    return graph.batchCount2d() - before;
}

}  // namespace

TEST_CASE("RenderSystem baut und reicht StaticBatch2d ein",
          "[engine][rendersystem][static2d]") {
    Scene scene("Static2d");
    engine::FrameGraph graph;
    engine::RenderSystem renderSystem;

    auto& level = renderSystem.staticBatch2d();
    level.addRectangle(0.0f, 0.0f, 100.0f, 100.0f, RED);
    level.addCircle({50.0f, 50.0f}, 20.0f, BLUE);

    CHECK(RenderFrameOnce(graph, renderSystem, scene) == 1u);
    CHECK_FALSE(level.isDirty());
    CHECK(level.vertexCount() > 0u);

    const std::size_t vertices = level.vertexCount();

    CHECK(RenderFrameOnce(graph, renderSystem, scene) == 1u);
    CHECK(level.vertexCount() == vertices);
    CHECK_FALSE(level.isDirty());

    level.addLine({0.0f, 0.0f}, {10.0f, 10.0f}, GREEN);
    CHECK(level.isDirty());

    CHECK(RenderFrameOnce(graph, renderSystem, scene) == 1u);
    CHECK(level.vertexCount() > vertices);
    CHECK_FALSE(level.isDirty());
}
