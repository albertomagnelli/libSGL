#include <catch_amalgamated.hpp>

#include <string>

#include <sgl/ecs/Registry.hpp>

using namespace sgl;
using namespace sgl::ecs;

namespace {

struct Position {
    vec3 value{0.0f};
};

struct Velocity {
    vec3 value{0.0f};
};

struct Name {
    std::string value;
};

}  // namespace

TEST_CASE("Registry erstellt und recycelt Entities", "[ecs][registry]") {
    Registry registry;
    REQUIRE(registry.aliveCount() == 0);

    const Entity first = registry.create();
    REQUIRE(registry.alive(first));
    REQUIRE(registry.aliveCount() == 1);

    registry.destroy(first);
    REQUIRE_FALSE(registry.alive(first));
    REQUIRE(registry.aliveCount() == 0);

    const Entity second = registry.create();
    REQUIRE(second.id == first.id);
    REQUIRE(second.gen != first.gen);
    REQUIRE_FALSE(registry.alive(first));
    REQUIRE(registry.alive(second));
}

TEST_CASE("Registry verwaltet Komponenten", "[ecs][registry]") {
    Registry registry;
    const Entity entity = registry.create();

    Position& position = registry.emplace<Position>(entity, vec3{1.0f, 2.0f, 3.0f});
    REQUIRE(position.value == vec3(1.0f, 2.0f, 3.0f));
    REQUIRE(registry.has<Position>(entity));
    REQUIRE_FALSE(registry.has<Velocity>(entity));

    registry.emplace<Velocity>(entity, vec3{4.0f, 5.0f, 6.0f});
    REQUIRE(registry.has<Velocity>(entity));

    registry.remove<Position>(entity);
    REQUIRE_FALSE(registry.has<Position>(entity));
    REQUIRE(registry.has<Velocity>(entity));

    REQUIRE_THROWS_AS(registry.get<Position>(entity), EcsError);
    REQUIRE(registry.get<Velocity>(entity).value == vec3(4.0f, 5.0f, 6.0f));

    registry.destroy(entity);
    REQUIRE_FALSE(registry.has<Velocity>(entity));
    REQUIRE_THROWS_AS(registry.emplace<Position>(entity), EcsError);
}

TEST_CASE("Registry-View iteriert passende Entities", "[ecs][registry]") {
    Registry registry;
    const Entity a = registry.create();
    const Entity b = registry.create();
    const Entity c = registry.create();

    registry.emplace<Position>(a, vec3{1.0f});
    registry.emplace<Position>(b, vec3{2.0f});
    registry.emplace<Position>(c, vec3{3.0f});
    registry.emplace<Velocity>(a, vec3{10.0f});
    registry.emplace<Velocity>(c, vec3{30.0f});

    std::size_t positions = 0;
    for (auto [entity, position] : registry.view<Position>()) {
        (void)entity;
        positions += static_cast<std::size_t>(position.value.x);
    }
    REQUIRE(positions == 6);

    std::size_t withVelocity = 0;
    f32 sum = 0.0f;
    for (auto [entity, position, velocity] : registry.view<Position, Velocity>()) {
        (void)entity;
        (void)position;
        sum += velocity.value.x;
        ++withVelocity;
    }
    REQUIRE(withVelocity == 2);
    REQUIRE(sum == 40.0f);
}

TEST_CASE("Registry clear entfernt Entities und Komponenten", "[ecs][registry]") {
    Registry registry;
    const Entity entity = registry.create();
    registry.emplace<Name>(entity, Name{"Player"});
    REQUIRE(registry.aliveCount() == 1);

    registry.clear();
    REQUIRE(registry.aliveCount() == 0);
    REQUIRE_FALSE(registry.alive(entity));

    const Entity next = registry.create();
    REQUIRE(registry.alive(next));
    REQUIRE_FALSE(registry.has<Name>(next));
}

TEST_CASE("ComponentStorage bleibt bei vielen destroy/create-Zyklen konsistent",
          "[ecs][registry][sparse]") {
    Registry registry;
    std::vector<Entity> entities;
    entities.reserve(1000);

    for (u32 i = 0; i < 1000; ++i) {
        const Entity entity = registry.create();
        registry.emplace<Position>(entity, vec3(static_cast<f32>(i)));
        entities.push_back(entity);
    }

    for (u32 i = 0; i < 1000; i += 2) {
        registry.destroy(entities[i]);
    }

    for (u32 i = 1; i < 1000; i += 2) {
        REQUIRE(registry.has<Position>(entities[i]));
        REQUIRE(registry.get<Position>(entities[i]).value.x == static_cast<f32>(i));
    }

    for (u32 i = 0; i < 500; ++i) {
        const Entity entity = registry.create();
        REQUIRE(registry.emplace<Position>(entity, vec3(-1.0f)).value.x == -1.0f);
        REQUIRE(registry.has<Position>(entity));
    }
}
