#include <catch_amalgamated.hpp>

#include <algorithm>
#include <map>
#include <memory>
#include <set>
#include <span>
#include <string>
#include <vector>

#include <sgl/DefaultFont.hpp>
#include <sgl/Image.hpp>
#include <sgl/Render3d.hpp>
#include <sgl/ShapeMeshes.hpp>
#include <sgl/Window.hpp>
#include <sgl/engine/ExtractSystem.hpp>
#include <sgl/engine/RenderSystem.hpp>
#include <sgl/scene/Scene.hpp>

using namespace sgl;

namespace {

scene::Transform MakeTransform(vec3 position) {
    scene::Transform transform;
    transform.position = position;
    return transform;
}

// Eigenes Mesh-Mesh: unterscheidet sich von Primitive- und Form-Meshes.
Mesh MakeTriangleMesh() {
    Mesh mesh;
    mesh.setName("custom triangle");

    std::vector<MeshVertex> vertices;
    for (const vec3& position : {vec3(-0.5f, -0.5f, 0.0f), vec3(0.5f, -0.5f, 0.0f),
                                 vec3(0.0f, 0.5f, 0.0f)}) {
        MeshVertex vertex;
        vertex.setPosition(position);
        vertex.setNormal(vec3(0.0f, 0.0f, 1.0f));
        vertex.setUv(vec2(0.5f, 0.5f));
        vertex.setTangent(vec4(1.0f, 0.0f, 0.0f, 1.0f));
        vertices.push_back(vertex);
    }

    mesh.setVertices(std::move(vertices));
    mesh.setIndices(std::vector<u32>{0u, 1u, 2u});
    return mesh;
}

Render3dSettings MakeShapeSettings() {
    Render3dSettings settings;
    settings.camera.position = vec3(0.0f, 0.0f, 12.0f);
    settings.camera.target = vec3(0.0f, 0.0f, 0.0f);
    settings.camera.fovYDegrees = 60.0f;
    settings.shading = ShadingModel::Phong;
    settings.path = RenderPath::Forward;
    settings.shadows.mode = ShadowMode::None;
    settings.frustumCulling = false;
    settings.gpuCulling = false;
    settings.bindlessTextures = false;
    settings.gpuTiming = false;
    settings.msaaSamples = SampleCount::One;
    return settings;
}

}  // namespace

TEST_CASE("ExtractSystem uebersetzt ShapeRenderer in Instanzrecords",
          "[engine][extract][shapes]") {
    scene::Scene scene("ShapeExtract");
    engine::ExtractSystem extract;

    auto material = std::make_shared<Material>();

    auto rectangleEntity = scene.createEntity("StaticRectangle");
    rectangleEntity.set<scene::Transform>(MakeTransform({-4.0f, 0.0f, 0.0f}));
    rectangleEntity.set<engine::ShapeRenderer>(
        engine::ShapeRenderer::rectangle(Rectangle{-1.0f, -1.0f, 2.0f, 2.0f}, material));
    rectangleEntity.add<engine::StaticRender>();

    auto circleEntity = scene.createEntity("StaticCircle");
    circleEntity.set<scene::Transform>(MakeTransform({0.0f, 0.0f, 0.0f}));
    circleEntity.set<engine::ShapeRenderer>(
        engine::ShapeRenderer::circle(vec2(0.0f, 0.0f), 1.5f, 12, material));
    circleEntity.add<engine::StaticRender>();

    // Dieselbe Beschreibung wie rectangleEntity: dasselbe Mesh, kein zweites.
    auto duplicateEntity = scene.createEntity("StaticRectangleCopy");
    duplicateEntity.set<scene::Transform>(MakeTransform({4.0f, 0.0f, 0.0f}));
    duplicateEntity.set<engine::ShapeRenderer>(
        engine::ShapeRenderer::rectangle(Rectangle{-1.0f, -1.0f, 2.0f, 2.0f}, material));
    duplicateEntity.add<engine::StaticRender>();

    auto splineEntity = scene.createEntity("DynamicSpline");
    splineEntity.set<scene::Transform>(MakeTransform({0.0f, 3.0f, 0.0f}));
    splineEntity.set<engine::ShapeRenderer>(engine::ShapeRenderer::spline(
        std::vector<vec2>{vec2(-2.0f, 0.0f), vec2(-1.0f, 2.0f), vec2(1.0f, -2.0f), vec2(2.0f, 0.0f)},
        0.5f, false, 8));
    splineEntity.add<engine::DynamicRender>();

    extract.onExtract(scene);

    CHECK(extract.staticCount() == 3u);
    CHECK(extract.dynamicCount() == 1u);
    // Drei verschiedene Beschreibungen: Rechteck (zwei Entities), Kreis, Spline.
    CHECK(extract.shapeMeshCacheSize() == 3u);

    const Mesh* rectangleMesh = nullptr;
    std::size_t duplicates = 0;
    for (const engine::RenderInstanceRecord& record : extract.staticRecords()) {
        REQUIRE(record.mesh != nullptr);
        CHECK_FALSE(record.mesh->getVertices().empty());
        CHECK(record.material == material.get());
        CHECK(record.slot != engine::kInvalidRenderSlot);
        CHECK(record.meshId.isValid());

        if (record.mesh->getName() == "rectangle") {
            ++duplicates;
            rectangleMesh = record.mesh;
        }
    }
    CHECK(duplicates == 2u);
    CHECK(rectangleMesh != nullptr);

    const Mesh* splineMesh = nullptr;
    for (const engine::RenderInstanceRecord& record : extract.dynamicBuffer().records()) {
        REQUIRE(record.mesh != nullptr);
        CHECK(record.mesh->getName() == "spline");
        // Ohne Material in der Komponente bleibt die Instanz ohne Material: der
        // Renderer nutzt dann sein Standardmaterial fuer die Draw-Gruppe.
        CHECK(record.material == nullptr);
        splineMesh = record.mesh;
    }
    CHECK(splineMesh != nullptr);

    // Unveraenderte Szene: Revision und Mesh-Zeiger bleiben gleich.
    CHECK(extract.staticCount() == 3u);
    CHECK(extract.staticEntityCount() == 3u);

    const u64 revision = extract.staticRevision();
    extract.onExtract(scene);

    CHECK(extract.staticRevision() == revision);
    CHECK(extract.shapeMeshCacheSize() == 3u);
    for (const engine::RenderInstanceRecord& record : extract.staticRecords()) {
        if (record.mesh->getName() == "rectangle") CHECK(record.mesh == rectangleMesh);
    }

    // Neue Form: ein zusaetzlicher Cache-Eintrag, das Rechteck-Mesh bleibt.
    auto ellipseEntity = scene.createEntity("StaticEllipse");
    ellipseEntity.set<scene::Transform>(MakeTransform({0.0f, -3.0f, 0.0f}));
    ellipseEntity.set<engine::ShapeRenderer>(engine::ShapeRenderer::ellipse(vec2(0.0f, 0.0f), 2.0f, 1.0f));
    ellipseEntity.add<engine::StaticRender>();

    extract.onExtract(scene);

    CHECK(extract.staticCount() == 4u);
    CHECK(extract.staticRevision() > revision);
    CHECK(extract.shapeMeshCacheSize() == 4u);
    for (const engine::RenderInstanceRecord& record : extract.staticRecords()) {
        if (record.mesh->getName() == "rectangle") CHECK(record.mesh == rectangleMesh);
    }
}

