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
using namespace sgl::scene;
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
    Transform& rootTransform = root.ensure<Transform>();
    rootTransform.position = vec3(1.0f, 2.0f, 3.0f);
    rootTransform.scale = vec3(2.0f);

    SpriteRenderer& sprite = root.ensure<SpriteRenderer>();
    sprite.texturePath = "assets/hero.png";
    sprite.tint = Color{10, 20, 30, 200};
    sprite.source = Rectangle{1.0f, 2.0f, 32.0f, 48.0f};
    sprite.sortingOrder = 4;

    MeshRenderer& mesh = root.ensure<MeshRenderer>();
    mesh.meshPath = "assets/hero.glb";
    mesh.materialPath = "assets/hero.mat";
    mesh.castShadow = false;

    Camera& camera = root.ensure<Camera>();
    camera.is3d = false;
    camera.primary = true;
    camera.camera3d.fovYDegrees = 45.0f;
    camera.camera2d.zoom = 2.0f;

    Light& light = root.ensure<Light>();
    light.data.type = LightType::Spot;
    light.data.position = vec3(3.0f, 4.0f, 5.0f);
    light.data.intensity = 2.5f;

    Text2d& text = root.ensure<Text2d>();
    text.text = "Score: 10";
    text.size = 20.0f;
    text.options.maxWidth = 120.0f;
    text.options.align = TextAlign::Center;

    const Entity physics = scene.createEntity("Physics");
    Rigidbody2d& body = physics.ensure<Rigidbody2d>();
    body.motion.velocity = vec2(1.0f, -2.0f);
    body.motion.gravityScale = 0.5f;
    body.grounded = true;
    body.collisions = 3;
    Collider2d& collider = physics.ensure<Collider2d>();
    collider.shape = Aabb2d{vec2(-1.0f, -2.0f), vec2(3.0f, 4.0f)};
    collider.isTrigger = true;

    Rigidbody3d& body3d = physics.ensure<Rigidbody3d>();
    body3d.motion.velocity = vec3(1.0f, 2.0f, 3.0f);
    Collider3d& collider3d = physics.ensure<Collider3d>();
    collider3d.shape = Aabb3d{vec3(-1.0f), vec3(2.0f)};

    const Entity audio = scene.createEntity("Audio");
    AudioSource& source = audio.ensure<AudioSource>();
    source.soundPath = "assets/click.wav";
    source.volume = 0.5f;
    source.spatial = false;
    AudioListenerComponent& listener = audio.ensure<AudioListenerComponent>();
    listener.listener.position = vec3(4.0f, 5.0f, 6.0f);
    listener.primary = false;

    const Entity particles = scene.createEntity("Particles");
    ParticleEmitter& emitter = particles.ensure<ParticleEmitter>();
    emitter.emissionRate = 12.0f;
    emitter.maxParticles = 7;
    emitter.shape = ParticleShape::Box;
    emitter.shapeSize = vec3(2.0f, 3.0f, 4.0f);

    const Entity ui = scene.createEntity("Ui");
    UiElement& element = ui.ensure<UiElement>();
    element.type = UiElementType::Button;
    element.id = "start";
    element.text = "Start";
    element.rect = Rectangle{1.0f, 2.0f, 30.0f, 40.0f};
    element.anchor = UiAnchor::Center;
    element.checked = true;
    element.value = 0.75f;

    const Entity child = scene.createEntity("Weapon", "item");
    child.ensure<Transform>().position = vec3(0.0f, 1.0f, 0.0f);
    child.child_of(root);


    const auto json = SceneSerializer::toJson(scene);
    REQUIRE(json.has_value());

    Scene loaded;
    const auto result = SceneSerializer::fromJson(loaded, *json);
    REQUIRE(result.has_value());
    REQUIRE(loaded.name == "Level1");
    REQUIRE(loaded.aliveCount() == 6);

    const Entity loadedRoot = loaded.findByName("Player");
    REQUIRE(loadedRoot != kNullEntity);
    REQUIRE(loadedRoot.get<Tag>().value == "player");
    REQUIRE(loadedRoot.get<Transform>().position == vec3(1.0f, 2.0f, 3.0f));

    const SpriteRenderer& loadedSprite = loadedRoot.get<SpriteRenderer>();
    REQUIRE(loadedSprite.texturePath == "assets/hero.png");
    REQUIRE(loadedSprite.tint == Color{10, 20, 30, 200});
    REQUIRE(loadedSprite.source == Rectangle{1.0f, 2.0f, 32.0f, 48.0f});
    REQUIRE(loadedSprite.sortingOrder == 4);

    const MeshRenderer& loadedMesh = loadedRoot.get<MeshRenderer>();
    REQUIRE(loadedMesh.meshPath == "assets/hero.glb");
    REQUIRE(loadedMesh.materialPath == "assets/hero.mat");
    REQUIRE_FALSE(loadedMesh.castShadow);

    const Camera& loadedCamera = loadedRoot.get<Camera>();
    REQUIRE_FALSE(loadedCamera.is3d);
    REQUIRE(loadedCamera.camera3d.fovYDegrees == 45.0f);
    REQUIRE(loadedCamera.camera2d.zoom == 2.0f);

    const Light& loadedLight = loadedRoot.get<Light>();
    REQUIRE(loadedLight.data.type == LightType::Spot);
    REQUIRE(loadedLight.data.position == vec3(3.0f, 4.0f, 5.0f));
    REQUIRE(loadedLight.data.intensity == 2.5f);

    const Text2d& loadedText = loadedRoot.get<Text2d>();
    REQUIRE(loadedText.text == "Score: 10");
    REQUIRE(loadedText.options.maxWidth == 120.0f);
    REQUIRE(loadedText.options.align == TextAlign::Center);

    const Entity loadedPhysics = loaded.findByName("Physics");
    const Rigidbody2d& loadedBody = loadedPhysics.get<Rigidbody2d>();
    REQUIRE(loadedBody.motion.velocity == vec2(1.0f, -2.0f));
    REQUIRE(loadedBody.grounded);
    REQUIRE(loadedBody.collisions == 3);
    const Collider2d& loadedCollider = loadedPhysics.get<Collider2d>();
    REQUIRE(loadedCollider.shape.min == vec2(-1.0f, -2.0f));
    REQUIRE(loadedCollider.shape.max == vec2(3.0f, 4.0f));
    REQUIRE(loadedCollider.isTrigger);
    REQUIRE(loadedPhysics.get<Rigidbody3d>().motion.velocity ==
            vec3(1.0f, 2.0f, 3.0f));

    const Entity loadedAudio = loaded.findByName("Audio");
    const AudioSource& loadedSource = loadedAudio.get<AudioSource>();
    REQUIRE(loadedSource.soundPath == "assets/click.wav");
    REQUIRE(loadedSource.volume == 0.5f);
    REQUIRE_FALSE(loadedSource.spatial);
    const AudioListenerComponent& loadedListener =
        loadedAudio.get<AudioListenerComponent>();
    REQUIRE(loadedListener.listener.position == vec3(4.0f, 5.0f, 6.0f));
    REQUIRE_FALSE(loadedListener.primary);

    const Entity loadedParticles = loaded.findByName("Particles");
    const ParticleEmitter& loadedEmitter =
        loadedParticles.get<ParticleEmitter>();
    REQUIRE(loadedEmitter.emissionRate == 12.0f);
    REQUIRE(loadedEmitter.maxParticles == 7);
    REQUIRE(loadedEmitter.shape == ParticleShape::Box);
    REQUIRE(loadedEmitter.shapeSize == vec3(2.0f, 3.0f, 4.0f));

    const Entity loadedUi = loaded.findByName("Ui");
    const UiElement& loadedElement = loadedUi.get<UiElement>();
    REQUIRE(loadedElement.type == UiElementType::Button);
    REQUIRE(loadedElement.id == "start");
    REQUIRE(loadedElement.anchor == UiAnchor::Center);
    REQUIRE(loadedElement.checked);
    REQUIRE(loadedElement.value == 0.75f);

    const Entity loadedChild = loaded.findByName("Weapon");
    REQUIRE(loadedChild != kNullEntity);
    REQUIRE(loadedChild.parent() == loadedRoot);
    i32 loadedChildren = 0;
    loadedRoot.children([&](flecs::entity) { ++loadedChildren; });
    REQUIRE(loadedChildren == 1);
}

