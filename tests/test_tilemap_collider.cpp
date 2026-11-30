#include <catch_amalgamated.hpp>

#include <filesystem>
#include <fstream>
#include <string>

#include <sgl/Image.hpp>
#include <sgl/engine/TilemapCollider.hpp>

using namespace sgl;
using namespace sgl::engine;

namespace {

std::filesystem::path PrepareDirectory() {
    const std::filesystem::path directory =
        std::filesystem::temp_directory_path() / "sgl_tilemap_collider_tests";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);

    Image tiles(32, 32, ImageFormat::Rgba);
    tiles.fill(std::array<u8, 4>{200, 200, 200, 255});
    ImageIO::Save(tiles, directory / "tiles.png");
    return directory;
}

std::string MapJson() {
    return R"({
  "width": 2, "height": 2, "tilewidth": 16, "tileheight": 16,
  "tilesets": [
    {
      "firstgid": 1, "name": "tiles", "tilewidth": 16, "tileheight": 16,
      "columns": 2, "image": "tiles.png",
      "tiles": [
        {"id": 0, "properties": [{"name": "collider", "type": "bool", "value": true}]},
        {"id": 1, "properties": [{"name": "collider", "type": "bool", "value": false}]}
      ]
    }
  ],
  "layers": [
    {
      "type": "tilelayer", "name": "solid", "width": 2, "height": 2,
      "data": [1, 2, 0, 1]
    },
    {
      "type": "objectgroup", "name": "hazards",
      "objects": [
        {"name": "spikes", "x": 5, "y": 6, "width": 10, "height": 12}
      ]
    }
  ]
})";
}

}  // namespace

TEST_CASE("BuildColliders liest Tile-Properties", "[engine][tilemap]") {
    const std::filesystem::path directory = PrepareDirectory();
    const auto map = Tilemap::LoadFromMemory(MapJson(), directory / "map.tmj");
    REQUIRE(map.has_value());

    const std::vector<Aabb2d> colliders = BuildColliders(*map, "solid");
    REQUIRE(colliders.size() == 2);

    // (0,0) und (1,1) sind solide, (1,0) hat collider=false.
    REQUIRE(colliders[0].min == vec2(0.0f, 0.0f));
    REQUIRE(colliders[0].max == vec2(16.0f, 16.0f));
    REQUIRE(colliders[1].min == vec2(16.0f, 16.0f));
    REQUIRE(colliders[1].max == vec2(32.0f, 32.0f));

    std::filesystem::remove_all(directory);
}

TEST_CASE("BuildColliders uebernimmt Rechtecke aus Objekt-Layern", "[engine][tilemap]") {
    const std::filesystem::path directory = PrepareDirectory();
    const auto map = Tilemap::LoadFromMemory(MapJson(), directory / "map.tmj");
    REQUIRE(map.has_value());

    const std::vector<Aabb2d> colliders = BuildColliders(*map, "hazards");
    REQUIRE(colliders.size() == 1);
    REQUIRE(colliders[0].min == vec2(5.0f, 6.0f));
    REQUIRE(colliders[0].max == vec2(15.0f, 18.0f));

    REQUIRE(BuildColliders(*map, "missing").empty());
    std::filesystem::remove_all(directory);
}