TEST_CASE("RenderSystem zeichnet ShapeRenderer ueber den Geometrie-Pool",
          "[engine][rendersystem][shapes]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl shape renderer test";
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

    scene::Scene scene("ShapeRender");
    engine::FrameGraph graph;
    engine::RenderSystem renderSystem;

    auto material = std::make_shared<Material>();
    material->setAlbedo(Color{180, 200, 220, 255});

    auto rectangleEntity = scene.createEntity("ShapeRectangle");
    rectangleEntity.set<scene::Transform>(MakeTransform({-3.0f, 0.0f, 0.0f}));
    rectangleEntity.set<engine::ShapeRenderer>(
        engine::ShapeRenderer::rectangle(Rectangle{-1.0f, -1.0f, 2.0f, 2.0f}, material));
    rectangleEntity.add<engine::StaticRender>();

    auto circleEntity = scene.createEntity("ShapeCircle");
    circleEntity.set<scene::Transform>(MakeTransform({2.0f, 0.0f, 0.0f}));
    circleEntity.set<engine::ShapeRenderer>(engine::ShapeRenderer::circle(vec2(0.0f, 0.0f), 1.0f, 16, material));
    circleEntity.add<engine::StaticRender>();

    auto polygonEntity = scene.createEntity("ShapePolygon");
    polygonEntity.set<scene::Transform>(MakeTransform({0.0f, 2.5f, 0.0f}));
    polygonEntity.set<engine::ShapeRenderer>(engine::ShapeRenderer::polygon(
        std::vector<vec2>{vec2(-1.0f, -1.0f), vec2(1.0f, -1.0f), vec2(0.0f, 1.2f)}, {}, material));
    polygonEntity.add<engine::DynamicRender>();

    const Render3dSettings settings = MakeShapeSettings();

    graph.beginFrame(settings);
    renderSystem.onRender(scene, graph);
    graph.endFrame();
    const Render3dStats first = GetLastRender3dStats();

    CHECK(first.instances == 3u);
    CHECK(first.geometryPoolMeshes == 3u);
    CHECK(renderSystem.extractSystem().shapeMeshCacheSize() == 3u);

    // Unveraenderte Szene: Pool und Instanzdaten bleiben, kein neuer Upload.
    graph.beginFrame(settings);
    renderSystem.onRender(scene, graph);
    graph.endFrame();
    const Render3dStats second = GetLastRender3dStats();

    CHECK(second.geometryPoolMeshes == first.geometryPoolMeshes);
    CHECK(second.geometryPoolRebuilds == first.geometryPoolRebuilds);
    CHECK(second.instanceUploads == first.instanceUploads);
    CHECK(second.instanceUploadSkips > first.instanceUploadSkips);
    CHECK(renderSystem.extractSystem().shapeMeshCacheSize() == 3u);

    // Form veraendern: neues Mesh im Cache, die anderen Ranges bleiben.
    circleEntity.set<engine::ShapeRenderer>(
        engine::ShapeRenderer::circle(vec2(0.0f, 0.0f), 2.0f, 24, material));

    graph.beginFrame(settings);
    renderSystem.onRender(scene, graph);
    graph.endFrame();
    const Render3dStats third = GetLastRender3dStats();

    CHECK(third.geometryPoolMeshes == 4u);
    CHECK(third.geometryPoolRebuilds == first.geometryPoolRebuilds);
    CHECK(renderSystem.extractSystem().shapeMeshCacheSize() == 4u);

    // Nur die bewegte Instanz laedt nach.
    rectangleEntity.set<scene::Transform>(MakeTransform({-5.0f, 1.0f, 0.0f}));

    graph.beginFrame(settings);
    renderSystem.onRender(scene, graph);
    graph.endFrame();
    const Render3dStats fourth = GetLastRender3dStats();

    CHECK(fourth.instanceUploads == third.instanceUploads);
    CHECK(fourth.instanceSlotUploads >= third.instanceSlotUploads + 1u);
    CHECK(fourth.geometryPoolMeshes == third.geometryPoolMeshes);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("ExtractSystem uebersetzt Linien in Instanzrecords", "[engine][extract][lines]") {
    scene::Scene scene("LineExtract");
    engine::ExtractSystem extract;

    auto material = std::make_shared<Material>();

    LineStyle road;
    road.width = 0.4f;
    road.cap   = LineCap::Round;
    road.join  = LineJoin::Round;

    auto roadEntity = scene.createEntity("StaticRoad");
    roadEntity.set<scene::Transform>(MakeTransform({0.0f, 0.0f, 0.0f}));
    roadEntity.set<engine::ShapeRenderer>(
        engine::ShapeRenderer::line(vec2(-2.0f, 0.0f), vec2(2.0f, 0.0f), road, material));
    roadEntity.add<engine::StaticRender>();

    // Dieselbe Beschreibung: dasselbe Mesh, eine zweite Instanz.
    auto roadCopyEntity = scene.createEntity("StaticRoadCopy");
    roadCopyEntity.set<scene::Transform>(MakeTransform({0.0f, 1.0f, 0.0f}));
    roadCopyEntity.set<engine::ShapeRenderer>(
        engine::ShapeRenderer::line(vec2(-2.0f, 0.0f), vec2(2.0f, 0.0f), road, material));
    roadCopyEntity.add<engine::StaticRender>();

    auto outlineEntity = scene.createEntity("StaticOutline");
    outlineEntity.set<scene::Transform>(MakeTransform({0.0f, -2.0f, 0.0f}));
    outlineEntity.set<engine::ShapeRenderer>(engine::ShapeRenderer::polyline(
        std::vector<vec2>{vec2(-1.0f, -1.0f), vec2(1.0f, -1.0f), vec2(1.0f, 1.0f),
                          vec2(-1.0f, 1.0f)},
        road, true, material));
    outlineEntity.add<engine::StaticRender>();

    auto strokeEntity = scene.createEntity("DynamicStroke");
    strokeEntity.set<scene::Transform>(MakeTransform({0.0f, 3.0f, 0.0f}));
    strokeEntity.set<engine::ShapeRenderer>(engine::ShapeRenderer::splineStroke(
        std::vector<vec2>{vec2(-2.0f, 0.0f), vec2(-1.0f, 2.0f), vec2(1.0f, -2.0f), vec2(2.0f, 0.0f)},
        road, true, 8));
    strokeEntity.add<engine::DynamicRender>();

    extract.onExtract(scene);

    CHECK(extract.staticCount() == 3u);
    CHECK(extract.dynamicCount() == 1u);
    // Drei Beschreibungen: Linie (zwei Entities), geschlossene Polylinie, Splinezug.
    CHECK(extract.shapeMeshCacheSize() == 3u);

    std::size_t lineInstances = 0;
    const Mesh* lineMesh = nullptr;
    for (const engine::RenderInstanceRecord& record : extract.staticRecords()) {
        REQUIRE(record.mesh != nullptr);
        CHECK_FALSE(record.mesh->getVertices().empty());
        CHECK(record.material == material.get());
        CHECK(record.group != engine::kNoDrawGroup);

        if (record.mesh->getName() == "line segments") {
            ++lineInstances;
            lineMesh = record.mesh;
        }
    }
    CHECK(lineInstances == 2u);
    CHECK(lineMesh != nullptr);

    std::size_t strokeInstances = 0;
    for (const engine::RenderInstanceRecord& record : extract.dynamicBuffer().records()) {
        REQUIRE(record.mesh != nullptr);
        CHECK(record.mesh->getName() == "spline segments");
        ++strokeInstances;
    }
    CHECK(strokeInstances == 1u);

    const u64 revision = extract.staticRevision();
    extract.onExtract(scene);
    CHECK(extract.staticRevision() == revision);
    CHECK(extract.shapeMeshCacheSize() == 3u);
    for (const engine::RenderInstanceRecord& record : extract.staticRecords()) {
        if (record.mesh->getName() == "line segments") CHECK(record.mesh == lineMesh);
    }

    // Andere Breite: andere Beschreibung, neues Mesh, die anderen bleiben gleich.
    LineStyle wide = road;
    wide.width = 0.8f;
    roadEntity.set<engine::ShapeRenderer>(
        engine::ShapeRenderer::line(vec2(-2.0f, 0.0f), vec2(2.0f, 0.0f), wide, material));
    roadEntity.add<engine::RenderDirty>();

    extract.onExtract(scene);

    CHECK(extract.staticRevision() > revision);
    CHECK(extract.shapeMeshCacheSize() == 4u);

    std::size_t sharedLineInstances = 0;
    std::size_t newLineInstances = 0;
    for (const engine::RenderInstanceRecord& record : extract.staticRecords()) {
        if (record.mesh->getName() != "line segments") continue;
        if (record.mesh == lineMesh) ++sharedLineInstances;
        else ++newLineInstances;
    }
    CHECK(sharedLineInstances == 1u);
    CHECK(newLineInstances == 1u);
    CHECK(extract.staticRecords().size() == 3u);
}

TEST_CASE("RenderSystem zeichnet statische Linien ueber den Geometrie-Pool",
          "[engine][rendersystem][lines]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl line renderer test";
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

    scene::Scene scene("LineRender");
    engine::FrameGraph graph;
    engine::RenderSystem renderSystem;

    auto material = std::make_shared<Material>();
    material->setAlbedo(Color{220, 200, 120, 255});

    LineStyle style;
    style.width = 0.3f;

    auto roadEntity = scene.createEntity("Road");
    roadEntity.set<scene::Transform>(MakeTransform({0.0f, 0.0f, 0.0f}));
    roadEntity.set<engine::ShapeRenderer>(
        engine::ShapeRenderer::line(vec2(-3.0f, 0.0f), vec2(3.0f, 0.0f), style, material));
    roadEntity.add<engine::StaticRender>();

    auto roadCopyEntity = scene.createEntity("RoadCopy");
    roadCopyEntity.set<scene::Transform>(MakeTransform({0.0f, 1.0f, 0.0f}));
    roadCopyEntity.set<engine::ShapeRenderer>(
        engine::ShapeRenderer::line(vec2(-3.0f, 0.0f), vec2(3.0f, 0.0f), style, material));
    roadCopyEntity.add<engine::StaticRender>();

    auto outlineEntity = scene.createEntity("Outline");
    outlineEntity.set<scene::Transform>(MakeTransform({0.0f, -2.0f, 0.0f}));
    outlineEntity.set<engine::ShapeRenderer>(engine::ShapeRenderer::polyline(
        std::vector<vec2>{vec2(-1.0f, -1.0f), vec2(1.0f, -1.0f), vec2(1.0f, 1.0f), vec2(-1.0f, 1.0f)},
        style, true, material));
    outlineEntity.add<engine::StaticRender>();

    const Render3dSettings settings = MakeShapeSettings();

    graph.beginFrame(settings);
    renderSystem.onRender(scene, graph);
    graph.endFrame();
    const Render3dStats first = GetLastRender3dStats();

    CHECK(first.instances == 3u);
    // Zwei Meshes im Pool: Linie und Polylinie. Die Linienkopie teilt die Range.
    CHECK(first.geometryPoolMeshes == 2u);

    const auto ranges = GetRender3dDrawRanges();
    CHECK(ranges.size() == 2u);
    for (const DrawRangeInfo3d& range : ranges) {
        CHECK(range.group != kNoDrawGroup3d);
        CHECK(range.indexCount > 0u);
        CHECK(range.instanceCount > 0u);
    }

    // Die beiden Linieninstanzen liegen in einer Draw-Gruppe.
    const auto lineGroup = std::ranges::find_if(ranges, [](const DrawRangeInfo3d& range) {
        return range.instanceCount == 2u;
    });
    CHECK(lineGroup != ranges.end());
    if (lineGroup != ranges.end()) {
        CHECK(lineGroup->meshId.isValid());
        CHECK(lineGroup->materialId.isValid());
    }

    // Unveraenderte Szene: keine neuen Pool-Meshes, Instanzdaten bleiben.
    graph.beginFrame(settings);
    renderSystem.onRender(scene, graph);
    graph.endFrame();
    const Render3dStats second = GetLastRender3dStats();

    CHECK(second.geometryPoolMeshes == first.geometryPoolMeshes);
    CHECK(second.geometryPoolRebuilds == first.geometryPoolRebuilds);
    CHECK(second.instanceUploadSkips > first.instanceUploadSkips);

    // Linienstil aendern: neue Beschreibung, neue Pool-Range, kein Pool-Neuaufbau.
    LineStyle wide = style;
    wide.width = 0.6f;
    wide.join  = LineJoin::Bevel;
    roadEntity.set<engine::ShapeRenderer>(
        engine::ShapeRenderer::line(vec2(-3.0f, 0.0f), vec2(3.0f, 0.0f), wide, material));
    roadEntity.add<engine::RenderDirty>();

    graph.beginFrame(settings);
    renderSystem.onRender(scene, graph);
    graph.endFrame();
    const Render3dStats third = GetLastRender3dStats();

    CHECK(third.geometryPoolMeshes == 3u);
    CHECK(third.geometryPoolRebuilds == first.geometryPoolRebuilds);
    CHECK(renderSystem.extractSystem().shapeMeshCacheSize() == 3u);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("RenderSystem laedt bei Material-Aenderung nur Materialdaten",
          "[engine][rendersystem][material]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl material change test";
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

    scene::Scene scene("MaterialChange");
    engine::FrameGraph graph;
    engine::RenderSystem renderSystem;

    auto material = std::make_shared<Material>();
    material->setAlbedo(Color{200, 60, 60, 255});

    auto entity = scene.createEntity("StaticShape");
    entity.set<scene::Transform>(MakeTransform({0.0f, 0.0f, 0.0f}));
    entity.set<engine::ShapeRenderer>(
        engine::ShapeRenderer::rectangle(Rectangle{-1.0f, -1.0f, 2.0f, 2.0f}, material));
    entity.add<engine::StaticRender>();

    const Render3dSettings settings = MakeShapeSettings();

    graph.beginFrame(settings);
    renderSystem.onRender(scene, graph);
    graph.endFrame();
    const Render3dStats first = GetLastRender3dStats();
    const u64 revision = renderSystem.extractSystem().staticRevision();

    CHECK(first.geometryPoolMeshes == 1u);
    CHECK(first.instances == 1u);

    // Nur das Material ist anders: dieselbe Form, dasselbe Mesh, keine Geometrie-
    // uploads, aber ein neuer Material-Upload.
    material->setAlbedo(Color{60, 200, 60, 255});
    entity.add<engine::RenderDirty>();

    graph.beginFrame(settings);
    renderSystem.onRender(scene, graph);
    graph.endFrame();
    const Render3dStats second = GetLastRender3dStats();

    CHECK(renderSystem.extractSystem().staticRevision() >= revision);
    CHECK(renderSystem.extractSystem().shapeMeshCacheSize() == 1u);
    CHECK(second.geometryPoolMeshes == first.geometryPoolMeshes);
    CHECK(second.geometryPoolRebuilds == first.geometryPoolRebuilds);
    CHECK(second.geometryPoolAppends == first.geometryPoolAppends);
    CHECK(second.geometryPoolUpdates == first.geometryPoolUpdates);
    CHECK(second.materialUploads > first.materialUploads);
    CHECK(second.instances == first.instances);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("RenderSystem trennt Primitive-, Form- und Mesh-Instanzen in eigene Gruppen",
          "[engine][rendersystem][batchsplit]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl batch split test";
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

    scene::Scene scene("BatchSplit");
    engine::FrameGraph graph;
    engine::RenderSystem renderSystem;

    auto material = std::make_shared<Material>();
    material->setAlbedo(Color{180, 180, 200, 255});

    LineStyle style;
    style.width = 0.2f;

    // Primitive: zwei Wuerfel derselben Art teilen Mesh und Gruppe, die Kugel mit
    // eigener Segmentzahl ist ein eigenes Mesh.
    auto cubeOne = scene.createEntity("CubeOne");
    cubeOne.set<scene::Transform>(MakeTransform({-2.0f, 0.0f, 0.0f}));
    cubeOne.set<engine::PrimitiveRenderer>(engine::PrimitiveRenderer{
        .kind = PrimitiveKind3d::Cube,
        .material = material,
    });
    cubeOne.add<engine::StaticRender>();

    auto cubeTwo = scene.createEntity("CubeTwo");
    cubeTwo.set<scene::Transform>(MakeTransform({-2.0f, 0.0f, 2.0f}));
    cubeTwo.set<engine::PrimitiveRenderer>(engine::PrimitiveRenderer{
        .kind = PrimitiveKind3d::Cube,
        .material = material,
    });
    cubeTwo.add<engine::StaticRender>();

    auto sphere = scene.createEntity("Sphere");
    sphere.set<scene::Transform>(MakeTransform({2.0f, 0.5f, 0.0f}));
    sphere.set<engine::PrimitiveRenderer>(engine::PrimitiveRenderer{
        .kind = PrimitiveKind3d::Sphere,
        .arg0 = 12u,
        .arg1 = 6u,
        .material = material,
    });
    sphere.add<engine::StaticRender>();

    // Formen: gefuelltes Rechteck und Linie, beide als statische Form-Meshes.
    auto plate = scene.createEntity("Plate");
    plate.set<scene::Transform>(MakeTransform({0.0f, -0.5f, -3.0f}));
    plate.set<engine::ShapeRenderer>(
        engine::ShapeRenderer::rectangle(Rectangle{-1.0f, -1.0f, 2.0f, 2.0f}, material));
    plate.add<engine::StaticRender>();

    auto border = scene.createEntity("Border");
    border.set<scene::Transform>(MakeTransform({0.0f, -0.5f, 3.0f}));
    border.set<engine::ShapeRenderer>(engine::ShapeRenderer::polyline(
        std::vector<vec2>{vec2(-1.0f, -1.0f), vec2(1.0f, -1.0f), vec2(1.0f, 1.0f),
                          vec2(-1.0f, 1.0f)},
        style, true, material));
    border.add<engine::StaticRender>();

    // Eigenes Mesh-Asset.
    auto customMesh = std::make_shared<Mesh>(MakeTriangleMesh());
    auto custom = scene.createEntity("CustomMesh");
    custom.set<scene::Transform>(MakeTransform({4.0f, 0.0f, 0.0f}));
    custom.set<engine::MeshRenderer>(engine::MeshRenderer{
        .mesh = customMesh,
        .material = material,
    });
    custom.add<engine::StaticRender>();

    const Render3dSettings settings = MakeShapeSettings();

    graph.beginFrame(settings);
    renderSystem.onRender(scene, graph);
    graph.endFrame();
    const Render3dStats first = GetLastRender3dStats();
    const auto ranges = GetRender3dDrawRanges();

    // Sechs Instanzen, funf Mesh/Material-Paare: Primitive, Formen und eigenes
    // Mesh laufen getrennt, gleiche Art und gleiche Beschreibung verschmelzen.
    CHECK(first.instances == 6u);
    CHECK(ranges.size() == 5u);
    CHECK(first.geometryPoolMeshes == 5u);
    CHECK(renderSystem.extractSystem().groupCount() == ranges.size());

    std::set<std::string> meshNames;
    for (const DrawRangeInfo3d& range : ranges) {
        REQUIRE(range.mesh != nullptr);
        meshNames.insert(range.mesh->getName());
        CHECK(range.group != kNoDrawGroup3d);
        CHECK(range.indexCount > 0u);
        CHECK(range.instanceCount > 0u);
        CHECK(range.meshId.isValid());
        CHECK(range.materialId.isValid());

        // Der Inhalt der Gruppe reacht bis in den Renderer durch: Primitive,
        // Form und eigenes Mesh-Asset bleiben unterscheidbar.
        const std::string name = range.mesh->getName();
        if (name == "Cube" || name == "Sphere") {
            CHECK(range.contentKind == RenderContentKind::Primitive);
        }
        if (name == "polyline segments") {
            CHECK(range.contentKind == RenderContentKind::Line);
        }
        if (name == "rectangle") {
            CHECK(range.contentKind == RenderContentKind::Shape);
        }
        if (name == "custom triangle") {
            CHECK(range.contentKind == RenderContentKind::MeshAsset);
        }
    }

    CHECK(meshNames == std::set<std::string>{"Cube", "Sphere", "polyline segments", "rectangle",
                                             "custom triangle"});

    for (const DrawRangeInfo3d& range : ranges) {
        if (range.mesh->getName() == "Cube") {
            // Beide Wuerfel in einer Gruppe, auf derselben Pool-Range des
            // Primitive-Caches.
            CHECK(range.instanceCount == 2u);
            CHECK(range.mesh == &GetPrimitiveMesh3d(PrimitiveKind3d::Cube));
        }
        if (range.mesh->getName() == "Sphere") {
            CHECK(range.instanceCount == 1u);
            CHECK(range.mesh == &GetPrimitiveMesh3d(PrimitiveKind3d::Sphere, 12u, 6u));
        }
        if (range.mesh->getName() == "polyline segments") {
            CHECK(range.mesh->getIndices().size() == range.indexCount);
        }
        if (range.mesh->getName() == "custom triangle") {
            CHECK(range.mesh == customMesh.get());
        }
    }

    // Unveraenderte Szene: kein neues Pool-Mesh, kein Neuaufbau, mehr Cache-Treffer.
    graph.beginFrame(settings);
    renderSystem.onRender(scene, graph);
    graph.endFrame();
    const Render3dStats second = GetLastRender3dStats();

    CHECK(second.geometryPoolMeshes == first.geometryPoolMeshes);
    CHECK(second.geometryPoolRebuilds == first.geometryPoolRebuilds);
    CHECK(second.geometryPoolAppends == first.geometryPoolAppends);
    // Der zweite Frame trifft den Frame-Layout-Cache und laesst den
    // Geometrie-Pool ganz unberuehrt.
    CHECK(second.frameLayoutCacheHits > first.frameLayoutCacheHits);
    CHECK(second.instances == first.instances);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("RenderSystem haelt Draw-Gruppen ueber Szenenwechsel stabil",
          "[engine][rendersystem][groups]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl draw group test";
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

    scene::Scene scene("GroupStability");
    engine::FrameGraph graph;
    engine::RenderSystem renderSystem;

    auto materialA = std::make_shared<Material>();
    materialA->setAlbedo(Color{220, 80, 80, 255});
    auto materialB = std::make_shared<Material>();
    materialB->setAlbedo(Color{80, 120, 220, 255});

    LineStyle style;
    style.width = 0.25f;

    const Rectangle plate{0.0f, 0.0f, 1.0f, 1.0f};

    auto makePlate = [&](const char* name, vec3 position) {
        auto entity = scene.createEntity(name);
        entity.set<scene::Transform>(MakeTransform(position));
        entity.set<engine::ShapeRenderer>(engine::ShapeRenderer::rectangle(plate, materialA));
        entity.add<engine::StaticRender>();
        return entity;
    };

    auto plateOne = makePlate("PlateOne", {0.0f, 0.0f, 0.0f});
    auto plateTwo = makePlate("PlateTwo", {2.0f, 0.0f, 0.0f});

    auto circleEntity = scene.createEntity("Circle");
    circleEntity.set<scene::Transform>(MakeTransform({0.0f, 2.0f, 0.0f}));
    circleEntity.set<engine::ShapeRenderer>(engine::ShapeRenderer::circle(vec2(0.0f), 1.0f, 16, materialB));
    circleEntity.add<engine::StaticRender>();

    auto lineEntity = scene.createEntity("Line");
    lineEntity.set<scene::Transform>(MakeTransform({0.0f, -2.0f, 0.0f}));
    lineEntity.set<engine::ShapeRenderer>(
        engine::ShapeRenderer::line(vec2(-2.0f, 0.0f), vec2(2.0f, 0.0f), style, materialA));
    lineEntity.add<engine::StaticRender>();

    const Render3dSettings settings = MakeShapeSettings();

    auto renderFrame = [&]() {
        graph.beginFrame(settings);
        renderSystem.onRender(scene, graph);
        graph.endFrame();
        return GetLastRender3dStats();
    };

    // Meshname -> Draw-Gruppe dieses Frames.
    auto groupOfMesh = []() {
        std::map<std::string, u32> groups;
        for (const DrawRangeInfo3d& range : GetRender3dDrawRanges()) {
            REQUIRE(range.mesh != nullptr);
            groups[range.mesh->getName()] = range.group;
        }
        return groups;
    };

    const Render3dStats first = renderFrame();
    const std::map<std::string, u32> firstGroups = groupOfMesh();

    // Drei Mesh/Material-Paare: Platte (zwei Instanzen), Kreis, Linie.
    CHECK(firstGroups.size() == 3u);
    CHECK(first.instances == 4u);
    CHECK(firstGroups.at("rectangle") != kNoDrawGroup3d);
    CHECK(firstGroups.at("circle") != firstGroups.at("rectangle"));
    CHECK(firstGroups.at("line segments") != firstGroups.at("circle"));

    auto plateRange = [](const std::vector<DrawRangeInfo3d>& ranges) -> const DrawRangeInfo3d* {
        for (const DrawRangeInfo3d& range : ranges) {
            if (range.mesh != nullptr && range.mesh->getName() == "rectangle") return &range;
        }
        return nullptr;
    };

    const auto firstRanges = GetRender3dDrawRanges();
    const DrawRangeInfo3d* firstPlate = plateRange(firstRanges);
    REQUIRE(firstPlate != nullptr);
    CHECK(firstPlate->instanceCount == 2u);

    // Szenenwechsel: eine Platte verschwindet, eine andere kommt. Die Gruppen der
    // uebrigen Paare bleiben, die Platten bleiben in einer Gruppe.
    plateTwo.destruct();
    auto plateThree = makePlate("PlateThree", {-2.0f, 0.0f, 0.0f});

    const Render3dStats second = renderFrame();
    const std::map<std::string, u32> secondGroups = groupOfMesh();

    CHECK(secondGroups == firstGroups);
    CHECK(second.instances == 4u);
    const auto secondRanges = GetRender3dDrawRanges();
    const DrawRangeInfo3d* secondPlate = plateRange(secondRanges);
    REQUIRE(secondPlate != nullptr);
    CHECK(secondPlate->instanceCount == 2u);
    CHECK(secondPlate->group == firstPlate->group);

    // Neues Paar: neue Gruppe, die bestehenden Gruppen behalten ihre Nummern.
    auto ellipseEntity = scene.createEntity("Ellipse");
    ellipseEntity.set<scene::Transform>(MakeTransform({3.0f, 2.0f, 0.0f}));
    ellipseEntity.set<engine::ShapeRenderer>(
        engine::ShapeRenderer::ellipse(vec2(0.0f), 1.5f, 0.8f, 30.0f, 24, materialB));
    ellipseEntity.add<engine::StaticRender>();

    const Render3dStats third = renderFrame();
    const std::map<std::string, u32> thirdGroups = groupOfMesh();

    CHECK(thirdGroups.size() == 4u);
    CHECK(thirdGroups.at("rectangle") == firstGroups.at("rectangle"));
    CHECK(thirdGroups.at("circle") == firstGroups.at("circle"));
    CHECK(thirdGroups.at("line segments") == firstGroups.at("line segments"));
    CHECK(thirdGroups.at("ellipse") != firstGroups.at("rectangle"));
    CHECK(third.instances == 5u);

    // Mehrere Frames ohne Aenderung: keine neuen Gruppen, keine neuen Pool-Meshes.
    const std::size_t poolMeshes = third.geometryPoolMeshes;
    for (int frame = 0; frame < 3; ++frame) {
        const Render3dStats stable = renderFrame();
        CHECK(groupOfMesh() == thirdGroups);
        CHECK(stable.geometryPoolMeshes == poolMeshes);
        CHECK(renderSystem.extractSystem().groupCount() == 4u);
    }

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("Draw-Gruppen tragen den Inhalt ihrer Geometrie",
          "[engine][rendersystem][contentkind]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl content kind test";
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

    scene::Scene scene("ContentKind");
    engine::FrameGraph graph;
    engine::RenderSystem renderSystem;

    auto material = std::make_shared<Material>();
    material->setAlbedo(Color{200, 200, 210, 255});

    auto cube = scene.createEntity("Cube");
    cube.set<scene::Transform>(MakeTransform({-3.0f, 0.0f, 0.0f}));
    cube.set<engine::PrimitiveRenderer>(
        engine::PrimitiveRenderer{.kind = PrimitiveKind3d::Cube, .material = material});
    cube.add<engine::StaticRender>();

    auto plate = scene.createEntity("Plate");
    plate.set<scene::Transform>(MakeTransform({0.0f, 0.0f, 0.0f}));
    plate.set<engine::ShapeRenderer>(
        engine::ShapeRenderer::rectangle(Rectangle{0.0f, 0.0f, 1.0f, 1.0f}, material));
    plate.add<engine::StaticRender>();

    auto custom = scene.createEntity("Custom");
    custom.set<scene::Transform>(MakeTransform({3.0f, 0.0f, 0.0f}));
    custom.set<engine::MeshRenderer>(
        engine::MeshRenderer{.mesh = std::make_shared<Mesh>(MakeTriangleMesh()),
                             .material = material});
    custom.add<engine::StaticRender>();

    auto font = std::make_shared<Font3d>(Font3d::FromMemory(GetDefaultFontData()));
    REQUIRE(font->isValid());

    auto label = scene.createEntity("Label");
    label.set<scene::Transform>(MakeTransform({0.0f, 2.0f, 0.0f}));
    label.set<engine::Text3d>(engine::Text3d{
        .font = font,
        .text = "Inhalt",
        .size = 1.0f,
        .depth = 0.2f,
        .quality = MeshQuality::Low,
        .material = material,
        .visible = true,
    });
    label.add<engine::StaticRender>();

    const Render3dSettings settings = MakeShapeSettings();
    graph.beginFrame(settings);
    renderSystem.onRender(scene, graph);
    graph.endFrame();

    const auto kindSet = [](const std::vector<RenderContentKind>& kinds) {
        std::set<int> result;
        for (const RenderContentKind kind : kinds) result.insert(static_cast<int>(kind));
        return result;
    };

    // Engine-seitige Gruppen: Primitive, Form und Mesh-Asset.
    std::vector<RenderContentKind> engineKinds;
    for (const engine::DrawGroup& group : renderSystem.extractSystem().drawGroups()) {
        engineKinds.push_back(group.kind);
    }
    CHECK(engineKinds.size() == 3u);
    CHECK(kindSet(engineKinds) ==
          std::set<int>{static_cast<int>(RenderContentKind::Primitive),
                        static_cast<int>(RenderContentKind::Shape),
                        static_cast<int>(RenderContentKind::MeshAsset)});

    // Die Draw-Bereiche des Renderers tragen denselben Inhalt, dazu den Text.
    std::vector<RenderContentKind> rangeKinds;
    for (const DrawRangeInfo3d& range : GetRender3dDrawRanges()) {
        rangeKinds.push_back(range.contentKind);
        CHECK(range.indexCount > 0u);
        CHECK(range.instanceCount == 1u);
    }
    CHECK(rangeKinds.size() == 4u);
    CHECK(kindSet(rangeKinds) ==
          std::set<int>{static_cast<int>(RenderContentKind::Primitive),
                        static_cast<int>(RenderContentKind::Shape),
                        static_cast<int>(RenderContentKind::MeshAsset),
                        static_cast<int>(RenderContentKind::Text)});

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("RenderSystem zeichnet eine Kachelebene als ein persistentes Mesh",
          "[engine][rendersystem][tilemap]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl tilemap test";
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

    scene::Scene scene("Tilemap");
    engine::FrameGraph graph;
    engine::RenderSystem renderSystem;

    // Albedo-Textur der Ebene: 4x4 Pixel, vier 2x2-Quellen.
    const std::vector<u8> pixels(4 * 4 * 4, 200);
    Image albedo(4, 4, ImageFormat::Rgba, std::span<const u8>(pixels));
    REQUIRE_FALSE(albedo.isEmpty());

    auto material = std::make_shared<Material>();
    material->setAlbedo(albedo);

    const std::vector<Rectangle> sources{
        Rectangle{0.0f, 0.0f, 2.0f, 2.0f},  Rectangle{2.0f, 0.0f, 2.0f, 2.0f},
        Rectangle{0.0f, 2.0f, 2.0f, 2.0f},  Rectangle{2.0f, 2.0f, 2.0f, 2.0f},
    };

    const std::vector<ShapeTile> tiles =
        MakeShapeTiles(vec2(-1.0f, -1.0f), vec2(1.0f, 1.0f), 2, 2, sources, vec2(4.0f, 4.0f));
    REQUIRE(tiles.size() == 4u);

    auto first = scene.createEntity("Tiles A");
    first.set<scene::Transform>(MakeTransform({-2.0f, 0.0f, 0.0f}));
    first.set<engine::ShapeRenderer>(engine::ShapeRenderer::tilemap(tiles, material));
    first.add<engine::StaticRender>();

    auto second = scene.createEntity("Tiles B");
    second.set<scene::Transform>(MakeTransform({2.0f, 0.0f, 0.0f}));
    second.set<engine::ShapeRenderer>(engine::ShapeRenderer::tilemap(tiles, material));
    second.add<engine::StaticRender>();

    const Render3dSettings settings = MakeShapeSettings();
    graph.beginFrame(settings);
    renderSystem.onRender(scene, graph);
    graph.endFrame();

    const Render3dStats firstFrame = GetLastRender3dStats();

    // Eine Kachelebene, zwei Instanzen: ein Mesh im Pool, eine Draw-Gruppe.
    CHECK(firstFrame.instances == 2u);
    CHECK(firstFrame.geometryPoolMeshes == 1u);
    CHECK(renderSystem.extractSystem().staticEntityCount() == 2u);
    CHECK(renderSystem.extractSystem().groupCount() == 1u);
    CHECK(renderSystem.getBatch3d().getInstanceCount() == 0u);

    const auto& groups = renderSystem.extractSystem().drawGroups();
    REQUIRE(groups.size() == 1u);
    CHECK(groups[0].kind == RenderContentKind::Textured);
    CHECK(groups[0].instanceCount == 2u);

    const std::vector<DrawRangeInfo3d> ranges = GetRender3dDrawRanges();
    REQUIRE(ranges.size() == 1u);
    CHECK(ranges[0].contentKind == RenderContentKind::Textured);
    CHECK(ranges[0].instanceCount == 2u);
    // Vier Kacheln mit je vier Vertex- und sechs Index-Elementen.
    CHECK(ranges[0].indexCount == 24u);

    // Unveraenderte Frames bauen weder den Pool noch das Frame-Layout neu auf.
    std::size_t expectedHits = firstFrame.frameLayoutCacheHits;
    for (int frame = 0; frame < 3; ++frame) {
        graph.beginFrame(settings);
        renderSystem.onRender(scene, graph);
        graph.endFrame();

        const Render3dStats stable = GetLastRender3dStats();
        CHECK(stable.instances == 2u);
        CHECK(stable.geometryPoolMeshes == 1u);
        CHECK(stable.geometryPoolAppends == firstFrame.geometryPoolAppends);
        CHECK(stable.geometryPoolUpdates == firstFrame.geometryPoolUpdates);
        CHECK(stable.geometryPoolRebuilds == firstFrame.geometryPoolRebuilds);

        // Der Frame-Layout-Treffer zaehlt pro Frame hoch, der Pool bleibt unveraendert.
        ++expectedHits;
        CHECK(stable.frameLayoutCacheHits >= expectedHits);
    }

    // Eine zusaetzliche Kachel ist eine neue Beschreibung: ein neues Mesh im Pool,
    // die alte Ebene bleibt in der Karenzzeit erhalten.
    std::vector<ShapeTile> extended = tiles;
    extended.push_back(
        ShapeTile{Rectangle{1.0f, -1.0f, 1.0f, 1.0f}, vec2(0.5f, 0.5f), vec2(1.0f, 1.0f)});
    first.set<engine::ShapeRenderer>(engine::ShapeRenderer::tilemap(extended, material));

    graph.beginFrame(settings);
    renderSystem.onRender(scene, graph);
    graph.endFrame();

    const Render3dStats changed = GetLastRender3dStats();
    CHECK(changed.instances == 2u);
    CHECK(changed.geometryPoolMeshes == 2u);
    CHECK(changed.geometryPoolAppends == firstFrame.geometryPoolAppends + 1u);
    CHECK(changed.geometryPoolRebuilds == firstFrame.geometryPoolRebuilds);
    CHECK(renderSystem.extractSystem().groupCount() == 2u);

    std::set<int> kinds;
    for (const DrawRangeInfo3d& range : GetRender3dDrawRanges()) {
        kinds.insert(static_cast<int>(range.contentKind));
        CHECK(range.instanceCount == 1u);
    }
    CHECK(kinds == std::set<int>{static_cast<int>(RenderContentKind::Textured)});

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("RenderSystem zeichnet ein Farb-Raster als persistentes Mesh",
          "[engine][rendersystem][raster]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl raster test";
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

    scene::Scene scene("Raster");
    engine::FrameGraph graph;
    engine::RenderSystem renderSystem;

    const std::vector<Color> pixels{
        RED, RED, BLANK,
        BLUE, GREEN, GREEN,
    };

    auto first = scene.createEntity("Raster A");
    first.set<scene::Transform>(MakeTransform({-1.0f, 0.0f, 0.0f}));
    first.set<engine::ShapeRenderer>(engine::ShapeRenderer::raster(
        std::span<const Color>(pixels), 3, 2, vec2(0.0f), 1.0f));
    first.add<engine::StaticRender>();

    auto second = scene.createEntity("Raster B");
    second.set<scene::Transform>(MakeTransform({1.0f, 0.0f, 0.0f}));
    second.set<engine::ShapeRenderer>(engine::ShapeRenderer::raster(
        std::span<const Color>(pixels), 3, 2, vec2(0.0f), 1.0f));
    second.add<engine::StaticRender>();

    const Render3dSettings settings = MakeShapeSettings();
    graph.beginFrame(settings);
    renderSystem.onRender(scene, graph);
    graph.endFrame();

    const Render3dStats firstFrame = GetLastRender3dStats();

    // Ein Raster, zwei Instanzen: ein Mesh im Pool, eine Draw-Gruppe.
    CHECK(firstFrame.instances == 2u);
    CHECK(firstFrame.geometryPoolMeshes == 1u);
    CHECK(renderSystem.extractSystem().staticEntityCount() == 2u);
    CHECK(renderSystem.extractSystem().groupCount() == 1u);
    CHECK(renderSystem.extractSystem().shapeMeshCacheSize() == 1u);

    const auto& groups = renderSystem.extractSystem().drawGroups();
    REQUIRE(groups.size() == 1u);
    CHECK(groups[0].kind == RenderContentKind::Shape);
    CHECK(groups[0].instanceCount == 2u);

    const std::vector<DrawRangeInfo3d> ranges = GetRender3dDrawRanges();
    REQUIRE(ranges.size() == 1u);
    CHECK(ranges[0].contentKind == RenderContentKind::Shape);
    CHECK(ranges[0].instanceCount == 2u);
    // Zeile 0: ein roter Lauf; Zeile 1: blau und gruen-gruen, also drei Laeufe mit
    // je vier Vertex- und sechs Index-Elementen.
    CHECK(ranges[0].indexCount == 18u);

    // Unveraenderte Frames laden weder das Mesh noch die Instanzen neu.
    graph.beginFrame(settings);
    renderSystem.onRender(scene, graph);
    graph.endFrame();

    const Render3dStats stable = GetLastRender3dStats();
    CHECK(stable.geometryPoolMeshes == 1u);
    CHECK(stable.geometryPoolAppends == firstFrame.geometryPoolAppends);
    CHECK(stable.geometryPoolUpdates == firstFrame.geometryPoolUpdates);
    CHECK(stable.geometryPoolRebuilds == firstFrame.geometryPoolRebuilds);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("Duenne Linien laufen im 3D-Pfad als Linienlisten",
          "[engine][rendersystem][lines][thin]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl thin line test";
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

    scene::Scene scene("ThinLines");
    engine::FrameGraph graph;
    engine::RenderSystem renderSystem;

    auto material = std::make_shared<Material>();
    material->setAlbedo(Color{180, 200, 220, 255});
    // Duenne Linien sollen in die Tiefenkarte nur, wenn das Material es erlaubt.
    material->setCastsShadow(false);

    auto solidMaterial = std::make_shared<Material>();
    solidMaterial->setAlbedo(Color{220, 180, 160, 255});
    solidMaterial->setCastsShadow(true);

    LineStyle thin;
    thin.width = 0.5f;

    LineStyle thick;
    thick.width = 4.0f;
    thick.join  = LineJoin::Round;

    auto lineEntity = scene.createEntity("ThinLine");
    lineEntity.set<scene::Transform>(MakeTransform({-3.0f, 0.0f, 0.0f}));
    lineEntity.set<engine::ShapeRenderer>(
        engine::ShapeRenderer::line(vec2(-2.0f, 0.0f), vec2(2.0f, 0.0f), thin, material));
    lineEntity.add<engine::StaticRender>();

    auto borderEntity = scene.createEntity("ThickBorder");
    borderEntity.set<scene::Transform>(MakeTransform({0.0f, -2.0f, 0.0f}));
    borderEntity.set<engine::ShapeRenderer>(engine::ShapeRenderer::polyline(
        std::vector<vec2>{vec2(-1.0f, -1.0f), vec2(1.0f, -1.0f), vec2(1.0f, 1.0f),
                          vec2(-1.0f, 1.0f)},
        thick, true, solidMaterial));
    borderEntity.add<engine::StaticRender>();

    auto curveEntity = scene.createEntity("ThinCurve");
    curveEntity.set<scene::Transform>(MakeTransform({3.0f, 1.0f, 0.0f}));
    curveEntity.set<engine::ShapeRenderer>(engine::ShapeRenderer::splineStroke(
        std::vector<vec2>{vec2(-2.0f, 0.0f), vec2(-1.0f, 2.0f), vec2(1.0f, -2.0f), vec2(2.0f, 0.0f)},
        thin, true, 8, material));
    curveEntity.add<engine::StaticRender>();

    const Render3dSettings settings = MakeShapeSettings();
    graph.beginFrame(settings);
    renderSystem.onRender(scene, graph);
    graph.endFrame();

    const Render3dStats stats = GetLastRender3dStats();
    CHECK(stats.instances == 3u);
    CHECK(stats.geometryPoolMeshes == 3u);
    CHECK(renderSystem.extractSystem().groupCount() == 3u);

    // Engine-Gruppen: duenne Linie und duenner Splinezug sind Linien, die dicke
    // Polylinie bleibt ein Maschenband.
    std::set<int> engineKinds;
    for (const engine::DrawGroup& group : renderSystem.extractSystem().drawGroups()) {
        engineKinds.insert(static_cast<int>(group.kind));
    }
    CHECK(engineKinds == std::set<int>{static_cast<int>(RenderContentKind::Line),
                                       static_cast<int>(RenderContentKind::Shape)});

    const std::vector<DrawRangeInfo3d> ranges = GetRender3dDrawRanges();
    REQUIRE(ranges.size() == 3u);

    // Die Linien-Gruppen stehen am Ende der Kommandoliste: der Bindless-Pfad zeichnet
    // sie in einem zweiten Aufruf mit GL_LINES.
    std::size_t lineRanges = 0;
    for (std::size_t index = 0; index < ranges.size(); ++index) {
        const DrawRangeInfo3d& range = ranges[index];
        const bool isLine = range.contentKind == RenderContentKind::Line;
        if (isLine) ++lineRanges;

        CHECK(range.indexCount == range.mesh->getIndices().size());
        if (isLine) {
            // Ein Linienzug besteht aus Segmentpaaren: gerade Indexzahl, keine
            // Dreiecke, und nie mehr Indizes als Segmente moeglich sind.
            CHECK(range.indexCount % 2u == 0u);
            CHECK(range.indexCount >= 2u);
            CHECK(range.indexCount <= range.mesh->getVertices().size() * 2u);

            // Diagnose: Linien-Gruppen werden mit GL_LINES gezeichnet und folgen
            // der Schatten-Einstellung ihres Materials.
            CHECK(range.drawMode == RenderDrawMode3d::Lines);
            CHECK_FALSE(range.castsShadow);
        } else {
            CHECK(range.indexCount % 3u == 0u);
            CHECK(range.drawMode == RenderDrawMode3d::Triangles);
            CHECK(range.castsShadow);
        }

        if (range.mesh->getName() == "line segments") {
            CHECK(range.mesh->getVertices().size() == 2u);
            CHECK(range.indexCount == 2u);
            CHECK(isLine);
        }
        if (range.mesh->getName() == "polyline") {
            CHECK(range.contentKind == RenderContentKind::Shape);
            CHECK_FALSE(isLine);
        }
        if (range.mesh->getName() == "spline segments") {
            CHECK(range.mesh->getVertices().size() > 4u);
            CHECK(isLine);
        }

        if (index > 0) {
            // Nach der ersten Linie darf keine Flaeche mehr folgen.
            const bool previousWasLine = ranges[index - 1].contentKind == RenderContentKind::Line;
            if (previousWasLine) CHECK(isLine);
        }
    }
    CHECK(lineRanges == 2u);

    DestroyMainWindow();
    Terminate();
}
