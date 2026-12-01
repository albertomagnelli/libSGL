#include <catch_amalgamated.hpp>

#include <filesystem>
#include <fstream>
#include <string>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <sgl/scene/Scene.hpp>

using namespace sgl;
using namespace sgl::scene;
using sgl::scene::Scene;

namespace {

std::filesystem::path PrepareDirectory() {
    const std::filesystem::path directory =
        std::filesystem::temp_directory_path() / "sgl_scene_tests";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    return directory;
}

std::vector<Entity> ChildrenOf(const Scene& scene, const Entity parent) {
    std::vector<Entity> result;
    parent.children([&](const flecs::entity child) { result.push_back(child); });
    (void)scene;
    return result;
}

}  // namespace

TEST_CASE("Scene erzeugt, findet und zerstoert Entities", "[scene]") {
    Scene scene("Level1");
    Entity player = scene.createEntity("Player", "player");
    Entity enemy = scene.createEntity("Enemy", "enemy");

    REQUIRE(scene.aliveCount() == 2);
    REQUIRE(scene.findByName("Player") == player);
    REQUIRE(scene.findByName("Missing") == kNullEntity);

    const std::vector<Entity> enemies = scene.findByTag("enemy");
    REQUIRE(enemies.size() == 1);
    REQUIRE(enemies[0] == enemy);

    scene.destroyEntity(player);
    REQUIRE_FALSE(player.is_alive());
    REQUIRE(scene.aliveCount() == 1);
}

TEST_CASE("Scene zerstoert Kinder mit dem Elternknoten", "[scene]") {
    Scene scene("Level1");
    Entity parent = scene.createEntity("Parent");
    Entity child = scene.createEntity("Child");

    parent.ensure<Transform>();
    child.ensure<Transform>();
    child.child_of(parent);

    scene.destroyEntity(parent);

    REQUIRE_FALSE(parent.is_alive());
    REQUIRE_FALSE(child.is_alive());
    REQUIRE(scene.aliveCount() == 0);
}

TEST_CASE("Scene dupliziert Entities samt Kindern", "[scene]") {
    Scene scene("Level1");
    Entity parent = scene.createEntity("Parent", "group");
    Entity child = scene.createEntity("Child", "item");

    parent.ensure<Transform>();
    child.ensure<Transform>();
    parent.get_mut<Transform>().position = vec3(1.0f, 2.0f, 3.0f);
    child.get_mut<Transform>().position = vec3(0.0f, 1.0f, 0.0f);
    child.child_of(parent);

    Entity copy = scene.duplicate(parent);
    REQUIRE(copy != kNullEntity);
    REQUIRE(copy != parent);
    REQUIRE(copy.is_alive());
    REQUIRE(scene.aliveCount() == 4);

    REQUIRE(std::string(copy.name().c_str()) == "Parent");
    REQUIRE(copy.get<Tag>().value == "group");
    REQUIRE(copy.get<Transform>().position == vec3(1.0f, 2.0f, 3.0f));

    const std::vector<Entity> copiedChildren = ChildrenOf(scene, copy);
    REQUIRE(copiedChildren.size() == 1);
    Entity copiedChild = copiedChildren[0];
    REQUIRE(copiedChild != child);
    REQUIRE(copiedChild.parent() == copy);
    REQUIRE(copiedChild.get<Transform>().position == vec3(0.0f, 1.0f, 0.0f));

    // Original bleibt unveraendert.
    REQUIRE(child.parent() == parent);
    REQUIRE(ChildrenOf(scene, parent).size() == 1);
}

TEST_CASE("Scene JSON-Roundtrip erhaelt Hierarchie und Transforms", "[scene]") {
    const std::filesystem::path directory = PrepareDirectory();
    const std::filesystem::path path = directory / "level.json";

    Scene scene("Level1");
    Entity parent = scene.createEntity("Player", "player");
    Entity child = scene.createEntity("Weapon", "item");

    parent.ensure<Transform>();
    child.ensure<Transform>();

    Transform& parentTransform = parent.get_mut<Transform>();
    parentTransform.position = vec3(1.0f, 2.0f, 3.0f);
    parentTransform.scale = vec3(2.0f);

    Transform& childTransform = child.get_mut<Transform>();
    childTransform.position = vec3(0.0f, 0.5f, -1.0f);
    childTransform.rotation =
        glm::angleAxis(glm::radians(90.0f), vec3(0.0f, 1.0f, 0.0f));
    childTransform.scale = vec3(0.5f);
    child.child_of(parent);

    scene.updateTransforms();

    const auto saved = scene.saveToJson(path);
    REQUIRE(saved.has_value());
    REQUIRE(std::filesystem::exists(path));

    Scene loaded;
    const auto result = loaded.loadFromJson(path);
    REQUIRE(result.has_value());
    REQUIRE(loaded.name == "Level1");
    REQUIRE(loaded.aliveCount() == 2);

    Entity loadedParent = loaded.findByName("Player");
    Entity loadedChild = loaded.findByName("Weapon");
    REQUIRE(loadedParent != kNullEntity);
    REQUIRE(loadedChild != kNullEntity);
    REQUIRE(loadedParent.get<Tag>().value == "player");

    const Transform& loadedParentTransform = loadedParent.get<Transform>();
    const Transform& loadedChildTransform = loadedChild.get<Transform>();
    REQUIRE(loadedParentTransform.position == vec3(1.0f, 2.0f, 3.0f));
    REQUIRE(loadedParentTransform.scale == vec3(2.0f));
    REQUIRE(loadedChildTransform.position == vec3(0.0f, 0.5f, -1.0f));
    REQUIRE(loadedChildTransform.scale == vec3(0.5f));
    REQUIRE(loadedChild.parent() == loadedParent);
    REQUIRE(ChildrenOf(loaded, loadedParent).size() == 1);
    REQUIRE(ChildrenOf(loaded, loadedParent)[0] == loadedChild);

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

TEST_CASE("Scene bietet flecs-Entity-Ketten", "[scene][flecs]") {
    Scene scene("Level");
    const Entity entity = scene.world.entity("Player")
                              .set<Transform>(Transform{.position = vec3(1.0f, 2.0f, 3.0f)})
                              .set<Tag>(Tag{"player"});

    REQUIRE(entity.is_alive());
    REQUIRE(entity.get<Transform>().position == vec3(1.0f, 2.0f, 3.0f));
    REQUIRE(std::string(entity.name().c_str()) == "Player");
    REQUIRE(entity.get<Tag>().value == "player");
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
