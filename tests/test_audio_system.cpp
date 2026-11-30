#include <catch_amalgamated.hpp>

#include <glm/geometric.hpp>

#include <sgl/engine/AudioSystem.hpp>
#include <sgl/engine/RenderComponents.hpp>

using namespace sgl;
using namespace sgl::ecs;
using namespace sgl::engine;
using sgl::scene::Scene;

TEST_CASE("AudioSource hat sinnvolle Defaults", "[engine][audio]") {
    const AudioSource source;
    REQUIRE_FALSE(source.sound.isValid());
    REQUIRE_FALSE(source.loop);
    REQUIRE_FALSE(source.playOnStart);
    REQUIRE_FALSE(source.playing);
    REQUIRE(source.volume == 1.0f);
    REQUIRE(source.spatial);
    REQUIRE(source.position == vec3(0.0f));

    const AudioListenerComponent listener;
    REQUIRE(listener.primary);
    REQUIRE(listener.listener.position == vec3(0.0f));
}

TEST_CASE("AudioSystem loest den Listener aus einer Component auf", "[engine][audio]") {
    Scene scene;
    const Entity entity = scene.createEntity("Listener");
    AudioListenerComponent& component = scene.registry.emplace<AudioListenerComponent>(entity);
    component.listener.position = vec3(1.0f, 2.0f, 3.0f);
    component.listener.forward = vec3(0.0f, 0.0f, 1.0f);

    AudioSystem system;
    system.onUpdate(scene, 0.016f);

    REQUIRE(system.getListener().position == vec3(1.0f, 2.0f, 3.0f));
    REQUIRE(system.getListener().forward == vec3(0.0f, 0.0f, 1.0f));
}

TEST_CASE("AudioSystem faellt auf die erste 3D-Kamera zurueck", "[engine][audio]") {
    Scene scene;
    const Entity entity = scene.createEntity("Camera");
    Camera& camera = scene.registry.emplace<Camera>(entity);
    camera.is3d = true;
    camera.camera3d.position = vec3(0.0f, 1.0f, 5.0f);
    camera.camera3d.target = vec3(0.0f, 1.0f, 0.0f);

    AudioSystem system;
    system.onUpdate(scene, 0.016f);

    REQUIRE(system.getListener().position == vec3(0.0f, 1.0f, 5.0f));
    REQUIRE(system.getListener().forward.z == Catch::Approx(-1.0f));
}

TEST_CASE("AudioSystem ignoriert ungueltige Sounds", "[engine][audio]") {
    Scene scene;
    const Entity entity = scene.createEntity("Source");
    AudioSource& source = scene.registry.emplace<AudioSource>(entity);
    source.playOnStart = true;
    source.spatial = true;

    AudioSystem system;
    system.onUpdate(scene, 0.016f);

    REQUIRE_FALSE(source.playing);
    REQUIRE(scene.registry.alive(entity));
}
