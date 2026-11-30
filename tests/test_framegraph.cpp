#include <catch_amalgamated.hpp>

#include <sgl/engine/FrameGraph.hpp>

using namespace sgl;

TEST_CASE("FrameGraph verwaltet 2D- und 3D-Batches", "[engine][framegraph]") {
    engine::FrameGraph graph;
    REQUIRE_FALSE(graph.isActive());

    Render3dSettings settings;
    graph.beginFrame(settings);
    REQUIRE(graph.isActive());
    REQUIRE(graph.batchCount3d() == 0);
    REQUIRE(graph.batchCount2d() == 0);

    Batch3d batch3d;
    Batch2d batch2d;
    graph.submit3d(batch3d);
    graph.submit2d(batch2d);
    REQUIRE(graph.batchCount3d() == 1);
    REQUIRE(graph.batchCount2d() == 1);

    // Doppeltes beginFrame darf den laufenden Frame nicht zuruecksetzen.
    graph.beginFrame(settings);
    REQUIRE(graph.batchCount3d() == 1);
    REQUIRE(graph.batchCount2d() == 1);

    graph.submit3d(batch3d);
    REQUIRE(graph.batchCount3d() == 2);
}

TEST_CASE("FrameGraph haelt Post-Processing-Einstellungen", "[engine][framegraph][postprocess]") {
    engine::FrameGraph graph;
    graph.beginFrame(Render3dSettings{});
    REQUIRE_FALSE(graph.isPostProcessEnabled());

    PostProcessSettings post;
    post.exposure = 1.25f;
    post.vignette.intensity = 0.4f;

    graph.setPostProcess(post);
    REQUIRE(graph.isPostProcessEnabled());
    REQUIRE(graph.getPostProcess().exposure == 1.25f);
    REQUIRE(graph.getPostProcess().vignette.intensity == 0.4f);
    REQUIRE(graph.getSettings().usePostProcess);

    graph.setPostProcessEnabled(false);
    REQUIRE_FALSE(graph.isPostProcessEnabled());
    REQUIRE_FALSE(graph.getSettings().usePostProcess);
}

TEST_CASE("FrameGraph speichert die Viewportgroesse", "[engine][framegraph][viewport]") {
    engine::FrameGraph graph;
    graph.setViewport(vec2(1280.0f, 720.0f));
    REQUIRE(graph.getViewport() == vec2(1280.0f, 720.0f));
}
