#include <catch_amalgamated.hpp>

#include <sgl/engine/PhysicsSystem.hpp>

using namespace sgl;
using namespace sgl::ecs;
using namespace sgl::engine;
using sgl::scene::Scene;

TEST_CASE("PhysicsSystem laesst einen 2D-Koerper auf dem Boden landen", "[engine][physics]") {
    Scene scene;

    const Entity floorEntity = scene.createEntity("Floor");
    scene.registry.emplace<Transform>(floorEntity).position = vec3(0.0f, 100.0f, 0.0f);
    Collider2d& floorCollider = scene.registry.emplace<Collider2d>(floorEntity);
    floorCollider.shape = Aabb2d{vec2(-100.0f, 0.0f), vec2(100.0f, 10.0f)};

    const Entity boxEntity = scene.createEntity("Box");
    Transform& boxTransform = scene.registry.emplace<Transform>(boxEntity);
    boxTransform.position = vec3(0.0f, 0.0f, 0.0f);
    Collider2d& boxCollider = scene.registry.emplace<Collider2d>(boxEntity);
    boxCollider.shape = Aabb2d{vec2(-10.0f, -10.0f), vec2(10.0f, 10.0f)};
    Rigidbody2d& body = scene.registry.emplace<Rigidbody2d>(boxEntity);

    PhysicsSystem system;
    system.gravity2d = vec2(0.0f, 980.0f);

    for (i32 step = 0; step < 120; ++step) {
        system.onFixedUpdate(scene, 1.0f / 60.0f);
    }

    REQUIRE(body.grounded);
    REQUIRE(body.collisions > 0);
    REQUIRE(boxTransform.position.y == Catch::Approx(90.0f).margin(1.0f));
    REQUIRE(boxTransform.position.y <= 91.0f);
}

TEST_CASE("PhysicsSystem bewegt kinematische Koerper nicht", "[engine][physics]") {
    Scene scene;

    const Entity floorEntity = scene.createEntity("Floor");
    scene.registry.emplace<Transform>(floorEntity).position = vec3(0.0f, 100.0f, 0.0f);
    scene.registry.emplace<Collider2d>(floorEntity).shape =
        Aabb2d{vec2(-100.0f, 0.0f), vec2(100.0f, 10.0f)};

    const Entity boxEntity = scene.createEntity("Kinematic");
    Transform& transform = scene.registry.emplace<Transform>(boxEntity);
    transform.position = vec3(5.0f, 5.0f, 0.0f);
    scene.registry.emplace<Collider2d>(boxEntity);
    Rigidbody2d& body = scene.registry.emplace<Rigidbody2d>(boxEntity);
    body.isKinematic = true;

    PhysicsSystem system;
    for (i32 step = 0; step < 60; ++step) {
        system.onFixedUpdate(scene, 1.0f / 60.0f);
    }

    REQUIRE(transform.position == vec3(5.0f, 5.0f, 0.0f));
}

TEST_CASE("PhysicsSystem laesst einen 3D-Koerper auf dem Boden landen", "[engine][physics]") {
    Scene scene;

    const Entity floorEntity = scene.createEntity("Floor");
    scene.registry.emplace<Transform>(floorEntity).position = vec3(0.0f);
    Collider3d& floorCollider = scene.registry.emplace<Collider3d>(floorEntity);
    floorCollider.shape = Aabb3d{vec3(-10.0f, -1.0f, -10.0f), vec3(10.0f, 0.0f, 10.0f)};

    const Entity boxEntity = scene.createEntity("Box");
    Transform& transform = scene.registry.emplace<Transform>(boxEntity);
    transform.position = vec3(0.0f, 5.0f, 0.0f);
    scene.registry.emplace<Collider3d>(boxEntity);
    Rigidbody3d& body = scene.registry.emplace<Rigidbody3d>(boxEntity);

    PhysicsSystem system;
    system.gravity3d = vec3(0.0f, -9.81f, 0.0f);

    for (i32 step = 0; step < 180; ++step) {
        system.onFixedUpdate(scene, 1.0f / 60.0f);
    }

    REQUIRE(body.grounded);
    REQUIRE(transform.position.y == Catch::Approx(0.5f).margin(0.2f));
}

TEST_CASE("PhysicsSystem ignoriert Trigger-Collider als Hindernis", "[engine][physics]") {
    Scene scene;

    const Entity triggerEntity = scene.createEntity("Trigger");
    scene.registry.emplace<Transform>(triggerEntity).position = vec3(0.0f, 20.0f, 0.0f);
    Collider2d& trigger = scene.registry.emplace<Collider2d>(triggerEntity);
    trigger.shape = Aabb2d{vec2(-100.0f, 0.0f), vec2(100.0f, 10.0f)};
    trigger.isTrigger = true;

    const Entity boxEntity = scene.createEntity("Box");
    Transform& transform = scene.registry.emplace<Transform>(boxEntity);
    transform.position = vec3(0.0f, 0.0f, 0.0f);
    scene.registry.emplace<Collider2d>(boxEntity);
    Rigidbody2d& body = scene.registry.emplace<Rigidbody2d>(boxEntity);

    PhysicsSystem system;
    for (i32 step = 0; step < 120; ++step) {
        system.onFixedUpdate(scene, 1.0f / 60.0f);
    }

    REQUIRE_FALSE(body.grounded);
    REQUIRE(transform.position.y > 100.0f);
}
