#include <catch_amalgamated.hpp>

#include <vector>

#include <sgl/StaticBatch2d.hpp>
#include <sgl/Texture.hpp>
#include <sgl/Window.hpp>

using namespace sgl;

TEST_CASE("StaticBatch2d baut 2D-Geometrie nur bei Aenderung neu auf",
          "[render2d][staticbatch]") {
    StaticBatch2d batch;

    batch.addRectangle(10.0f, 20.0f, 100.0f, 50.0f, RED);
    batch.addCircle({200.0f, 100.0f}, 30.0f, BLUE);
    batch.addLine({0.0f, 0.0f}, {50.0f, 50.0f}, GREEN, 2.0f);

    CHECK(batch.isDirty());
    batch.build();
    CHECK_FALSE(batch.isDirty());

    const std::size_t commands = batch.commandCount();
    const std::size_t vertices = batch.vertexCount();
    const std::size_t indices  = batch.indexCount();

    CHECK(commands == 3u);
    CHECK(vertices > 0u);
    CHECK(indices > 0u);

    batch.build();
    CHECK(batch.commandCount() == commands);
    CHECK(batch.vertexCount() == vertices);
    CHECK(batch.indexCount() == indices);

    batch.addRectangle({300.0f, 50.0f, 20.0f, 20.0f}, WHITE);
    CHECK(batch.isDirty());
    batch.build();
    CHECK_FALSE(batch.isDirty());
    CHECK(batch.commandCount() == commands + 1u);
    CHECK(batch.vertexCount() > vertices);
}

TEST_CASE("AppendBatch2d haelt vorhandene 2D-Kommandos erhalten",
          "[render2d][appendbatch]") {
    Batch2d batch;

    BeginBatch2d(&batch);
    DrawRectangle(0.0f, 0.0f, 10.0f, 10.0f, RED);
    EndBatch2d();

    const std::size_t firstCommands = batch.getCommandCount();
    const std::size_t firstVertices  = batch.getVertexCount();
    REQUIRE(firstCommands == 1u);
    REQUIRE(firstVertices > 0u);

    AppendBatch2d(&batch);
    DrawCircle({20.0f, 20.0f}, 5.0f, BLUE);
    EndBatch2d();

    CHECK(batch.getCommandCount() == firstCommands + 1u);
    CHECK(batch.getVertexCount() > firstVertices);
}

TEST_CASE("StaticBatch2d unterstuetzt Polygone und Polylinien", "[render2d][staticbatch]") {
    StaticBatch2d batch;

    const std::vector<vec2> polygon{{0.0f, 0.0f}, {10.0f, 0.0f}, {10.0f, 10.0f}, {0.0f, 10.0f}};
    const std::vector<vec2> polyline{{0.0f, 20.0f}, {20.0f, 20.0f}, {20.0f, 40.0f}};

    batch.addPolygon(polygon, ORANGE);
    batch.addPolyline(polyline, Color{180, 80, 220, 255}, 3.0f);
    batch.build();

    CHECK(batch.commandCount() == 2u);
    CHECK(batch.vertexCount() > 0u);
    CHECK(batch.indexCount() > 0u);
}

TEST_CASE("StaticBatch2d baut ein Farb-Raster mit Laufzusammenfassung",
          "[render2d][staticbatch][raster]") {
    StaticBatch2d batch;

    const std::vector<Color> pixels{
        Color{200, 40, 40, 255}, Color{200, 40, 40, 255}, Color{40, 40, 200, 255},
        Color{0, 0, 0, 0},       Color{40, 200, 40, 255}, Color{40, 200, 40, 255},
    };

    batch.addRaster(pixels, 3, 2, {10.0f, 20.0f}, 16.0f);
    CHECK(batch.isDirty());
    batch.build();
    CHECK_FALSE(batch.isDirty());

    // Ein statischer Kommando, aber drei Rechtecke: zwei Laeufe in Zeile 0,
    // einer in Zeile 1 (das transparente Pixel entfaellt).
    CHECK(batch.commandCount() == 1u);
    CHECK(batch.vertexCount() == 12u);
    CHECK(batch.indexCount() == 18u);

    // Unvollstaendige Pixelangaben werden ignoriert.
    batch.addRaster(pixels, 4, 2, {0.0f, 0.0f});
    CHECK_FALSE(batch.isDirty());
    CHECK(batch.commandCount() == 1u);
}

TEST_CASE("StaticBatch2d baut Kachelplaene aus einer Textur",
          "[render2d][staticbatch][tilemap]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl static batch2d tilemap test";
    hints.visible = false;
    hints.samples = 0;
    hints.contextVersionMajor = 4;
    hints.contextVersionMinor = 6;
    hints.contextProfile = ContextProfile::Core;

    auto created = CreateMainWindow(hints);
    if (!created) {
        SKIP("Kein OpenGL-Kontext verfuegbar: " << created.error().message);
    }

    Window* window = *created;
    REQUIRE(window != nullptr);

    const std::vector<u8> pixels(16 * 16 * 4, 255);
    Texture2d texture = Texture2d::FromMemory(16, 16, ImageFormat::Rgba, pixels);
    REQUIRE(texture.isValid());

    const std::vector<StaticBatch2d::Tile> tiles{
        StaticBatch2d::Tile{Rectangle{0.0f, 0.0f, 8.0f, 8.0f}, WHITE},
        StaticBatch2d::Tile{Rectangle{8.0f, 0.0f, 8.0f, 8.0f}, RED},
        StaticBatch2d::Tile{Rectangle{0.0f, 0.0f, 0.0f, 0.0f}, WHITE}, // leer, wird uebersprungen
        StaticBatch2d::Tile{Rectangle{0.0f, 8.0f, 8.0f, 8.0f}, WHITE},
        StaticBatch2d::Tile{Rectangle{8.0f, 8.0f, 8.0f, 8.0f}, BLUE},
        StaticBatch2d::Tile{Rectangle{0.0f, 0.0f, 16.0f, 16.0f}, WHITE},
    };

    StaticBatch2d batch;
    batch.addTilemap(texture, {4.0f, 6.0f}, {32.0f, 32.0f}, 3, 2, tiles);
    batch.build();

    // 3 Spalten x 2 Zeilen = 6 Zellen, eine ohne Quelle -> fuenf Kacheln.
    CHECK(batch.commandCount() == 1u);
    CHECK(batch.vertexCount() == 20u);
    CHECK(batch.indexCount() == 30u);

    batch.addTile(texture, Rectangle{100.0f, 100.0f, 16.0f, 16.0f},
                  Rectangle{0.0f, 0.0f, 16.0f, 16.0f});
    CHECK(batch.isDirty());
    batch.build();
    CHECK_FALSE(batch.isDirty());
    CHECK(batch.commandCount() == 2u);
    CHECK(batch.vertexCount() == 24u);

    DestroyMainWindow();
    Terminate();
}
