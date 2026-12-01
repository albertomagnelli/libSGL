#include <catch_amalgamated.hpp>

#include <memory>

#include <sgl/engine/RenderSystem.hpp>

using namespace sgl;
using namespace sgl::scene;
using namespace sgl::engine;
using sgl::scene::Scene;

TEST_CASE("RenderSystem sammelt Meshes, Kamera und Lichter", "[engine][rendersystem]") {
    Scene scene("Test");

    const Entity cameraEntity = scene.createEntity("Camera3d");
    Camera& camera = cameraEntity.ensure<Camera>();
    camera.is3d = true;
    camera.primary = true;
    camera.camera3d.position = vec3(1.0f, 2.0f, 3.0f);
    camera.camera3d.target = vec3(0.0f, 0.0f, 0.0f);

    const Entity camera2dEntity = scene.createEntity("Camera2d");
    Camera& camera2d = camera2dEntity.ensure<Camera>();
    camera2d.is3d = false;
    camera2d.primary = true;

    const Entity sunEntity = scene.createEntity("Sun");
    Light& sun = sunEntity.ensure<Light>();
    sun.data.type = LightType::Directional;
    sun.data.direction = vec3(-0.5f, -1.0f, -0.25f);
    sun.data.color = vec3(1.0f, 0.9f, 0.8f);
    sun.data.intensity = 2.0f;

    const Entity pointEntity = scene.createEntity("Point");
    Light& point = pointEntity.ensure<Light>();
    point.data.type = LightType::Point;
    point.data.position = vec3(4.0f, 5.0f, 6.0f);

    const Entity meshEntity = scene.createEntity("Cube");
    const auto mesh = std::make_shared<Mesh>();
    MeshRenderer& renderer = meshEntity.ensure<MeshRenderer>();
    renderer.mesh = mesh;
    meshEntity.ensure<Transform>().position = vec3(0.0f, 1.0f, 0.0f);

    const Entity hiddenEntity = scene.createEntity("Hidden");
    MeshRenderer& hidden = hiddenEntity.ensure<MeshRenderer>();
    hidden.mesh = mesh;
    hidden.visible = false;
    hiddenEntity.ensure<Transform>().position = vec3(9.0f, 9.0f, 9.0f);

    RenderSystem system;
    FrameGraph graph;
    graph.beginFrame(Render3dSettings{});
    system.onRender(scene, graph);

    REQUIRE(system.getBatch3d().getInstanceCount() == 1);
    REQUIRE(graph.batchCount3d() == 1);
    REQUIRE(graph.batchCount2d() == 0);

    const Render3dSettings& settings = graph.getSettings();
    REQUIRE(settings.camera.position == vec3(1.0f, 2.0f, 3.0f));
    REQUIRE(settings.shadowLight.direction == vec3(-0.5f, -1.0f, -0.25f));
    REQUIRE(settings.shadowLight.intensity == 2.0f);
    REQUIRE(settings.lightCount == 1);
    REQUIRE(settings.lights[0].position == vec3(4.0f, 5.0f, 6.0f));
}

TEST_CASE("RenderSystem nutzt die erste Kamera als Fallback", "[engine][rendersystem]") {
    Scene scene("Test");

    const Entity cameraEntity = scene.createEntity("Camera");
    Camera& camera = cameraEntity.ensure<Camera>();
    camera.is3d = true;
    camera.primary = false;
    camera.camera3d.position = vec3(0.0f, 0.0f, 7.0f);

    RenderSystem system;
    FrameGraph graph;
    graph.beginFrame(Render3dSettings{});
    system.onRender(scene, graph);

    REQUIRE(graph.getSettings().camera.position == vec3(0.0f, 0.0f, 7.0f));
    REQUIRE(graph.batchCount3d() == 0);
    REQUIRE(graph.batchCount2d() == 0);
}

TEST_CASE("2D-Kamera nutzt standardmaessig PixelSpace", "[engine][rendersystem][2d]") {
    Scene scene;
    const Entity cameraEntity = scene.createEntity("Camera2d");
    Camera& camera = cameraEntity.ensure<Camera>();
    camera.is3d = false;
    camera.primary = true;

    RenderSystem system;
    FrameGraph graph;
    graph.setViewport(vec2(320.0f, 200.0f));
    graph.beginFrame(Render3dSettings{});
    system.onRender(scene, graph);

    REQUIRE(camera.pixelSpace);
    REQUIRE(system.getView2d() == mat3(1.0f));
}
