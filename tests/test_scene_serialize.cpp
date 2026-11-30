#include <catch_amalgamated.hpp>

#include <filesystem>
#include <memory>
#include <string>

#include <sgl/engine/AudioSystem.hpp>
#include <sgl/engine/ParticleSystem.hpp>
#include <sgl/engine/PhysicsSystem.hpp>
#include <sgl/engine/RenderComponents.hpp>
#include <sgl/engine/UiSystem.hpp>
#include <sgl/engine/SceneSerializer.hpp>

using namespace sgl;
using namespace sgl::ecs;
using namespace sgl::engine;
using sgl::scene::Scene;

namespace {

std::filesystem::path PrepareDirectory() {
    const std::filesystem::path directory =
        std::filesystem::temp_directory_path() / "sgl_scene_serialize_tests";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    return directory;
}

}  // namespace

TEST_CASE("SceneSerializer roundtrippt Engine-Komponenten", "[engine][scene_serialize]") {
    Scene scene("Level1");

    const Entity root = scene.createEntity("Player", "player");
    Transform& rootTransform = scene.registry.emplace<Transform>(root);
    rootTransform.position = vec3(1.0f, 2.0f, 3.0f);
    rootTransform.scale = vec3(2.0f);

    SpriteRenderer& sprite = scene.registry.emplace<SpriteRenderer>(root);
    sprite.texturePath = "assets/hero.png";
    sprite.tint = Color{10, 20, 30, 200};
    sprite.source = Rectangle{1.0f, 2.0f, 32.0f, 48.0f};
    sprite.sortingOrder = 4;

    MeshRenderer& mesh = scene.registry.emplace<MeshRenderer>(root);
    mesh.meshPath = "assets/hero.glb";
    mesh.materialPath = "assets/hero.mat";
    mesh.castShadow = false;

    Camera& camera = scene.registry.emplace<Camera>(root);
    camera.is3d = false;
    camera.primary = true;
    camera.camera3d.fovYDegrees = 45.0f;
    camera.camera2d.zoom = 2.0f;

    Light& light = scene.registry.emplace<Light>(root);
    light.data.type = LightType::Spot;
    light.data.position = vec3(3.0f, 4.0f, 5.0f);
    light.data.intensity = 2.5f;

    Text2d& text = scene.registry.emplace<Text2d>(root);
    text.text = "Score: 10";
    text.size = 20.0f;
    text.options.maxWidth = 120.0f;
    text.options.align = TextAlign::Center;

    const Entity physics = scene.createEntity("Physics");
    Rigidbody2d& body = scene.registry.emplace<Rigidbody2d>(physics);
    body.motion.velocity = vec2(1.0f, -2.0f);
    body.motion.gravityScale = 0.5f;
    body.grounded = true;
    body.collisions = 3;
    Collider2d& collider = scene.registry.emplace<Collider2d>(physics);
    collider.shape = Aabb2d{vec2(-1.0f, -2.0f), vec2(3.0f, 4.0f)};
    collider.isTrigger = true;

    Rigidbody3d& body3d = scene.registry.emplace<Rigidbody3d>(physics);
    body3d.motion.velocity = vec3(1.0f, 2.0f, 3.0f);
    Collider3d& collider3d = scene.registry.emplace<Collider3d>(physics);
    collider3d.shape = Aabb3d{vec3(-1.0f), vec3(2.0f)};

    const Entity audio = scene.createEntity("Audio");
    AudioSource& source = scene.registry.emplace<AudioSource>(audio);
    source.soundPath = "assets/click.wav";
    source.volume = 0.5f;
    source.spatial = false;
    AudioListenerComponent& listener = scene.registry.emplace<AudioListenerComponent>(audio);
    listener.listener.position = vec3(4.0f, 5.0f, 6.0f);
    listener.primary = false;

    const Entity particles = scene.createEntity("Particles");
    ParticleEmitter& emitter = scene.registry.emplace<ParticleEmitter>(particles);
    emitter.emissionRate = 12.0f;
    emitter.maxParticles = 7;
    emitter.shape = ParticleShape::Box;
    emitter.shapeSize = vec3(2.0f, 3.0f, 4.0f);

    const Entity ui = scene.createEntity("Ui");
    UiElement& element = scene.registry.emplace<UiElement>(ui);
    element.type = UiElementType::Button;
    element.id = "start";
    element.text = "Start";
    element.rect = Rectangle{1.0f, 2.0f, 30.0f, 40.0f};
    element.anchor = UiAnchor::Center;
    element.checked = true;
    element.value = 0.75f;

    const Entity child = scene.createEntity("Weapon", "item");
    scene.registry.emplace<Transform>(child).position = vec3(0.0f, 1.0f, 0.0f);
    scene.registry.get<Transform>(child).parent = root;
    scene.registry.get<Transform>(root).children.push_back(child);

    const auto json = SceneSerializer::toJson(scene);
    REQUIRE(json.has_value());

    Scene loaded;
    const auto result = SceneSerializer::fromJson(loaded, *json);
    REQUIRE(result.has_value());
    REQUIRE(loaded.name == "Level1");
    REQUIRE(loaded.registry.aliveCount() == 6);

    const Entity loadedRoot = loaded.findByName("Player");
    REQUIRE(loadedRoot != kNullEntity);
    REQUIRE(loaded.registry.get<Tag>(loadedRoot).value == "player");
    REQUIRE(loaded.registry.get<Transform>(loadedRoot).position == vec3(1.0f, 2.0f, 3.0f));

    const SpriteRenderer& loadedSprite = loaded.registry.get<SpriteRenderer>(loadedRoot);
    REQUIRE(loadedSprite.texturePath == "assets/hero.png");
    REQUIRE(loadedSprite.tint == Color{10, 20, 30, 200});
    REQUIRE(loadedSprite.source == Rectangle{1.0f, 2.0f, 32.0f, 48.0f});
    REQUIRE(loadedSprite.sortingOrder == 4);

    const MeshRenderer& loadedMesh = loaded.registry.get<MeshRenderer>(loadedRoot);
    REQUIRE(loadedMesh.meshPath == "assets/hero.glb");
    REQUIRE(loadedMesh.materialPath == "assets/hero.mat");
    REQUIRE_FALSE(loadedMesh.castShadow);

    const Camera& loadedCamera = loaded.registry.get<Camera>(loadedRoot);
    REQUIRE_FALSE(loadedCamera.is3d);
    REQUIRE(loadedCamera.camera3d.fovYDegrees == 45.0f);
    REQUIRE(loadedCamera.camera2d.zoom == 2.0f);

    const Light& loadedLight = loaded.registry.get<Light>(loadedRoot);
    REQUIRE(loadedLight.data.type == LightType::Spot);
    REQUIRE(loadedLight.data.position == vec3(3.0f, 4.0f, 5.0f));
    REQUIRE(loadedLight.data.intensity == 2.5f);

    const Text2d& loadedText = loaded.registry.get<Text2d>(loadedRoot);
    REQUIRE(loadedText.text == "Score: 10");
    REQUIRE(loadedText.options.maxWidth == 120.0f);
    REQUIRE(loadedText.options.align == TextAlign::Center);

    const Entity loadedPhysics = loaded.findByName("Physics");
    const Rigidbody2d& loadedBody = loaded.registry.get<Rigidbody2d>(loadedPhysics);
    REQUIRE(loadedBody.motion.velocity == vec2(1.0f, -2.0f));
    REQUIRE(loadedBody.grounded);
    REQUIRE(loadedBody.collisions == 3);
    const Collider2d& loadedCollider = loaded.registry.get<Collider2d>(loadedPhysics);
    REQUIRE(loadedCollider.shape.min == vec2(-1.0f, -2.0f));
    REQUIRE(loadedCollider.shape.max == vec2(3.0f, 4.0f));
    REQUIRE(loadedCollider.isTrigger);
    REQUIRE(loaded.registry.get<Rigidbody3d>(loadedPhysics).motion.velocity ==
            vec3(1.0f, 2.0f, 3.0f));

    const Entity loadedAudio = loaded.findByName("Audio");
    const AudioSource& loadedSource = loaded.registry.get<AudioSource>(loadedAudio);
    REQUIRE(loadedSource.soundPath == "assets/click.wav");
    REQUIRE(loadedSource.volume == 0.5f);
    REQUIRE_FALSE(loadedSource.spatial);
    const AudioListenerComponent& loadedListener =
        loaded.registry.get<AudioListenerComponent>(loadedAudio);
    REQUIRE(loadedListener.listener.position == vec3(4.0f, 5.0f, 6.0f));
    REQUIRE_FALSE(loadedListener.primary);

    const Entity loadedParticles = loaded.findByName("Particles");
    const ParticleEmitter& loadedEmitter =
        loaded.registry.get<ParticleEmitter>(loadedParticles);
    REQUIRE(loadedEmitter.emissionRate == 12.0f);
    REQUIRE(loadedEmitter.maxParticles == 7);
    REQUIRE(loadedEmitter.shape == ParticleShape::Box);
    REQUIRE(loadedEmitter.shapeSize == vec3(2.0f, 3.0f, 4.0f));

    const Entity loadedUi = loaded.findByName("Ui");
    const UiElement& loadedElement = loaded.registry.get<UiElement>(loadedUi);
    REQUIRE(loadedElement.type == UiElementType::Button);
    REQUIRE(loadedElement.id == "start");
    REQUIRE(loadedElement.anchor == UiAnchor::Center);
    REQUIRE(loadedElement.checked);
    REQUIRE(loadedElement.value == 0.75f);

    const Entity loadedChild = loaded.findByName("Weapon");
    REQUIRE(loadedChild != kNullEntity);
    REQUIRE(loaded.registry.get<Transform>(loadedChild).parent == loadedRoot);
    REQUIRE(loaded.registry.get<Transform>(loadedRoot).children.size() == 1);
}

