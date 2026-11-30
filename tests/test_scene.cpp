#include <catch_amalgamated.hpp>

#include <filesystem>
#include <fstream>
#include <string>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <sgl/scene/Scene.hpp>

using namespace sgl;
using namespace sgl::ecs;
using sgl::scene::Scene;

namespace {

std::filesystem::path PrepareDirectory() {
    const std::filesystem::path directory =
        std::filesystem::temp_directory_path() / "sgl_scene_tests";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    return directory;
}

}  // namespace

TEST_CASE("Scene erzeugt, findet und zerstoert Entities", "[scene]") {
    Scene scene("Level1");
    const Entity player = scene.createEntity("Player", "player");
    const Entity enemy = scene.createEntity("Enemy", "enemy");

    REQUIRE(scene.registry.aliveCount() == 2);
    REQUIRE(scene.findByName("Player") == player);
    REQUIRE(scene.findByName("Missing") == kNullEntity);

    const std::vector<Entity> enemies = scene.findByTag("enemy");
    REQUIRE(enemies.size() == 1);
    REQUIRE(enemies[0] == enemy);

    scene.destroyEntity(player);
    REQUIRE_FALSE(scene.registry.alive(player));
    REQUIRE(scene.registry.aliveCount() == 1);
}

TEST_CASE("Scene zerstoert Kinder mit dem Elternknoten", "[scene]") {
    Scene scene("Level1");
    const Entity parent = scene.createEntity("Parent");
    const Entity child = scene.createEntity("Child");

    scene.registry.emplace<Transform>(parent);
    scene.registry.emplace<Transform>(child);
    scene.registry.get<Transform>(child).parent = parent;
    scene.registry.get<Transform>(parent).children.push_back(child);

    scene.destroyEntity(parent);

    REQUIRE_FALSE(scene.registry.alive(parent));
    REQUIRE_FALSE(scene.registry.alive(child));
    REQUIRE(scene.registry.aliveCount() == 0);
}

TEST_CASE("Scene dupliziert Entities samt Kindern", "[scene]") {
    Scene scene("Level1");
    const Entity parent = scene.createEntity("Parent", "group");
    const Entity child = scene.createEntity("Child", "item");

    scene.registry.emplace<Transform>(parent);
    scene.registry.emplace<Transform>(child);
    scene.registry.get<Transform>(parent).position = vec3(1.0f, 2.0f, 3.0f);
    scene.registry.get<Transform>(child).position = vec3(0.0f, 1.0f, 0.0f);
    scene.registry.get<Transform>(child).parent = parent;
    scene.registry.get<Transform>(parent).children.push_back(child);

    const Entity copy = scene.duplicate(parent);
    REQUIRE(copy != kNullEntity);
    REQUIRE(copy != parent);
    REQUIRE(scene.registry.alive(copy));
    REQUIRE(scene.registry.aliveCount() == 4);

    REQUIRE(scene.registry.get<Name>(copy).value == "Parent");
    REQUIRE(scene.registry.get<Tag>(copy).value == "group");
    REQUIRE(scene.registry.get<Transform>(copy).position == vec3(1.0f, 2.0f, 3.0f));

    const Transform& copiedTransform = scene.registry.get<Transform>(copy);
    REQUIRE(copiedTransform.children.size() == 1);
    const Entity copiedChild = copiedTransform.children[0];
    REQUIRE(copiedChild != child);
    REQUIRE(scene.registry.get<Transform>(copiedChild).parent == copy);
    REQUIRE(scene.registry.get<Transform>(copiedChild).position == vec3(0.0f, 1.0f, 0.0f));

    // Original bleibt unveraendert.
    REQUIRE(scene.registry.get<Transform>(child).parent == parent);
    REQUIRE(scene.registry.get<Transform>(parent).children.size() == 1);
}

