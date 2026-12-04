// T36: Regressionstests der Zeichen-API.
//
// Alle 2D- und 3D-Zeichenfunktionen werden headless durchgespielt, auch mit
// leeren und entarteten Eingaben. Kein Aufruf darf den Renderer zum Abbruch
// bringen, und die Statistik muss zu dem passen, was eingereicht wurde.

#include <catch_amalgamated.hpp>

#include <array>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

#include <sgl/DefaultFont.hpp>
#include <sgl/Image.hpp>
#include <sgl/MeshVertex.hpp>
#include <sgl/Model.hpp>
#include <sgl/Render2d.hpp>
#include <sgl/Render3d.hpp>
#include <sgl/Texture.hpp>
#include <sgl/Window.hpp>
#include <sgl/graphics.hpp>

using namespace sgl;

namespace {

Window* CreateTestWindow(const char* title) {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = title;
    hints.visible = false;
    hints.samples = 0;
    hints.contextVersionMajor = 4;
    hints.contextVersionMinor = 6;
    hints.contextProfile = ContextProfile::Core;

    auto created = CreateMainWindow(hints);
    if (!created) return nullptr;
    return *created;
}

Render3dSettings TestSettings() {
    Render3dSettings settings;
    settings.camera.position = vec3(0.0f, 0.0f, 3.0f);
    settings.camera.target = vec3(0.0f, 0.0f, 0.0f);
    settings.shadows.mode = ShadowMode::None;
    settings.frustumCulling = false;
    settings.gpuCulling = false;
    settings.bindlessTextures = false;
    settings.gpuTiming = false;
    settings.msaaSamples = SampleCount::One;
    return settings;
}

Mesh MakeTriangleMesh(const std::string& name) {
    Mesh mesh;
    mesh.setName(name);

    std::vector<MeshVertex> vertices;
    for (const vec3& position : {vec3(-0.5f, -0.5f, 0.0f), vec3(0.5f, -0.5f, 0.0f),
                                 vec3(0.0f, 0.5f, 0.0f)}) {
        MeshVertex vertex;
        vertex.setPosition(position);
        vertex.setNormal(vec3(0.0f, 0.0f, 1.0f));
        vertex.setUv(vec2(position.x + 0.5f, position.y + 0.5f));
        vertex.setTangent(vec4(1.0f, 0.0f, 0.0f, 1.0f));
        vertices.push_back(vertex);
    }

    mesh.setVertices(std::move(vertices));
    mesh.setIndices(std::vector<u32>{0u, 1u, 2u});
    return mesh;
}

// Genau die Instanzen erreichen den Frame, die Geometrie haben: der Renderer
// ueberspringt Meshes ohne Vertex- oder Indexdaten.
std::size_t CountDrawable(const std::vector<const Mesh*>& meshes) {
    std::size_t drawable = 0u;
    for (const Mesh* mesh : meshes) {
        if (mesh->getVertices().empty() || mesh->getIndices().empty()) continue;
        ++drawable;
    }
    return drawable;
}

}  // namespace