TEST_CASE("SceneSerializer nutzt Resolver fuer Asset-Pfade", "[engine][scene_serialize]") {
    Scene scene("Level");
    const Entity entity = scene.createEntity("Mesh");
    entity.ensure<MeshRenderer>().meshPath = "assets/mesh.glb";
    entity.ensure<SpriteRenderer>().texturePath = "assets/tex.png";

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
    REQUIRE(loadedEntity.get<MeshRenderer>().mesh != nullptr);
    REQUIRE(loadedEntity.get<SpriteRenderer>().texture != nullptr);
}

TEST_CASE("SceneSerializer speichert und laedt Dateien", "[engine][scene_serialize]") {
    const std::filesystem::path directory = PrepareDirectory();
    const std::filesystem::path path = directory / "level.scene.json";

    Scene scene("Level");
    const Entity entity = scene.createEntity("Hero");
    entity.ensure<Transform>().position = vec3(7.0f, 8.0f, 9.0f);

    REQUIRE(SceneSerializer::save(scene, path).has_value());
    REQUIRE(std::filesystem::exists(path));

    Scene loaded;
    REQUIRE(SceneSerializer::load(loaded, path).has_value());
    const Entity loadedEntity = loaded.findByName("Hero");
    REQUIRE(loadedEntity != kNullEntity);
    REQUIRE(loadedEntity.get<Transform>().position == vec3(7.0f, 8.0f, 9.0f));

    const auto missing = SceneSerializer::load(loaded, directory / "missing.json");
    REQUIRE_FALSE(missing.has_value());
    REQUIRE_FALSE(SceneSerializer::fromJson(loaded, "not json").has_value());

    std::filesystem::remove_all(directory);
}