TEST_CASE("SceneSerializer nutzt Resolver fuer Asset-Pfade", "[engine][scene_serialize]") {
    Scene scene("Level");
    const Entity entity = scene.createEntity("Mesh");
    scene.registry.emplace<MeshRenderer>(entity).meshPath = "assets/mesh.glb";
    scene.registry.emplace<SpriteRenderer>(entity).texturePath = "assets/tex.png";

    const auto json = SceneSerializer::toJson(scene);
    REQUIRE(json.has_value());

    Scene loaded;
    SceneLoadOptions options;
    options.loadMesh = [](std::string_view path) {
        REQUIRE(path == "assets/mesh.glb");
        return std::make_shared<Mesh>();
    };
    options.loadTexture = [](std::string_view path) {
        REQUIRE(path == "assets/tex.png");
        return std::make_shared<Texture2d>();
    };

    const auto result = SceneSerializer::fromJson(loaded, *json, options);
    REQUIRE(result.has_value());

    const Entity loadedEntity = loaded.findByName("Mesh");
    REQUIRE(loaded.registry.get<MeshRenderer>(loadedEntity).mesh != nullptr);
    REQUIRE(loaded.registry.get<SpriteRenderer>(loadedEntity).texture != nullptr);
}

TEST_CASE("SceneSerializer speichert und laedt Dateien", "[engine][scene_serialize]") {
    const std::filesystem::path directory = PrepareDirectory();
    const std::filesystem::path path = directory / "level.scene.json";

    Scene scene("Level");
    const Entity entity = scene.createEntity("Hero");
    scene.registry.emplace<Transform>(entity).position = vec3(7.0f, 8.0f, 9.0f);

    REQUIRE(SceneSerializer::save(scene, path).has_value());
    REQUIRE(std::filesystem::exists(path));

    Scene loaded;
    REQUIRE(SceneSerializer::load(loaded, path).has_value());
    const Entity loadedEntity = loaded.findByName("Hero");
    REQUIRE(loadedEntity != kNullEntity);
    REQUIRE(loaded.registry.get<Transform>(loadedEntity).position == vec3(7.0f, 8.0f, 9.0f));

    const auto missing = SceneSerializer::load(loaded, directory / "missing.json");
    REQUIRE_FALSE(missing.has_value());
    REQUIRE_FALSE(SceneSerializer::fromJson(loaded, "not json").has_value());

    std::filesystem::remove_all(directory);
}
