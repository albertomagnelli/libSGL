#include <catch_amalgamated.hpp>

#include <memory>

#include <sgl/DefaultFont.hpp>
#include <sgl/engine.hpp>

using namespace sgl;

TEST_CASE("RenderSystem zeichnet Text3d ueber TextMeshCache3d",
          "[engine][rendersystem][text3d]") {
    Scene scene("Text3d");
    engine::FrameGraph graph;
    engine::RenderSystem renderSystem;

    auto font = std::make_shared<Font3d>(Font3d::FromMemory(GetDefaultFontData()));
    REQUIRE(font->isValid());

    Transform transform;
    transform.position = vec3(0.0f, 1.0f, 0.0f);

    auto entity = scene.createEntity("Text");
    entity.set<Transform>(transform);
    entity.set<engine::Text3d>(engine::Text3d{
        .font = font,
        .text = "Hello",
        .size = 1.0f,
        .depth = 0.2f,
        .quality = MeshQuality::Low,
        .material = nullptr,
        .visible = true,
    });

    graph.beginFrame(Render3dSettings{});
    renderSystem.onRender(scene, graph);

    CHECK(renderSystem.getBatch3d().getInstanceCount() == 1u);
    CHECK(renderSystem.textMeshCacheSize() == 1u);

    renderSystem.onRender(scene, graph);
    CHECK(renderSystem.getBatch3d().getInstanceCount() == 1u);
    CHECK(renderSystem.textMeshCacheSize() == 1u);
}

TEST_CASE("Statischer Text3d laeuft ueber den persistenten Batch",
          "[engine][rendersystem][text3d][static]") {
    Scene scene("Text3dStatic");
    engine::FrameGraph graph;
    engine::RenderSystem renderSystem;

    auto font = std::make_shared<Font3d>(Font3d::FromMemory(GetDefaultFontData()));
    REQUIRE(font->isValid());

    const auto makeText = [&](std::string name, vec3 position, bool staticText) {
        auto entity = scene.createEntity(std::move(name));
        Transform transform;
        transform.position = position;
        entity.set<Transform>(transform);
        entity.set<engine::Text3d>(engine::Text3d{
            .font = font,
            .text = "Hallo",
            .size = 1.0f,
            .depth = 0.2f,
            .quality = MeshQuality::Low,
            .material = nullptr,
            .visible = true,
        });
        if (staticText) entity.add<engine::StaticRender>();
        return entity;
    };

    auto staticText = makeText("StaticText", vec3(0.0f, 1.0f, 0.0f), true);
    makeText("DynamicText", vec3(0.0f, 0.0f, 0.0f), false);

    graph.beginFrame(Render3dSettings{});
    renderSystem.onRender(scene, graph);

    // Statische und dynamische Texte trennen sich in die beiden Batches.
    CHECK(renderSystem.staticBatch3d().getInstanceCount() == 1u);
    CHECK(renderSystem.getBatch3d().getInstanceCount() == 1u);
    CHECK(renderSystem.textMeshCacheSize() == 1u);
    CHECK(renderSystem.staticBatchRebuilds() == 1u);

    // Unveraenderte Frames bauen den persistenten Batch nicht erneut auf.
    const u64 rebuildsAfterFirst = renderSystem.staticBatchRebuilds();
    for (u64 frame = 0; frame < 3u; ++frame) {
        graph.beginFrame(Render3dSettings{});
        renderSystem.onRender(scene, graph);
    }
    CHECK(renderSystem.staticBatchRebuilds() == rebuildsAfterFirst);
    CHECK(renderSystem.staticBatch3d().getInstanceCount() == 1u);

    // Ein geaenderter Text veraendert die Signatur: der Batch wird neu gebaut.
    staticText.set<engine::Text3d>(engine::Text3d{
        .font = font,
        .text = "Hallo Welt",
        .size = 1.0f,
        .depth = 0.2f,
        .quality = MeshQuality::Low,
        .material = nullptr,
        .visible = true,
    });

    graph.beginFrame(Render3dSettings{});
    renderSystem.onRender(scene, graph);

    CHECK(renderSystem.staticBatchRebuilds() == rebuildsAfterFirst + 1u);
    CHECK(renderSystem.staticBatch3d().getInstanceCount() == 1u);
    CHECK(renderSystem.textMeshCacheSize() == 2u);
}