TEST_CASE("2D-Draw-API uebersteht leere und entartete Eingaben", "[drawapi][2d]") {
    Window* window = CreateTestWindow("sgl draw api 2d test");
    if (window == nullptr) {
        SKIP("Kein OpenGL-Kontext verfuegbar.");
    }

    Batch2d batch;
    BeginBatch2d(&batch);

    // Entartete Flaechen: keine Geometrie, aber auch kein Fehler.
    DrawRectangle(Rectangle{0.0f, 0.0f, 0.0f, 0.0f}, RED);
    DrawCircle(vec2(20.0f, 20.0f), 0.0f, GREEN);
    DrawEllipse(vec2(30.0f, 20.0f), 0.0f, 0.0f, YELLOW);
    DrawRectangleRounded(Rectangle{40.0f, 4.0f, 12.0f, 8.0f}, 0.0f, RED, 4);

    // Entartete Polygone und Linien.
    const std::vector<vec2> noPoints;
    const std::vector<vec2> onePoint{vec2(10.0f, 10.0f)};
    const std::vector<vec2> samePoints{vec2(12.0f, 12.0f), vec2(12.0f, 12.0f),
                                       vec2(12.0f, 12.0f)};
    DrawPolygon(noPoints, RED);
    DrawPolygon(onePoint, RED);
    DrawPolygon(samePoints, RED);
    DrawPolygonLines(noPoints, RED);
    DrawPolygonLines(samePoints, RED, 2.0f);

    DrawLine(vec2(4.0f, 4.0f), vec2(4.0f, 4.0f), RED, 0.0f);
    DrawPolyline(noPoints, RED, 2.0f);
    DrawPolyline(onePoint, RED, 2.0f);
    DrawBezierSpline(onePoint, RED, 2.0f);
    DrawBezierSpline(samePoints, RED, 2.0f);
    DrawCatmullRomSpline(onePoint, RED, 2.0f);
    DrawCatmullRomSpline(samePoints, RED, 2.0f);

    // Text ohne Inhalt oder ohne Groesse.
    DrawText(std::string_view{}, vec2(0.0f, 0.0f), 16.0f, WHITE);
    DrawText("leer", vec2(0.0f, 0.0f), 0.0f, WHITE);

    // Texturen mit ungueltiger Quelle: ausserhalb der Textur und mit null Groesse.
    Image image(4, 4, ImageFormat::Rgba);
    image.fill(std::array<u8, 4>{255, 128, 64, 255});
    const Texture2d texture = Texture2d::FromImage(image);
    DrawTexture(texture, Rectangle{0.0f, 0.0f, 0.0f, 0.0f}, vec2(0.0f, 0.0f), WHITE);
    DrawTexture(texture, Rectangle{2.0f, 2.0f, 8.0f, 8.0f}, vec2(0.0f, 0.0f), WHITE);

    EndBatch2d();

    const std::size_t commands = batch.getCommandCount();
    const std::size_t vertices = batch.getVertexCount();
    const std::size_t indices = batch.getIndexCount();

    BeginRender2d(&batch, mat3(1.0f));
    EndRender2d();

    const Render2dStats stats = GetLastRender2dStats();

    // Der Frame laeuft durch: die Statistik beschreibt genau den eingereichten
    // Batch. Draw-Calls und Gruppen bleiben hinter den Kommandos, weil Linien,
    // Flaechen und Text eigene Gruppen bilden.
    CHECK(stats.commands == commands);
    CHECK(stats.vertices == vertices);
    CHECK(stats.indices == indices);
    CHECK(stats.drawCalls >= 1u);
    CHECK(stats.drawCalls <= commands);
    CHECK(stats.batches >= 1u);
    CHECK(stats.batches <= commands);
    CHECK(stats.triangles * 3u <= stats.indices);

    // Ein leerer Batch erzeugt nichts.
    Batch2d empty;
    BeginRender2d(&empty, mat3(1.0f));
    EndRender2d();

    const Render2dStats emptyStats = GetLastRender2dStats();
    CHECK(empty.isEmpty());
    CHECK(emptyStats.commands == 0u);
    CHECK(emptyStats.drawCalls == 0u);
    CHECK(emptyStats.vertices == 0u);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("3D-Draw-API uebersteht leere und entartete Eingaben", "[drawapi][3d]") {
    Window* window = CreateTestWindow("sgl draw api 3d test");
    if (window == nullptr) {
        SKIP("Kein OpenGL-Kontext verfuegbar.");
    }

    const Mesh valid = MakeTriangleMesh("draw_api_valid");

    Mesh noGeometry;
    noGeometry.setName("draw_api_empty_mesh");

    Mesh verticesWithoutIndices = MakeTriangleMesh("draw_api_without_indices");
    verticesWithoutIndices.setIndices(std::vector<u32>{});

    Mesh indicesWithoutVertices;
    indicesWithoutVertices.setName("draw_api_without_vertices");
    indicesWithoutVertices.setIndices(std::vector<u32>{0u, 1u, 2u});

    const Font3d font = Font3d::FromMemory(GetDefaultFontData());
    const Mesh emptyText = BuildTextMesh(font, std::string_view{}, 1.0f, 0.1f);
    const Mesh zeroSizeText = BuildTextMesh(font, "Text", 0.0f, 0.1f);

    CHECK(emptyText.getIndices().empty());

    // Entartete Primitive: kleine Segmentzahlen ergeben weiterhin ein Mesh.
    for (const PrimitiveKind3d kind : {PrimitiveKind3d::Cube, PrimitiveKind3d::Sphere,
                                       PrimitiveKind3d::Cylinder, PrimitiveKind3d::Cone}) {
        const Mesh& smallest = GetPrimitiveMesh3d(kind, 1u, 1u);
        CHECK_FALSE(smallest.getVertices().empty());
        CHECK_FALSE(smallest.getIndices().empty());

        const Mesh& defaults = GetPrimitiveMesh3d(kind);
        CHECK_FALSE(defaults.getVertices().empty());
        CHECK(defaults.getVertices().size() >= smallest.getVertices().size());
    }

    const std::vector<const Mesh*> meshes{&valid, &noGeometry, &verticesWithoutIndices,
                                          &indicesWithoutVertices, &emptyText, &zeroSizeText,
                                          &valid};

    Batch3d batch;
    for (const Mesh* mesh : meshes) {
        batch.addInstance(*mesh, mat4(1.0f));
    }
    // Entartete Transformation: Null-Skalierung ist erlaubt, das Mesh bleibt gleich.
    batch.addInstance(valid, mat4(0.0f));

    const Render3dSettings settings = TestSettings();

    BeginFrame3d(settings);
    SubmitBatch3d(batch);
    EndFrame3d();

    const Render3dStats stats = GetLastRender3dStats();

    // Nur Instanzen mit Geometrie erreichen den Frame.
    CHECK(batch.getInstanceCount() == meshes.size() + 1u);
    CHECK(stats.instances == CountDrawable(meshes) + 1u);
    CHECK(stats.visible == stats.instances);
    CHECK(stats.batches >= 1u);
    CHECK(stats.drawCalls >= 1u);
    CHECK(stats.drawCalls <= stats.instances);

    // Ein Frame ohne eingereichte Batches zeichnet nichts.
    BeginFrame3d(settings);
    EndFrame3d();

    const Render3dStats emptyStats = GetLastRender3dStats();
    CHECK(emptyStats.instances == 0u);
    CHECK(emptyStats.batches == 0u);
    CHECK(emptyStats.drawCalls == 0u);
    CHECK(GetRender3dDrawRanges().empty());

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("Batch3d und Batch2d bleiben nach leeren Frames nutzbar", "[drawapi][empty]") {
    Window* window = CreateTestWindow("sgl draw api empty test");
    if (window == nullptr) {
        SKIP("Kein OpenGL-Kontext verfuegbar.");
    }

    Batch3d batch3d;
    Batch2d batch2d;
    const Render3dSettings settings = TestSettings();

    BeginFrame3d(settings);
    EndFrame3d();

    BeginRender2d(&batch2d, mat3(1.0f));
    EndRender2d();

    // Leere Batches lassen sich fuellen und zeichnen.
    const Mesh mesh = MakeTriangleMesh("draw_api_after_empty");
    Material material;
    material.setAlbedo(Color{120, 200, 160, 255});

    batch3d.addInstance(mesh, mat4(1.0f), &material);

    BeginBatch2d(&batch2d);
    DrawRectangle(Rectangle{0.0f, 0.0f, 8.0f, 8.0f}, RED);
    EndBatch2d();

    BeginFrame3d(settings);
    SubmitBatch3d(batch3d);
    EndFrame3d();

    BeginRender2d(&batch2d, mat3(1.0f));
    EndRender2d();

    const Render3dStats stats3d = GetLastRender3dStats();
    const Render2dStats stats2d = GetLastRender2dStats();

    CHECK(stats3d.instances == 1u);
    CHECK(stats3d.batches == 1u);
    CHECK(stats2d.commands == batch2d.getCommandCount());
    CHECK(stats2d.drawCalls >= 1u);

    // Clear macht die Batches wieder leer, ohne ihre Verwendung ungueltig zu machen.
    batch3d.clear();
    batch2d.clear();
    CHECK(batch3d.isEmpty());
    CHECK(batch2d.isEmpty());

    BeginFrame3d(settings);
    SubmitBatch3d(batch3d);
    EndFrame3d();

    BeginRender2d(&batch2d, mat3(1.0f));
    EndRender2d();

    CHECK(GetLastRender3dStats().instances == 0u);
    CHECK(GetLastRender2dStats().drawCalls == 0u);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("Batch3d traegt den Inhalt der Instanzen bis in die Draw-Bereiche",
          "[drawapi][kind]") {
    Window* window = CreateTestWindow("sgl content kind test");
    if (window == nullptr) SKIP("Kein OpenGL-Kontext verfuegbar");
    REQUIRE(window != nullptr);

    const Mesh meshA = MakeTriangleMesh("kind primitive");
    const Mesh meshB = MakeTriangleMesh("kind shape");
    const Mesh meshC = MakeTriangleMesh("kind unknown");

    Material material;
    material.setAlbedo(Color{200, 200, 200, 255});

    Batch3d batch;
    batch.addInstance(meshA, mat4(1.0f), &material, AssetId{}, AssetId{}, 0u,
                      RenderContentKind::Primitive);
    batch.addInstance(meshB, mat4(1.0f), &material, AssetId{}, AssetId{}, 1u,
                      RenderContentKind::Shape);
    // Ohne Hinweis bleibt der Inhalt unbekannt.
    batch.addInstance(meshC, mat4(1.0f), &material);

    const Render3dSettings settings = TestSettings();
    BeginFrame3d(settings);
    SubmitBatch3d(batch);
    EndFrame3d();

    const std::vector<DrawRangeInfo3d> ranges = GetRender3dDrawRanges();
    CHECK(ranges.size() == 3u);

    std::set<int> kinds;
    for (const DrawRangeInfo3d& range : ranges) {
        CHECK(range.instanceCount == 1u);
        kinds.insert(static_cast<int>(range.contentKind));
    }

    CHECK(kinds == std::set<int>{static_cast<int>(RenderContentKind::Primitive),
                                 static_cast<int>(RenderContentKind::Shape),
                                 static_cast<int>(RenderContentKind::Unknown)});

    DestroyMainWindow();
    Terminate();
}
