#include <catch_amalgamated.hpp>

#include <filesystem>
#include <fstream>
#include <string>

#include <sgl/Image.hpp>
#include <sgl/Tilemap.hpp>

using namespace sgl;

namespace {

std::filesystem::path PrepareTilemapDirectory() {
    const std::filesystem::path directory =
        std::filesystem::temp_directory_path() / "sgl_tilemap_tests";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    return directory;
}

void WriteTileset(const std::filesystem::path& path) {
    Image image(64, 32, ImageFormat::Rgba);
    image.fill(std::array<u8, 4>{80, 160, 220, 255});
    ImageIO::Save(image, path);
}

} // namespace

TEST_CASE("Tilemap parst TMJ-Daten, Layer und Objekte", "[tilemap]") {
    const std::filesystem::path directory = PrepareTilemapDirectory();
    WriteTileset(directory / "tiles.png");

    const std::string tmj = R"({
        "width": 2,
        "height": 2,
        "tilewidth": 16,
        "tileheight": 16,
        "tilesets": [{
            "firstgid": 1,
            "name": "demo",
            "tilewidth": 16,
            "tileheight": 16,
            "columns": 4,
            "image": "tiles.png",
            "tiles": [{
                "id": 0,
                "animation": [
                    { "tileid": 0, "duration": 100 },
                    { "tileid": 1, "duration": 200 }
                ]
            }]
        }],
        "layers": [{
            "type": "tilelayer",
            "name": "ground",
            "width": 2,
            "height": 2,
            "visible": true,
            "opacity": 0.5,
            "offsetx": 5,
            "offsety": 7,
            "data": [1, 2, 0, 3]
        }, {
            "type": "objectgroup",
            "name": "objects",
            "objects": [{
                "name": "spawn",
                "type": "Player",
                "x": 10,
                "y": 20,
                "width": 8,
                "height": 12
            }]
        }]
    })";

    const auto loaded = Tilemap::LoadFromMemory(tmj, directory / "map.tmj");
    REQUIRE(loaded.has_value());
    const Tilemap& map = *loaded;
    REQUIRE(map.getWidth() == 2);
    REQUIRE(map.getHeight() == 2);
    REQUIRE(map.getTileWidth() == 16);
    REQUIRE(map.getTileHeight() == 16);
    REQUIRE(map.getLayers().size() == 1);
    REQUIRE(map.getObjects().size() == 1);
    REQUIRE(map.getTilesets().size() == 1);

    const TileLayer& layer = map.getLayers()[0];
    REQUIRE(layer.name == "ground");
    REQUIRE(layer.visible);
    REQUIRE(layer.opacity == Catch::Approx(0.5f));
    REQUIRE(layer.offsetX == Catch::Approx(5.0f));
    REQUIRE(layer.offsetY == Catch::Approx(7.0f));
    REQUIRE(layer.gids.size() == 4);
    REQUIRE(layer.gids[0] == 1);
    REQUIRE(layer.gids[3] == 3);

    const Tileset& tileset = map.getTilesets()[0];
    REQUIRE(tileset.firstGid == 1);
    REQUIRE(tileset.columns == 4);
    REQUIRE(tileset.image.getWidth() == 64);
    REQUIRE(tileset.sourceRect(1, 0.0f).x == Catch::Approx(16.0f));
    REQUIRE(tileset.sourceRect(0, 0.05f).x == Catch::Approx(0.0f));
    REQUIRE(tileset.sourceRect(0, 0.15f).x == Catch::Approx(16.0f));

    const TileObject& object = map.getObjects()[0];
    REQUIRE(object.name == "spawn");
    REQUIRE(object.type == "Player");
    REQUIRE(object.position.x == Catch::Approx(10.0f));
    REQUIRE(object.position.y == Catch::Approx(20.0f));
    REQUIRE(object.size.x == Catch::Approx(8.0f));
    REQUIRE(object.size.y == Catch::Approx(12.0f));

    // Windows-Editoren/PowerShell schreiben oft einen UTF-8-BOM.
    const std::string tmjWithBom = std::string("\xEF\xBB\xBF") + tmj;
    const auto bomLoaded = Tilemap::LoadFromMemory(tmjWithBom, directory / "map_bom.tmj");
    REQUIRE(bomLoaded.has_value());
    REQUIRE(bomLoaded->getLayers().size() == 1);

    std::filesystem::remove_all(directory);
}

TEST_CASE("Tilemap parst TMX mit CSV-Daten", "[tilemap]") {
    const std::filesystem::path directory = PrepareTilemapDirectory();
    WriteTileset(directory / "tiles.png");

    const std::string tmx = R"(<?xml version="1.0" encoding="UTF-8"?>
<map width="2" height="2" tilewidth="16" tileheight="16">
  <tileset firstgid="1" name="demo" tilewidth="16" tileheight="16" columns="4">
    <image source="tiles.png" width="64" height="32"/>
    <tile id="1">
      <animation>
        <frame tileid="1" duration="250"/>
        <frame tileid="2" duration="500"/>
      </animation>
    </tile>
  </tileset>
  <layer name="ground" width="2" height="2" visible="1" opacity="0.75">
    <data encoding="csv">
      1,2,
      0,3
    </data>
  </layer>
  <objectgroup name="objects">
    <object name="spawn" type="Player" x="4" y="8" width="10" height="12"/>
  </objectgroup>
</map>)";

    const auto loaded = Tilemap::LoadFromMemory(tmx, directory / "map.tmx");
    REQUIRE(loaded.has_value());
    const Tilemap& map = *loaded;
    REQUIRE(map.getLayers().size() == 1);
    REQUIRE(map.getObjects().size() == 1);
    REQUIRE(map.getTilesets().size() == 1);
    REQUIRE(map.getLayers()[0].gids.size() == 4);
    REQUIRE(map.getLayers()[0].gids[3] == 3);
    REQUIRE(map.getObjects()[0].type == "Player");
    REQUIRE(map.getTilesets()[0].sourceRect(1, 0.3f).x == Catch::Approx(32.0f));

    std::filesystem::remove_all(directory);
}

TEST_CASE("Tilemap meldet ungueltige Karten", "[tilemap]") {
    const auto invalid = Tilemap::LoadFromMemory("{}", "invalid.tmj");
    REQUIRE_FALSE(invalid.has_value());

    const auto missing = Tilemap::LoadFromFile("does-not-exist.tmj");
    REQUIRE_FALSE(missing.has_value());
}
