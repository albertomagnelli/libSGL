#include <catch_amalgamated.hpp>

#include <sgl/engine/PhysicsSystem.hpp>

using namespace sgl;
using namespace sgl::ecs;
using namespace sgl::engine;
using sgl::scene::Scene;

TEST_CASE("EventBus ruft Handler typisiert auf", "[engine][events]") {
    EventBus bus;
    i32 collisions = 0;
    i32 triggers = 0;

    bus.on<CollisionEnter>([&](const CollisionEnter& event) {
        (void)event;
        ++collisions;
    });
    bus.on<TriggerEnter>([&](const TriggerEnter& event) {
        (void)event;
        ++triggers;
    });

    bus.emit(CollisionEnter{Entity{1, 0}, Entity{2, 0}});
    bus.emit(TriggerEnter{Entity{1, 0}, Entity{3, 0}});
    bus.emit(CollisionEnter{Entity{1, 0}, Entity{4, 0}});

    REQUIRE(collisions == 2);
    REQUIRE(triggers == 1);

    bus.post(CollisionExit{Entity{1, 0}, Entity{2, 0}});
    i32 exits = 0;
    bus.on<CollisionExit>([&](const CollisionExit&) { ++exits; });
    REQUIRE(exits == 0);
    bus.dispatch();
    REQUIRE(exits == 1);
}

TEST_CASE("PhysicsSystem emittiert CollisionEnter und CollisionExit", "[engine][events][physics]") {
    Scene scene;

    const Entity floorEntity = scene.createEntity("Floor");
    scene.registry.emplace<Transform>(floorEntity).position = vec3(0.0f, 100.0f, 0.0f);
    scene.registry.emplace<Collider2d>(floorEntity).shape =
        Aabb2d{vec2(-100.0f, 0.0f), vec2(100.0f, 10.0f)};

    const Entity bodyEntity = scene.createEntity("Body");
    Transform& bodyTransform = scene.registry.emplace<Transform>(bodyEntity);
    bodyTransform.position = vec3(0.0f, 0.0f, 0.0f);
    scene.registry.emplace<Collider2d>(bodyEntity).shape =
        Aabb2d{vec2(-10.0f, -10.0f), vec2(10.0f, 10.0f)};
    Rigidbody2d& body = scene.registry.emplace<Rigidbody2d>(bodyEntity);

    i32 enters = 0;
    i32 exits = 0;
    scene.events.on<CollisionEnter>([&](const CollisionEnter& event) {
        if ((event.a == bodyEntity && event.b == floorEntity) ||
            (event.a == floorEntity && event.b == bodyEntity)) {
            ++enters;
        }
    });
    scene.events.on<CollisionExit>([&](const CollisionExit& event) {
        if ((event.a == bodyEntity && event.b == floorEntity) ||
            (event.a == floorEntity && event.b == bodyEntity)) {
            ++exits;
        }
    });

    PhysicsSystem system;
    for (i32 step = 0; step < 120; ++step) {
        system.onFixedUpdate(scene, 1.0f / 60.0f);
        if (enters > 0) break;
    }
    REQUIRE(enters == 1);
    REQUIRE(exits == 0);

    // Koerper weit anheben: naechster Schritt muss genau einen Exit melden.
    bodyTransform.position = vec3(0.0f, -1000.0f, 0.0f);
    bodyTransform.world[3][1] = -1000.0f;
    body.motion.velocity = vec2(0.0f);
    system.onFixedUpdate(scene, 1.0f / 60.0f);

    REQUIRE(exits == 1);
}

TEST_CASE("PhysicsSystem emittiert TriggerEnter und TriggerExit", "[engine][events][physics]") {
    Scene scene;

    const Entity triggerEntity = scene.createEntity("Trigger");
    scene.registry.emplace<Transform>(triggerEntity).position = vec3(0.0f, 20.0f, 0.0f);
    Collider2d& trigger = scene.registry.emplace<Collider2d>(triggerEntity);
    trigger.shape = Aabb2d{vec2(-100.0f, 0.0f), vec2(100.0f, 10.0f)};
    trigger.isTrigger = true;

    const Entity bodyEntity = scene.createEntity("Body");
    Transform& bodyTransform = scene.registry.emplace<Transform>(bodyEntity);
    bodyTransform.position = vec3(0.0f, 0.0f, 0.0f);
    scene.registry.emplace<Collider2d>(bodyEntity).shape =
        Aabb2d{vec2(-10.0f, -10.0f), vec2(10.0f, 10.0f)};
    Rigidbody2d& body = scene.registry.emplace<Rigidbody2d>(bodyEntity);

    i32 enters = 0;
    i32 exits = 0;
    scene.events.on<TriggerEnter>([&](const TriggerEnter&) { ++enters; });
    scene.events.on<TriggerExit>([&](const TriggerExit&) { ++exits; });

    PhysicsSystem system;
    for (i32 step = 0; step < 120; ++step) {
        system.onFixedUpdate(scene, 1.0f / 60.0f);
        if (enters > 0) break;
    }
    REQUIRE(enters == 1);

    bodyTransform.position = vec3(0.0f, -1000.0f, 0.0f);
    bodyTransform.world[3][1] = -1000.0f;
    body.motion.velocity = vec2(0.0f);
    system.onFixedUpdate(scene, 1.0f / 60.0f);
    REQUIRE(exits == 1);
}
