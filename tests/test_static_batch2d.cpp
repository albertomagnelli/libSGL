#include <catch_amalgamated.hpp>

#include <array>
#include <vector>

#include <sgl/ShapeMeshes.hpp>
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

TEST_CASE("StaticBatch2d unterstuetzt Linienvarianten und Splines",
          "[render2d][staticbatch]") {
    StaticBatch2d batch;

    batch.addRectangleLines({0.0f, 0.0f, 40.0f, 20.0f}, YELLOW);
    batch.addRectangleRounded({0.0f, 30.0f, 60.0f, 30.0f}, 0.5f, MAGENTA);
    batch.addRectangleRoundedLines({0.0f, 70.0f, 60.0f, 30.0f}, 0.5f, BLACK);
    batch.addCircleLines({100.0f, 40.0f}, 20.0f, BLACK);
    batch.addEllipseLines({160.0f, 40.0f}, 30.0f, 15.0f, GOLD);

    const std::array<vec2, 4> bezier = {{
        vec2(0.0f, 120.0f), vec2(20.0f, 100.0f), vec2(60.0f, 140.0f), vec2(80.0f, 120.0f),
    }};
    batch.addBezierSpline(std::span<const vec2>(bezier), GREEN, 3.0f);

    const std::array<vec2, 4> catmull = {{
        vec2(0.0f, 160.0f), vec2(20.0f, 150.0f), vec2(60.0f, 170.0f), vec2(80.0f, 160.0f),
    }};
    batch.addCatmullRomSpline(std::span<const vec2>(catmull), RED, 3.0f);

    CHECK(batch.isDirty());
    batch.build();
    CHECK_FALSE(batch.isDirty());
    CHECK(batch.commandCount() == 7u);
    CHECK(batch.vertexCount() > 0u);
    CHECK(batch.indexCount() > 0u);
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
    CHECK(batch.batch().getCommandKind(0) == Render2dCommandKind::Shape);

    // Derselbe Builder wie der 3D-Pfad: identische Vertex-/Indexmenge.
    const Mesh mesh = BuildRasterMesh(pixels, 3, 2, {10.0f, 20.0f}, 16.0f);
    CHECK(mesh.getVertices().size() == batch.vertexCount());
    CHECK(mesh.getIndices().size() == batch.indexCount());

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

TEST_CASE("StaticBatch2d nutzt dasselbe Kachel-Mesh wie der 3D-Pfad",
          "[render2d][staticbatch][mesh]") {
    // 2x2-Kacheln aus einer 64x64-Quelle, dieselbe Beschreibung wie im 3D-Pfad.
    const std::vector<Rectangle> sources{
        Rectangle{0.0f, 0.0f, 32.0f, 32.0f},  Rectangle{32.0f, 0.0f, 32.0f, 32.0f},
        Rectangle{0.0f, 32.0f, 32.0f, 32.0f}, Rectangle{32.0f, 32.0f, 32.0f, 32.0f},
    };
    const std::vector<ShapeTile> tiles =
        MakeShapeTiles(vec2(0.0f), vec2(2.0f, 2.0f), 2, 2, sources, vec2(64.0f, 64.0f));

    const Mesh mesh = BuildTilemapMesh(std::span<const ShapeTile>(tiles));
    REQUIRE(mesh.getVertices().size() == 16u);
    REQUIRE(mesh.getIndices().size() == 24u);

    Texture2d texture;  // addMesh sammelt CPU-Geometrie; die Textur wird erst beim Rendern gebunden.

    StaticBatch2d batch;
    batch.addMesh(mesh, texture, WHITE, Translation2d(vec2(10.0f, 20.0f)));
    batch.build();

    CHECK(batch.commandCount() == 1u);
    CHECK(batch.vertexCount() == mesh.getVertices().size());
    CHECK(batch.indexCount() == mesh.getIndices().size());

    const Batch2d& collected = batch.batch();
    REQUIRE(collected.getCommandCount() == 1u);
    CHECK(collected.getCommandKind(0) == Render2dCommandKind::Textured);
}

TEST_CASE("Batch2d klassifiziert Shape- und Linien-Kommandos", "[render2d][batches]") {
    Batch2d batch;
    BeginBatch2d(&batch);
    DrawRectangle(Rectangle{0.0f, 0.0f, 10.0f, 10.0f}, RED);
    DrawLine(vec2(0.0f, 0.0f), vec2(20.0f, 0.0f), WHITE, 4.0f);
    EndBatch2d();

    REQUIRE(batch.getCommandCount() == 2u);
    CHECK(batch.getCommandKind(0) == Render2dCommandKind::Shape);
    CHECK(batch.getCommandKind(1) == Render2dCommandKind::Line);

    // Ein ungueltiger Index faellt auf Shape zurueck statt zu lesen.
    CHECK(batch.getCommandKind(99u) == Render2dCommandKind::Shape);
}