TEST_CASE("Scene JSON-Roundtrip erhaelt Hierarchie und Transforms", "[scene]") {
    const std::filesystem::path directory = PrepareDirectory();
    const std::filesystem::path path = directory / "level.json";

    Scene scene("Level1");
    const Entity parent = scene.createEntity("Player", "player");
    const Entity child = scene.createEntity("Weapon", "item");

    scene.registry.emplace<Transform>(parent);
    scene.registry.emplace<Transform>(child);

    Transform& parentTransform = scene.registry.get<Transform>(parent);
    parentTransform.position = vec3(1.0f, 2.0f, 3.0f);
    parentTransform.scale = vec3(2.0f);

    Transform& childTransform = scene.registry.get<Transform>(child);
    childTransform.position = vec3(0.0f, 0.5f, -1.0f);
    childTransform.rotation =
        glm::angleAxis(glm::radians(90.0f), vec3(0.0f, 1.0f, 0.0f));
    childTransform.scale = vec3(0.5f);
    childTransform.parent = parent;
    parentTransform.children.push_back(child);

    TransformSystem::update(scene.registry);

    const auto saved = scene.saveToJson(path);
    REQUIRE(saved.has_value());
    REQUIRE(std::filesystem::exists(path));

    Scene loaded;
    const auto result = loaded.loadFromJson(path);
    REQUIRE(result.has_value());
    REQUIRE(loaded.name == "Level1");
    REQUIRE(loaded.registry.aliveCount() == 2);

    const Entity loadedParent = loaded.findByName("Player");
    const Entity loadedChild = loaded.findByName("Weapon");
    REQUIRE(loadedParent != kNullEntity);
    REQUIRE(loadedChild != kNullEntity);
    REQUIRE(loaded.registry.get<Tag>(loadedParent).value == "player");

    const Transform& loadedParentTransform = loaded.registry.get<Transform>(loadedParent);
    const Transform& loadedChildTransform = loaded.registry.get<Transform>(loadedChild);
    REQUIRE(loadedParentTransform.position == vec3(1.0f, 2.0f, 3.0f));
    REQUIRE(loadedParentTransform.scale == vec3(2.0f));
    REQUIRE(loadedChildTransform.position == vec3(0.0f, 0.5f, -1.0f));
    REQUIRE(loadedChildTransform.scale == vec3(0.5f));
    REQUIRE(loadedChildTransform.parent == loadedParent);
    REQUIRE(loadedParentTransform.children.size() == 1);
    REQUIRE(loadedParentTransform.children[0] == loadedChild);

    const vec3 rotated = loadedChildTransform.rotation * vec3(0.0f, 0.0f, 1.0f);
    REQUIRE(rotated.x == Catch::Approx(1.0f).margin(1e-5));
    REQUIRE(rotated.z == Catch::Approx(0.0f).margin(1e-5));

    std::filesystem::remove_all(directory);
}

TEST_CASE("Scene meldet fehlende und ungueltige Dateien", "[scene]") {
    const std::filesystem::path directory = PrepareDirectory();

    Scene scene;
    const auto missing = scene.loadFromJson(directory / "missing.json");
    REQUIRE_FALSE(missing.has_value());
    REQUIRE_FALSE(missing.error().empty());

    const std::filesystem::path invalidPath = directory / "invalid.json";
    {
        std::ofstream invalid(invalidPath);
        invalid << "{ this is not json";
    }

    const auto invalid = scene.loadFromJson(invalidPath);
    REQUIRE_FALSE(invalid.has_value());
    REQUIRE_FALSE(invalid.error().empty());

    std::filesystem::remove_all(directory);
}

TEST_CASE("Scene EntityBuilder verkettet Komponenten", "[scene][builder]") {
    Scene scene("Level");
    const Entity entity = scene.entity("Player", "player")
                              .add<Transform>(Transform{.position = vec3(1.0f, 2.0f, 3.0f)})
                              .add<Name>(Name{"Player"})
                              .get();

    REQUIRE(scene.registry.alive(entity));
    REQUIRE(scene.registry.get<Transform>(entity).position == vec3(1.0f, 2.0f, 3.0f));
    REQUIRE(scene.registry.get<Name>(entity).value == "Player");
    REQUIRE(scene.registry.get<Tag>(entity).value == "player");

    // Implizite Konvertierung nach Entity.
    const Entity converted = scene.entity("Other");
    REQUIRE(scene.registry.alive(converted));
}

TEST_CASE("Scene emittiert SceneLoaded nach dem JSON-Laden", "[scene][events]") {
    const std::filesystem::path directory = PrepareDirectory();
    const std::filesystem::path path = directory / "events.json";

    Scene source("Level");
    source.createEntity("Player");
    REQUIRE(source.saveToJson(path).has_value());

    Scene loaded;
    i32 loadedEvents = 0;
    loaded.events.on<SceneLoaded>([&](const SceneLoaded& event) {
        REQUIRE(event.scene == &loaded);
        ++loadedEvents;
    });

    REQUIRE(loaded.loadFromJson(path).has_value());
    REQUIRE(loadedEvents == 1);

    std::filesystem::remove_all(directory);
}
