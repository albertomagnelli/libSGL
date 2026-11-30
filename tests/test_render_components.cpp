#include <catch_amalgamated.hpp>

#include <memory>

#include <sgl/ecs/Registry.hpp>
#include <sgl/engine/RenderComponents.hpp>

using namespace sgl;
using namespace sgl::ecs;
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

TEST_CASE("Render-Components lassen sich in der Registry halten", "[engine][render_components]") {
    Registry registry;
    const Entity entity = registry.create();

    const auto texture = std::make_shared<Texture2d>();
    const auto mesh = std::make_shared<Mesh>();

    SpriteRenderer& sprite = registry.emplace<SpriteRenderer>(entity);
    sprite.texture = texture;
    sprite.tint = Color{10, 20, 30, 255};
    sprite.sortingOrder = 3;

    MeshRenderer& meshRenderer = registry.emplace<MeshRenderer>(entity);
    meshRenderer.mesh = mesh;

    registry.emplace<Camera>(entity, Camera{.is3d = false, .primary = false});
    registry.emplace<Light>(entity);

    REQUIRE(registry.get<SpriteRenderer>(entity).texture == texture);
    REQUIRE(registry.get<MeshRenderer>(entity).mesh == mesh);
    REQUIRE_FALSE(registry.get<Camera>(entity).is3d);
    REQUIRE(registry.has<Light>(entity));

    std::size_t sprites = 0;
    for (auto [en, component] : registry.view<SpriteRenderer>()) {
        (void)en;
        (void)component;
        ++sprites;
    }
    REQUIRE(sprites == 1);
}
