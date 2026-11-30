#include <catch_amalgamated.hpp>

#include <cmath>

#include <sgl/Camera2d.hpp>
#include <sgl/Camera3dController.hpp>
#include <sgl/Types.hpp>

using namespace sgl;

TEST_CASE("Camera2d mappt Welt- und Bildkoordinaten", "[camera2d]") {
    const vec2 viewport(800.0f, 600.0f);
    const vec2 center(400.0f, 300.0f);

    Camera2d camera;
    camera.position = center;

    SECTION("ohne Rotation und Zoom ist die Matrix die Identität") {
        const mat3 matrix = camera.viewMatrix(viewport);
        REQUIRE(matrix[0].x == Catch::Approx(1.0f));
        REQUIRE(matrix[1].y == Catch::Approx(1.0f));
        REQUIRE(matrix[2].x == Catch::Approx(0.0f));
        REQUIRE(matrix[2].y == Catch::Approx(0.0f));

        const vec2 world = camera.screenToWorld(center, viewport);
        REQUIRE(world.x == Catch::Approx(camera.position.x).margin(0.001f));
        REQUIRE(world.y == Catch::Approx(camera.position.y).margin(0.001f));

        const vec2 screen = camera.worldToScreen(camera.position, viewport);
        REQUIRE(screen.x == Catch::Approx(center.x).margin(0.001f));
        REQUIRE(screen.y == Catch::Approx(center.y).margin(0.001f));
    }

    SECTION("Zoom skaliert die Distanz zum Bildzentrum") {
        camera.zoom = 2.0f;
        const vec2 screen = camera.worldToScreen(vec2(500.0f, 300.0f), viewport);
        REQUIRE(screen.x == Catch::Approx(600.0f).margin(0.001f));
        REQUIRE(screen.y == Catch::Approx(300.0f).margin(0.001f));

        const vec2 world = camera.screenToWorld(vec2(600.0f, 300.0f), viewport);
        REQUIRE(world.x == Catch::Approx(500.0f).margin(0.001f));
    }

    SECTION("Rotation nutzt die Render2d-Konvention (y nach unten)") {
        camera.rotationDegrees = 90.0f;
        const vec2 screen = camera.worldToScreen(vec2(500.0f, 300.0f), viewport);
        // (100,0) relativ zur Kamero wird zu (0,-100) auf dem Bildschirm.
        REQUIRE(screen.x == Catch::Approx(400.0f).margin(0.001f));
        REQUIRE(screen.y == Catch::Approx(200.0f).margin(0.001f));

        const vec2 world = camera.screenToWorld(vec2(400.0f, 200.0f), viewport);
        REQUIRE(world.x == Catch::Approx(500.0f).margin(0.001f));
        REQUIRE(world.y == Catch::Approx(300.0f).margin(0.001f));
    }
}

TEST_CASE("Camera2dController folgt weich und shaken deterministisch", "[camera2d]") {
    Camera2dController controller;
    controller.camera.position = vec2(100.0f, 0.0f);
    controller.follow(vec2(0.0f, 0.0f), 1.0f);

    controller.update(0.5f);
    REQUIRE(controller.camera.position.x == Catch::Approx(100.0f * std::exp(-0.5f)).margin(0.01f));

    controller.addShake(0.4f, 8.0f);
    controller.update(0.1f);
    const vec2 offset = controller.shakeOffset;
    REQUIRE(std::abs(offset.x) > 0.0f);
    REQUIRE(std::abs(offset.y) > 0.0f);

    controller.update(1.0f);
    REQUIRE(controller.shakeOffset.x == Catch::Approx(0.0f).margin(0.0001f));
    REQUIRE(controller.shakeOffset.y == Catch::Approx(0.0f).margin(0.0001f));
    REQUIRE(controller.shakeIntensity == Catch::Approx(0.0f).margin(0.0001f));
}

TEST_CASE("Camera3dController Orbit ändert Position und Distanz", "[camera3d]") {
    Camera3dController controller;
    controller.orbitSpeed = 1.0f;
    controller.distance = 8.0f;
    controller.applyOrbit();

    const vec3 start = controller.camera.position;
    REQUIRE(glm::length(start - controller.target) == Catch::Approx(8.0f).margin(0.001f));

    controller.adjustDistance(2.0f);
    REQUIRE(controller.camera.position.x == Catch::Approx(start.x * 2.0f).margin(0.01f));
    REQUIRE(controller.camera.position.z == Catch::Approx(start.z * 2.0f).margin(0.01f));

    controller.adjustDistance(0.0001f);
    REQUIRE(controller.distance == Catch::Approx(controller.minDistance).margin(0.001f));

    controller.orbit(vec2(45.0f, 0.0f));
    REQUIRE(controller.yawDegrees == Catch::Approx(83.0f).margin(0.01f));
}

TEST_CASE("Camera3dController Pitch bleibt im Bereich", "[camera3d]") {
    Camera3dController controller;
    controller.maxPitchDegrees = 45.0f;

    controller.orbit(vec2(0.0f, 1000.0f));
    REQUIRE(controller.pitchDegrees == Catch::Approx(45.0f).margin(0.01f));

    controller.orbit(vec2(0.0f, -1000.0f));
    REQUIRE(controller.pitchDegrees == Catch::Approx(-45.0f).margin(0.01f));
}
