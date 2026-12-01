#include <catch_amalgamated.hpp>

#include <memory>

#include <sgl/scene/Scene.hpp>
#include <sgl/engine/RenderComponents.hpp>

using namespace sgl;
using namespace sgl::scene;
using namespace sgl::engine;

TEST_CASE("Render-Components haben sinnvolle Defaults", "[engine][render_components]") {
    const SpriteRenderer sprite;
    REQUIRE(sprite.texture == nullptr);
    REQUIRE(sprite.tint.r == WHITE.r);
    REQUIRE(sprite.visible);
    REQUIRE(sprite.sortingOrder == 0);
    REQUIRE(sprite.source.width == 0.0f);

    const MeshRenderer mesh;
    REQUIRE(mesh.mesh == nullptr);
    REQUIRE(mesh.material == nullptr);
    REQUIRE(mesh.castShadow);
    REQUIRE(mesh.visible);

    const Camera camera;
    REQUIRE(camera.is3d);
    REQUIRE(camera.primary);
    REQUIRE(camera.camera3d.fovYDegrees == 60.0f);

    const Light light;
    REQUIRE(light.data.type == LightType::Point);
}

TEST_CASE("Render-Components lassen sich in der Scene halten", "[engine][render_components]") {
    Scene scene("Test");
    const Entity entity = scene.createEntity("Entity");

    const auto texture = std::make_shared<Texture2d>();
    const auto mesh = std::make_shared<Mesh>();

    SpriteRenderer& sprite = entity.ensure<SpriteRenderer>();
    sprite.texture = texture;
    sprite.tint = Color{10, 20, 30, 255};
    sprite.sortingOrder = 3;

    MeshRenderer& meshRenderer = entity.ensure<MeshRenderer>();
    meshRenderer.mesh = mesh;

    entity.set<Camera>(Camera{.is3d = false, .primary = false});
    entity.ensure<Light>();

    REQUIRE(entity.get<SpriteRenderer>().texture == texture);
    REQUIRE(entity.get<MeshRenderer>().mesh == mesh);
    REQUIRE_FALSE(entity.get<Camera>().is3d);
    REQUIRE(entity.has<Light>());

    std::size_t sprites = 0;
    scene.world.each<SpriteRenderer>(
        [&](flecs::entity, SpriteRenderer&) { ++sprites; });
    REQUIRE(sprites == 1);
}
