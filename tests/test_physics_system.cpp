#include <catch_amalgamated.hpp>

#include <sgl/engine/PhysicsSystem.hpp>

using namespace sgl;
using namespace sgl::scene;
using namespace sgl::engine;
using sgl::scene::Scene;

TEST_CASE("PhysicsSystem laesst einen 2D-Koerper auf dem Boden landen", "[engine][physics]") {
    Scene scene;

    const Entity floorEntity = scene.createEntity("Floor");
    floorEntity.ensure<Transform>().position = vec3(0.0f, 100.0f, 0.0f);
    floorEntity.ensure<Collider2d>().shape =
        Aabb2d{vec2(-100.0f, 0.0f), vec2(100.0f, 10.0f)};

    const Entity boxEntity = scene.createEntity("Box");
    boxEntity.ensure<Transform>().position = vec3(0.0f, 0.0f, 0.0f);
    boxEntity.ensure<Collider2d>().shape =
        Aabb2d{vec2(-10.0f, -10.0f), vec2(10.0f, 10.0f)};
    boxEntity.ensure<Rigidbody2d>();

    // Nach allen ensure()-Aufrufen sind die Komponenten-Referenzen stabil.
    Transform& boxTransform = boxEntity.get_mut<Transform>();
    Rigidbody2d& body = boxEntity.get_mut<Rigidbody2d>();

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
    floorEntity.ensure<Transform>().position = vec3(0.0f, 100.0f, 0.0f);
    floorEntity.ensure<Collider2d>().shape =
        Aabb2d{vec2(-100.0f, 0.0f), vec2(100.0f, 10.0f)};

    const Entity boxEntity = scene.createEntity("Kinematic");
    boxEntity.ensure<Transform>().position = vec3(5.0f, 5.0f, 0.0f);
    boxEntity.ensure<Collider2d>();
    boxEntity.ensure<Rigidbody2d>().isKinematic = true;

    Transform& transform = boxEntity.get_mut<Transform>();

    PhysicsSystem system;
    for (i32 step = 0; step < 60; ++step) {
        system.onFixedUpdate(scene, 1.0f / 60.0f);
    }

    REQUIRE(transform.position == vec3(5.0f, 5.0f, 0.0f));
}

TEST_CASE("PhysicsSystem laesst einen 3D-Koerper auf dem Boden landen", "[engine][physics]") {
    Scene scene;

    const Entity floorEntity = scene.createEntity("Floor");
    floorEntity.ensure<Transform>().position = vec3(0.0f);
    floorEntity.ensure<Collider3d>().shape =
        Aabb3d{vec3(-10.0f, -1.0f, -10.0f), vec3(10.0f, 0.0f, 10.0f)};

    const Entity boxEntity = scene.createEntity("Box");
    boxEntity.ensure<Transform>().position = vec3(0.0f, 5.0f, 0.0f);
    boxEntity.ensure<Collider3d>();
    boxEntity.ensure<Rigidbody3d>();

    Transform& transform = boxEntity.get_mut<Transform>();
    Rigidbody3d& body = boxEntity.get_mut<Rigidbody3d>();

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
    triggerEntity.ensure<Transform>().position = vec3(0.0f, 20.0f, 0.0f);
    Collider2d& trigger = triggerEntity.ensure<Collider2d>();
    trigger.shape = Aabb2d{vec2(-100.0f, 0.0f), vec2(100.0f, 10.0f)};
    trigger.isTrigger = true;

    const Entity boxEntity = scene.createEntity("Box");
    boxEntity.ensure<Transform>().position = vec3(0.0f, 0.0f, 0.0f);
    boxEntity.ensure<Collider2d>();
    boxEntity.ensure<Rigidbody2d>();

    Transform& transform = boxEntity.get_mut<Transform>();
    Rigidbody2d& body = boxEntity.get_mut<Rigidbody2d>();

    PhysicsSystem system;
    for (i32 step = 0; step < 120; ++step) {
        system.onFixedUpdate(scene, 1.0f / 60.0f);
    }

    REQUIRE_FALSE(body.grounded);
    REQUIRE(transform.position.y > 100.0f);
}

TEST_CASE("PhysicsSystem bietet Velocity-Shorthands und Gravity-Konstanten", "[engine][physics]") {
    Rigidbody2d body2d;
    body2d.setVelocity(vec2(10.0f, -5.0f));
    REQUIRE(body2d.getVelocity() == vec2(10.0f, -5.0f));
    body2d.applyImpulse(vec2(2.0f, 3.0f));
    REQUIRE(body2d.getVelocity() == vec2(12.0f, -2.0f));

    Rigidbody3d body3d;
    body3d.setVelocity(vec3(1.0f, 2.0f, 3.0f));
    REQUIRE(body3d.getVelocity() == vec3(1.0f, 2.0f, 3.0f));
    body3d.applyImpulse(vec3(-1.0f, 1.0f, -1.0f));
    REQUIRE(body3d.getVelocity() == vec3(0.0f, 3.0f, 2.0f));

    const PhysicsSystem system;
    REQUIRE(system.gravity2d == kGravityScreen);
    REQUIRE(system.gravity3d == kGravityWorld);
}
