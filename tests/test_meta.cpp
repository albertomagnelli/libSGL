#include <catch_amalgamated.hpp>

#include <string>

#include <sgl/scene/Scene.hpp>
#include <sgl/scene/SceneMeta.hpp>

using namespace sgl;
using namespace sgl::scene;

TEST_CASE("flecs-Meta reflektiert Transform-Member", "[meta][scene]") {
    Scene scene("Meta");

    Transform value;
    value.position = vec3(1.0f, 2.0f, 3.0f);

    ecs_meta_cursor_t cursor = ecs_meta_cursor(
        scene.world, scene.world.component<Transform>().id(), &value);

    REQUIRE(ecs_meta_push(&cursor) == 0);
    REQUIRE(std::string(ecs_meta_get_member(&cursor)) == "position");
    REQUIRE(ecs_meta_next(&cursor) == 0);
    REQUIRE(std::string(ecs_meta_get_member(&cursor)) == "rotation");
    REQUIRE(ecs_meta_next(&cursor) == 0);
    REQUIRE(std::string(ecs_meta_get_member(&cursor)) == "scale");
    REQUIRE(ecs_meta_pop(&cursor) == 0);
}

TEST_CASE("flecs-Meta serialisiert Transform als JSON", "[meta][scene][json]") {
    Scene scene("Meta");

    Transform value;
    value.position = vec3(4.0f, 5.0f, 6.0f);

    ecs_entity_t type = scene.world.component<Transform>().id();
    char* json = ecs_ptr_to_json(scene.world, type, &value);
    REQUIRE(json != nullptr);
    const std::string text(json);
    ecs_os_free(json);
    REQUIRE(text.find("position") != std::string::npos);
    REQUIRE(text.find("rotation") != std::string::npos);
    REQUIRE(text.find("scale") != std::string::npos);
}
