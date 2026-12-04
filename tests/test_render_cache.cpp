#include <catch_amalgamated.hpp>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

#include <sgl/Material.hpp>
#include <sgl/Render2d.hpp>
#include <sgl/Render3d.hpp>
#include <sgl/Window.hpp>
#include <sgl/engine/RenderSystem.hpp>
#include <sgl/scene/Scene.hpp>

using namespace sgl;

namespace {

Mesh MakeTestMesh() {
    Mesh mesh;
    mesh.setName("render_cache_test_mesh");

    std::vector<MeshVertex> vertices;
    vertices.reserve(3);

    const vec3 positions[3] = {
        vec3(-0.5f, -0.5f, 0.0f),
        vec3(0.5f, -0.5f, 0.0f),
        vec3(0.0f, 0.5f, 0.0f),
    };

    for (const vec3& position : positions) {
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

scene::Transform MakeTransform(const vec3 position) {
    scene::Transform transform;
    transform.position = position;
    return transform;
}

// Mesh mit unterschiedlicher Groesse: der Szenenwechsel erzeugt Ranges
// unterschiedlicher Laenge im Geometrie-Pool.
Mesh MakeVariantMesh(const int index) {
    Mesh mesh;
    mesh.setName("churn_mesh_" + std::to_string(index));

    const std::size_t vertexCount = 3u + static_cast<std::size_t>(index % 17u);
    std::vector<MeshVertex> vertices;
    vertices.reserve(vertexCount);
    for (std::size_t i = 0; i < vertexCount; ++i) {
        MeshVertex vertex;
        vertex.setPosition(vec3(static_cast<f32>(i) * 0.1f, 0.0f, 0.0f));
        vertex.setNormal(vec3(0.0f, 0.0f, 1.0f));
        vertex.setUv(vec2(0.0f, 0.0f));
        vertex.setTangent(vec4(1.0f, 0.0f, 0.0f, 1.0f));
        vertices.push_back(vertex);
    }

    std::vector<u32> indices;
    indices.reserve((vertexCount - 2u) * 3u);
    for (std::size_t i = 1; i + 1 < vertexCount; ++i) {
        indices.push_back(0u);
        indices.push_back(static_cast<u32>(i));
        indices.push_back(static_cast<u32>(i + 1u));
    }

    mesh.setVertices(std::move(vertices));
    mesh.setIndices(std::move(indices));
    return mesh;
}

// Gleichmaessig grosse Meshes fuer den Compaction-Test: der Pool sammelt toten
// Raum, bleibt aber deutlich unter der Fragmentierungsregel.
Mesh MakeChurnMesh(const int index) {
    Mesh mesh;
    mesh.setName("compaction_mesh_" + std::to_string(index));

    constexpr std::size_t kVertexCount = 34u;

    std::vector<MeshVertex> vertices;
    vertices.reserve(kVertexCount);
    for (std::size_t i = 0; i < kVertexCount; ++i) {
        MeshVertex vertex;
        vertex.setPosition(vec3(static_cast<f32>(i) * 0.1f, static_cast<f32>(index) * 0.5f, 0.0f));
        vertex.setNormal(vec3(0.0f, 0.0f, 1.0f));
        vertex.setUv(vec2(0.0f, 0.0f));
        vertex.setTangent(vec4(1.0f, 0.0f, 0.0f, 1.0f));
        vertices.push_back(vertex);
    }

    std::vector<u32> indices;
    indices.reserve((kVertexCount - 2u) * 3u);
    for (std::size_t i = 1; i + 1 < kVertexCount; ++i) {
        indices.push_back(0u);
        indices.push_back(static_cast<u32>(i));
        indices.push_back(static_cast<u32>(i + 1u));
    }

    mesh.setVertices(std::move(vertices));
    mesh.setIndices(std::move(indices));
    return mesh;
}

Render3dSettings MakeTestSettings() {    Render3dSettings settings;
    settings.camera.position = vec3(0.0f, 0.0f, 3.0f);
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

TEST_CASE("Render3d haelt Geometrie persistent und aendert nur Instanzen",
          "[render3d][cache][persistent]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl render cache test";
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

    const Mesh mesh = MakeTestMesh();
    const Render3dSettings settings = MakeTestSettings();

    Batch3d firstBatch;
    BeginBatch3d(&firstBatch);
    DrawMesh(mesh, mat4(1.0f));
    EndBatch3d();

    BeginFrame3d(settings);
    SubmitBatch3d(firstBatch);
    EndFrame3d();
    const Render3dStats first = GetLastRender3dStats();

    Batch3d secondBatch;
    BeginBatch3d(&secondBatch);
    DrawMesh(mesh, glm::translate(mat4(1.0f), vec3(1.0f, 0.0f, 0.0f)));
    EndBatch3d();

    BeginFrame3d(settings);
    SubmitBatch3d(secondBatch);
    EndFrame3d();
    const Render3dStats second = GetLastRender3dStats();

    CHECK(first.geometryPoolRebuilds == 1u);
    CHECK(second.geometryPoolRebuilds == 1u);
    CHECK(second.geometryPoolCacheHits > first.geometryPoolCacheHits);

    // Die neue Transform-Matrix erreicht die GPU, aber nur als Einzel-Upload:
    // der Instanzblock bleibt erhalten.
    CHECK(second.instanceUploads == first.instanceUploads);
    CHECK(second.instanceSlotUploads == first.instanceSlotUploads + 1u);

DestroyMainWindow();
    Terminate();
}

TEST_CASE("Render3d invalidiert nur Materialdaten bei Material-Aenderung",
          "[render3d][cache][material]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl material cache test";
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

    const Mesh mesh = MakeTestMesh();
    Material material;
    material.setAlbedo(Color{220, 40, 40, 255});
    material.setRoughness(0.7f);

    const Render3dSettings settings = MakeTestSettings();

    Batch3d firstBatch;
    BeginBatch3d(&firstBatch);
    DrawMesh(mesh, mat4(1.0f), material);
    EndBatch3d();

    BeginFrame3d(settings);
    SubmitBatch3d(firstBatch);
    EndFrame3d();
    const Render3dStats first = GetLastRender3dStats();

    material.setAlbedo(Color{40, 80, 220, 255});

    Batch3d secondBatch;
    BeginBatch3d(&secondBatch);
    DrawMesh(mesh, mat4(1.0f), material);
    EndBatch3d();

    BeginFrame3d(settings);
    SubmitBatch3d(secondBatch);
    EndFrame3d();
    const Render3dStats second = GetLastRender3dStats();

    CHECK(second.geometryPoolRebuilds == first.geometryPoolRebuilds);
    CHECK(second.geometryPoolCacheHits > first.geometryPoolCacheHits);
    CHECK(second.materialUploads > first.materialUploads);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("Render3d haelt Geometrie bei statischem und dynamischem Batch",
          "[render3d][cache][staticbatch]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl static batch test";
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

    const Mesh mesh = MakeTestMesh();
    Material material;
    material.setAlbedo(Color{200, 200, 200, 255});

    const Render3dSettings settings = MakeTestSettings();

    Batch3d staticBatch;
    staticBatch.addInstance(mesh, mat4(1.0f), &material);

    BeginFrame3d(settings);
    SubmitBatch3d(staticBatch);
    EndFrame3d();
    const Render3dStats first = GetLastRender3dStats();

    Batch3d dynamicBatch;
    dynamicBatch.addInstance(mesh, glm::translate(mat4(1.0f), vec3(2.0f, 0.0f, 0.0f)), &material);

    BeginFrame3d(settings);
    SubmitBatch3d(staticBatch);
    SubmitBatch3d(dynamicBatch);
    EndFrame3d();
    const Render3dStats second = GetLastRender3dStats();

    CHECK(second.geometryPoolRebuilds == first.geometryPoolRebuilds);
    CHECK(second.geometryPoolCacheHits > first.geometryPoolCacheHits);
    CHECK(second.geometryPoolMeshes == first.geometryPoolMeshes);
    CHECK(second.instanceUploads > first.instanceUploads);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("Render3d cacht das Batch-Layout unveraenderter Batches",
          "[render3d][cache][batchlayout]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl batch layout test";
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

    const Mesh mesh = MakeTestMesh();
    Material material;
    material.setAlbedo(Color{180, 180, 180, 255});

    const Render3dSettings settings = MakeTestSettings();

    Batch3d staticBatch;
    staticBatch.addInstance(mesh, mat4(1.0f), &material);

    Batch3d firstDynamic;
    firstDynamic.addInstance(mesh, glm::translate(mat4(1.0f), vec3(2.0f, 0.0f, 0.0f)), &material);

    BeginFrame3d(settings);
    SubmitBatch3d(staticBatch);
    SubmitBatch3d(firstDynamic);
    EndFrame3d();
    const Render3dStats first = GetLastRender3dStats();

    Batch3d secondDynamic;
    secondDynamic.addInstance(mesh, glm::translate(mat4(1.0f), vec3(4.0f, 0.0f, 0.0f)), &material);

    BeginFrame3d(settings);
    SubmitBatch3d(staticBatch);
    SubmitBatch3d(secondDynamic);
    EndFrame3d();
    const Render3dStats second = GetLastRender3dStats();

    // Der unveraenderte statische Batch trifft das Layout-Cache, der neue
    // dynamische Batch baut sein Layout neu.
    CHECK(second.batchLayoutCacheHits == first.batchLayoutCacheHits + 1u);
    CHECK(second.batchLayoutRebuilds == first.batchLayoutRebuilds + 1u);
    CHECK(second.geometryPoolRebuilds == first.geometryPoolRebuilds);
    CHECK(second.instances == first.instances);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("Render3d-Cache-Diagnose zeigt Mesh- und Material-Eintraege",
          "[render3d][cache][info]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl cache info test";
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

    const Mesh mesh = MakeTestMesh();
    Material material;
    material.setAlbedo(Color{120, 160, 200, 255});

    const Render3dSettings settings = MakeTestSettings();

    Batch3d batch;
    batch.addInstance(mesh, mat4(1.0f), &material);

    BeginFrame3d(settings);
    SubmitBatch3d(batch);
    EndFrame3d();

    const std::vector<MeshCacheInfo3d> meshInfo = GetRender3dMeshCacheInfo();
    REQUIRE(meshInfo.size() >= 1u);

    const MeshCacheInfo3d* entry = nullptr;
    for (const MeshCacheInfo3d& candidate : meshInfo) {
        if (candidate.mesh == &mesh) entry = &candidate;
    }
    REQUIRE(entry != nullptr);
    CHECK(entry->indexCount == 3u);
    CHECK(entry->revision > 0u);

    const std::vector<MaterialCacheInfo3d> materialInfo = GetRender3dMaterialCacheInfo();
    REQUIRE(materialInfo.size() >= 1u);

    const MaterialCacheInfo3d* materialEntry = nullptr;
    for (const MaterialCacheInfo3d& candidate : materialInfo) {
        if (candidate.material == &material) materialEntry = &candidate;
    }
    REQUIRE(materialEntry != nullptr);
    CHECK(materialEntry->materialId == material.getId());
    CHECK(materialEntry->textureCount >= 1u);

    const u64 meshRevision = entry->revision;

    BeginFrame3d(settings);
    SubmitBatch3d(batch);
    EndFrame3d();

    const std::vector<MeshCacheInfo3d> meshInfoAgain = GetRender3dMeshCacheInfo();
    REQUIRE(meshInfoAgain.size() == meshInfo.size());
    for (const MeshCacheInfo3d& candidate : meshInfoAgain) {
        if (candidate.mesh == &mesh) CHECK(candidate.revision == meshRevision);
    }

    const std::vector<MaterialCacheInfo3d> materialInfoAgain = GetRender3dMaterialCacheInfo();
    REQUIRE(materialInfoAgain.size() == materialInfo.size());

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("Render3d haengt neue Meshes an den Geometrie-Pool an",
          "[render3d][cache][poolgrowth]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl pool growth test";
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

    Mesh staticMesh = MakeTestMesh();
    Mesh dynamicMesh = MakeTestMesh();
    Mesh secondDynamicMesh = MakeTestMesh();

    // Ohne Karenzzeit fallen nicht mehr eingereichte Meshes sofort aus dem Pool.
    Render3dSettings settings = MakeTestSettings();
    settings.meshGraceFrames = 0;

    Batch3d staticBatch;
    staticBatch.addInstance(staticMesh, mat4(1.0f));

    BeginFrame3d(settings);
    SubmitBatch3d(staticBatch);
    EndFrame3d();
    const Render3dStats first = GetLastRender3dStats();

    CHECK(first.geometryPoolRebuilds == 1u);
    CHECK(first.geometryPoolAppends == 0u);
    CHECK(first.geometryPoolMeshes == 1u);

    Batch3d dynamicBatch;
    dynamicBatch.addInstance(dynamicMesh, glm::translate(mat4(1.0f), vec3(2.0f, 0.0f, 0.0f)));

    BeginFrame3d(settings);
    SubmitBatch3d(staticBatch);
    SubmitBatch3d(dynamicBatch);
    EndFrame3d();
    const Render3dStats second = GetLastRender3dStats();

    // Das neue Mesh wird angehaengt, der Pool wird nicht komplett neu aufgebaut.
    CHECK(second.geometryPoolRebuilds == 1u);
    CHECK(second.geometryPoolAppends == 1u);
    CHECK(second.geometryPoolCacheHits == first.geometryPoolCacheHits);
    CHECK(second.geometryPoolMeshes == 2u);

    bool foundStaticMesh = false;
    i32 staticBaseVertex = -1;
    u64 staticRevision = 0;
    for (const MeshCacheInfo3d& candidate : GetRender3dMeshCacheInfo()) {
        if (candidate.mesh != &staticMesh) continue;
        foundStaticMesh = true;
        staticBaseVertex = candidate.baseVertex;
        staticRevision = candidate.revision;
    }
    REQUIRE(foundStaticMesh);

    Batch3d secondDynamicBatch;
    secondDynamicBatch.addInstance(secondDynamicMesh,
                                   glm::translate(mat4(1.0f), vec3(4.0f, 0.0f, 0.0f)));

    BeginFrame3d(settings);
    SubmitBatch3d(staticBatch);
    SubmitBatch3d(secondDynamicBatch);
    EndFrame3d();
    const Render3dStats third = GetLastRender3dStats();

    CHECK(third.geometryPoolRebuilds == 1u);
    CHECK(third.geometryPoolAppends == 2u);

    // Meshes, die nicht mehr eingereicht werden, fallen aus dem Pool; der
    // statische Bereich bleibt unveraendert.
    BeginFrame3d(settings);
    SubmitBatch3d(staticBatch);
    EndFrame3d();
    const Render3dStats fourth = GetLastRender3dStats();

    CHECK(fourth.geometryPoolRebuilds == 1u);
    CHECK(fourth.geometryPoolAppends == 2u);
    CHECK(fourth.geometryPoolCacheHits > third.geometryPoolCacheHits);
    CHECK(fourth.geometryPoolMeshes == 1u);

    bool foundStaticMeshAgain = false;
    for (const MeshCacheInfo3d& candidate : GetRender3dMeshCacheInfo()) {
        if (candidate.mesh != &staticMesh) continue;
        foundStaticMeshAgain = true;
        CHECK(candidate.baseVertex == staticBaseVertex);
        CHECK(candidate.revision == staticRevision);
    }
    REQUIRE(foundStaticMeshAgain);
    // Nur ein Mesh entfernt: die Range des statischen Meshes bleibt, die
    // Pool-Revision steigt nicht, weil nichts neu abgelegt wurde.
    CHECK(fourth.geometryPoolRevision == third.geometryPoolRevision);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("Render3d uebernimmt AssetIds in den GPU-Cache",
          "[render3d][cache][assetids]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl asset id cache test";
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

    AssetRegistry registry;
    const AssetId meshId = registry.add("cached_mesh");
    const AssetId materialId = registry.add("cached_material");
    REQUIRE(meshId.isValid());
    REQUIRE(materialId.isValid());

    const Mesh mesh = MakeTestMesh();
    Material material;
    material.setAlbedo(Color{90, 200, 140, 255});

    const Render3dSettings settings = MakeTestSettings();

    Batch3d batch;
    batch.addInstance(mesh, mat4(1.0f), &material, meshId, materialId);

    BeginFrame3d(settings);
    SubmitBatch3d(batch);
    EndFrame3d();

    bool foundMesh = false;
    for (const MeshCacheInfo3d& info : GetRender3dMeshCacheInfo()) {
        if (info.mesh != &mesh) continue;
        foundMesh = true;
        CHECK(info.assetId == meshId);
    }
    CHECK(foundMesh);

    bool foundMaterial = false;
    for (const MaterialCacheInfo3d& info : GetRender3dMaterialCacheInfo()) {
        if (info.material != &material) continue;
        foundMaterial = true;
        CHECK(info.assetId == materialId);
    }
    CHECK(foundMaterial);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("Engine-DrawGroups entsprechen den Renderer-Gruppen und Mesh-Ranges",
          "[engine][rendersystem][drawgroups]") {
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

    scene::Scene scene("DrawGroupMapping");
    engine::FrameGraph graph;
    engine::RenderSystem renderSystem;

    auto meshA = std::make_shared<Mesh>(MakeTestMesh());
    auto meshB = std::make_shared<Mesh>(MakeTestMesh());
    meshA->setName("group_mesh_a");
    meshB->setName("group_mesh_b");

    auto materialA = std::make_shared<Material>();
    materialA->setAlbedo(Color{220, 60, 60, 255});
    auto materialB = std::make_shared<Material>();
    materialB->setAlbedo(Color{60, 220, 60, 255});

    auto staticFirst = scene.createEntity("StaticFirst");
    staticFirst.set<scene::Transform>(MakeTransform({0.0f, 0.0f, 0.0f}));
    staticFirst.set<engine::MeshRenderer>(engine::MeshRenderer{.mesh = meshA, .material = materialA});
    staticFirst.add<engine::StaticRender>();

    auto staticSecond = scene.createEntity("StaticSecond");
    staticSecond.set<scene::Transform>(MakeTransform({1.0f, 0.0f, 0.0f}));
    staticSecond.set<engine::MeshRenderer>(engine::MeshRenderer{.mesh = meshA, .material = materialA});
    staticSecond.add<engine::StaticRender>();

    auto staticOtherMaterial = scene.createEntity("StaticOtherMaterial");
    staticOtherMaterial.set<scene::Transform>(MakeTransform({2.0f, 0.0f, 0.0f}));
    staticOtherMaterial.set<engine::MeshRenderer>(
        engine::MeshRenderer{.mesh = meshA, .material = materialB});
    staticOtherMaterial.add<engine::StaticRender>();

    auto dynamicSameGroup = scene.createEntity("DynamicSameGroup");
    dynamicSameGroup.set<scene::Transform>(MakeTransform({3.0f, 0.0f, 0.0f}));
    dynamicSameGroup.set<engine::MeshRenderer>(engine::MeshRenderer{.mesh = meshA, .material = materialA});
    dynamicSameGroup.add<engine::DynamicRender>();

    auto dynamicOtherMesh = scene.createEntity("DynamicOtherMesh");
    dynamicOtherMesh.set<scene::Transform>(MakeTransform({4.0f, 0.0f, 0.0f}));
    dynamicOtherMesh.set<engine::MeshRenderer>(engine::MeshRenderer{.mesh = meshB, .material = materialA});
    dynamicOtherMesh.add<engine::DynamicRender>();

    scene.updateTransforms();
    graph.beginFrame(Render3dSettings{});
    renderSystem.onRender(scene, graph);
    graph.endFrame();
    const Render3dStats first = GetLastRender3dStats();

    CHECK(renderSystem.staticMeshCount() == 3u);
    CHECK(renderSystem.dynamicMeshCount() == 2u);

    // Die Engine gruppiert nach Mesh/Material, der Renderer baut genau dieselben
    // Gruppen und legt jede Gruppe auf die Range ihres Meshes.
    CHECK(renderSystem.extractSystem().groupCount() == 3u);
    CHECK(first.batches == 3u);
    CHECK(first.instances == 5u);

    bool foundMeshA = false;
    bool foundMeshB = false;
    i32 baseVertexA = 0;
    i32 baseVertexB = 0;
    u32 vertexCountA = 0;
    u32 vertexCountB = 0;
    AssetId assetIdA{};
    AssetId assetIdB{};

    for (const MeshCacheInfo3d& info : GetRender3dMeshCacheInfo()) {
        if (info.mesh == meshA.get()) {
            foundMeshA = true;
            baseVertexA = info.baseVertex;
            vertexCountA = info.vertexCount;
            assetIdA = info.assetId;
        }
        if (info.mesh == meshB.get()) {
            foundMeshB = true;
            baseVertexB = info.baseVertex;
            vertexCountB = info.vertexCount;
            assetIdB = info.assetId;
        }
    }

    CHECK(foundMeshA);
    CHECK(foundMeshB);
    CHECK(assetIdA.isValid());
    CHECK(assetIdB.isValid());
    CHECK(assetIdA != assetIdB);
    const bool rangesSeparated = baseVertexA + static_cast<i32>(vertexCountA) <= baseVertexB ||
                                 baseVertexB + static_cast<i32>(vertexCountB) <= baseVertexA;
    CHECK(rangesSeparated);

    // Transform-Aenderung: Gruppen und Mesh-Ranges bleiben, nur das Frame-Layout
    // und die Instanzdaten aendern sich.
    dynamicSameGroup.set<scene::Transform>(MakeTransform({5.0f, 0.0f, 0.0f}));
    scene.updateTransforms();
    graph.beginFrame(Render3dSettings{});
    renderSystem.onRender(scene, graph);
    graph.endFrame();
    const Render3dStats second = GetLastRender3dStats();

    CHECK(renderSystem.extractSystem().groupCount() == 3u);
    CHECK(second.batches == 3u);
    CHECK(second.instances == 5u);
    CHECK(second.geometryPoolRebuilds == first.geometryPoolRebuilds);
    CHECK(second.frameLayoutRebuilds > first.frameLayoutRebuilds);

    // Nur die bewegte Instanz laedt nach, die anderen Instanzmatrizen bleiben.
    CHECK(second.instanceUploads == first.instanceUploads);
    CHECK(second.instanceSlotUploads >= first.instanceSlotUploads + 1u);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("Render3d bildet Draw-Gruppen auf GPU-Bereiche ab",
          "[render3d][cache][drawranges]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl draw range test";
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

    scene::Scene scene("DrawRangeMapping");
    engine::FrameGraph graph;
    engine::RenderSystem renderSystem;

    auto meshA = std::make_shared<Mesh>(MakeTestMesh());
    auto meshB = std::make_shared<Mesh>(MakeTestMesh());
    meshA->setName("range_mesh_a");
    meshB->setName("range_mesh_b");

    auto materialA = std::make_shared<Material>();
    materialA->setAlbedo(Color{210, 70, 70, 255});
    auto materialB = std::make_shared<Material>();
    materialB->setAlbedo(Color{70, 210, 70, 255});

    const auto addStatic = [&](const char* name, const Mesh* mesh, const Material* material,
                               vec3 position) {
        auto entity = scene.createEntity(name);
        entity.set<scene::Transform>(MakeTransform(position));
        entity.set<engine::MeshRenderer>(
            engine::MeshRenderer{.mesh = mesh == meshA.get() ? meshA : meshB,
                                 .material = material == materialA.get() ? materialA : materialB});
        entity.add<engine::StaticRender>();
        return entity;
    };

    addStatic("RangeStaticOne", meshA.get(), materialA.get(), vec3(0.0f, 0.0f, 0.0f));
    addStatic("RangeStaticTwo", meshA.get(), materialA.get(), vec3(1.0f, 0.0f, 0.0f));
    addStatic("RangeStaticOtherMaterial", meshA.get(), materialB.get(), vec3(2.0f, 0.0f, 0.0f));

    auto dynamicSameGroup = scene.createEntity("RangeDynamicSameGroup");
    dynamicSameGroup.set<scene::Transform>(MakeTransform({3.0f, 0.0f, 0.0f}));
    dynamicSameGroup.set<engine::MeshRenderer>(engine::MeshRenderer{.mesh = meshA, .material = materialA});
    dynamicSameGroup.add<engine::DynamicRender>();

    auto dynamicOtherMesh = scene.createEntity("RangeDynamicOtherMesh");
    dynamicOtherMesh.set<scene::Transform>(MakeTransform({4.0f, 0.0f, 0.0f}));
    dynamicOtherMesh.set<engine::MeshRenderer>(engine::MeshRenderer{.mesh = meshB, .material = materialA});
    dynamicOtherMesh.add<engine::DynamicRender>();

    scene.updateTransforms();
    graph.beginFrame(Render3dSettings{});
    renderSystem.onRender(scene, graph);
    graph.endFrame();
    const Render3dStats first = GetLastRender3dStats();

    CHECK(renderSystem.extractSystem().groupCount() == 3u);
    CHECK(first.batches == 3u);
    CHECK(first.instances == 5u);

    const std::vector<DrawRangeInfo3d> ranges = GetRender3dDrawRanges();
    CHECK(ranges.size() == first.batches);

    // Jede Gruppe trifft die Range ihres Meshes und einen eigenen Instanzbereich.
    i32 baseVertexA = -1;
    i32 baseVertexB = -1;
    u32 firstIndexA = 0;
    u32 firstIndexB = 0;
    u32 indexCountA = 0;
    u32 indexCountB = 0;
    u32 instancesAWithMaterialA = 0;
    u32 instancesAWithMaterialB = 0;
    u32 instancesB = 0;
    u32 coveredInstances = 0;

    for (const DrawRangeInfo3d& range : ranges) {
        CHECK(range.indexCount > 0u);
        CHECK(range.instanceCount > 0u);
        CHECK(range.meshId.isValid());
        CHECK(range.materialId.isValid());

        coveredInstances += range.instanceCount;

        if (range.mesh == meshA.get()) {
            baseVertexA = range.baseVertex;
            firstIndexA = range.firstIndex;
            indexCountA = range.indexCount;

            if (range.material == materialA.get()) instancesAWithMaterialA += range.instanceCount;
            if (range.material == materialB.get()) instancesAWithMaterialB += range.instanceCount;
        } else if (range.mesh == meshB.get()) {
            baseVertexB = range.baseVertex;
            firstIndexB = range.firstIndex;
            indexCountB = range.indexCount;
            instancesB += range.instanceCount;
        }
    }

    CHECK(coveredInstances == first.instances);
    CHECK(instancesAWithMaterialA == 3u);
    CHECK(instancesAWithMaterialB == 1u);
    CHECK(instancesB == 1u);

    // Die Instanzbereiche der Gruppen decken den Instanzblock lueckenlos ab.
    std::vector<DrawRangeInfo3d> ordered = ranges;
    std::ranges::sort(ordered, [](const DrawRangeInfo3d& a, const DrawRangeInfo3d& b) {
        return a.instanceOffset < b.instanceOffset;
    });

    u32 expectedOffset = 0u;
    bool contiguous = true;
    for (const DrawRangeInfo3d& range : ordered) {
        if (range.instanceOffset != expectedOffset) contiguous = false;
        expectedOffset += range.instanceCount;
    }
    CHECK(contiguous);
    CHECK(expectedOffset == first.instances);

    // Die Ranges stimmen mit dem Geometrie-Pool ueberein.
    bool foundA = false;
    bool foundB = false;
    for (const MeshCacheInfo3d& info : GetRender3dMeshCacheInfo()) {
        if (info.mesh == meshA.get()) {
            foundA = true;
            CHECK(static_cast<i32>(info.baseVertex) == baseVertexA);
            CHECK(info.indexCount == indexCountA);
        }
        if (info.mesh == meshB.get()) {
            foundB = true;
            CHECK(static_cast<i32>(info.baseVertex) == baseVertexB);
            CHECK(info.indexCount == indexCountB);
        }
    }
    CHECK(foundA);
    CHECK(foundB);
    CHECK(baseVertexA != baseVertexB);
    CHECK(indexCountA == indexCountB);

    // Unveraenderter Frame: dieselben Bereiche. Die dynamischen Instanzen lassen das
    // Frame-Layout neu bauen, die Bereiche bleiben trotzdem gleich.
    graph.beginFrame(Render3dSettings{});
    renderSystem.onRender(scene, graph);
    graph.endFrame();
    const Render3dStats second = GetLastRender3dStats();

    CHECK(second.frameLayoutRebuilds > first.frameLayoutRebuilds);
    CHECK(second.geometryPoolRebuilds == first.geometryPoolRebuilds);

    const std::vector<DrawRangeInfo3d> repeated = GetRender3dDrawRanges();
    REQUIRE(repeated.size() == ranges.size());
    for (std::size_t index = 0; index < repeated.size(); ++index) {
        CHECK(repeated[index].mesh == ranges[index].mesh);
        CHECK(repeated[index].material == ranges[index].material);
        CHECK(repeated[index].instanceOffset == ranges[index].instanceOffset);
        CHECK(repeated[index].instanceCount == ranges[index].instanceCount);
        CHECK(repeated[index].firstIndex == ranges[index].firstIndex);
        CHECK(repeated[index].baseVertex == ranges[index].baseVertex);
        CHECK(repeated[index].indexCount == ranges[index].indexCount);
    }

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("Render3d meldet Draw-Bereiche auch bei Frame-Layout-Treffern",
          "[render3d][cache][drawranges][hit]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl draw range hit test";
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

    const Mesh meshA = MakeTestMesh();
    const Mesh meshB = MakeTestMesh();
    Material material;
    material.setAlbedo(Color{120, 160, 200, 255});

    // Persistenter Batch: unveraendert eingereicht trifft er das Frame-Layout.
    Batch3d batch;
    batch.addInstance(meshA, mat4(1.0f), &material);
    batch.addInstance(meshA, glm::translate(mat4(1.0f), vec3(1.0f, 0.0f, 0.0f)), &material);
    batch.addInstance(meshB, glm::translate(mat4(1.0f), vec3(0.0f, 1.0f, 0.0f)), &material);

    const Render3dSettings settings = MakeTestSettings();

    BeginFrame3d(settings);
    SubmitBatch3d(batch);
    EndFrame3d();
    const Render3dStats first = GetLastRender3dStats();

    const std::vector<DrawRangeInfo3d> ranges = GetRender3dDrawRanges();
    CHECK(ranges.size() == first.batches);
    CHECK(ranges.size() == 2u);

    u32 covered = 0u;
    for (const DrawRangeInfo3d& range : ranges) covered += range.instanceCount;
    CHECK(covered == first.instances);

    BeginFrame3d(settings);
    SubmitBatch3d(batch);
    EndFrame3d();
    const Render3dStats second = GetLastRender3dStats();

    CHECK(second.frameLayoutCacheHits > first.frameLayoutCacheHits);

    const std::vector<DrawRangeInfo3d> repeated = GetRender3dDrawRanges();
    REQUIRE(repeated.size() == ranges.size());
    for (std::size_t index = 0; index < repeated.size(); ++index) {
        CHECK(repeated[index].mesh == ranges[index].mesh);
        CHECK(repeated[index].instanceOffset == ranges[index].instanceOffset);
        CHECK(repeated[index].instanceCount == ranges[index].instanceCount);
        CHECK(repeated[index].firstIndex == ranges[index].firstIndex);
        CHECK(repeated[index].baseVertex == ranges[index].baseVertex);
        CHECK(repeated[index].indexCount == ranges[index].indexCount);
    }

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("Engine-DrawGruppen erscheinen mit ihrem Hinweis im Renderer",
          "[engine][rendersystem][grouphint]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl group hint mapping test";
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

    scene::Scene scene("GroupHintMapping");
    engine::FrameGraph graph;
    engine::RenderSystem renderSystem;

    auto meshA = std::make_shared<Mesh>(MakeTestMesh());
    auto meshB = std::make_shared<Mesh>(MakeTestMesh());
    meshA->setName("hint_mesh_a");
    meshB->setName("hint_mesh_b");

    auto materialA = std::make_shared<Material>();
    materialA->setAlbedo(Color{200, 90, 90, 255});
    auto materialB = std::make_shared<Material>();
    materialB->setAlbedo(Color{90, 200, 90, 255});

    const auto addStatic = [&](const char* name, const std::shared_ptr<Mesh>& mesh,
                               const std::shared_ptr<Material>& material, const vec3 position) {
        auto entity = scene.createEntity(name);
        entity.set<scene::Transform>(MakeTransform(position));
        entity.set<engine::MeshRenderer>(engine::MeshRenderer{.mesh = mesh, .material = material});
        entity.add<engine::StaticRender>();
        return entity;
    };

    addStatic("HintStaticOne", meshA, materialA, vec3(0.0f, 0.0f, 0.0f));
    addStatic("HintStaticTwo", meshA, materialA, vec3(1.0f, 0.0f, 0.0f));
    addStatic("HintStaticOtherMaterial", meshA, materialB, vec3(2.0f, 0.0f, 0.0f));
    addStatic("HintStaticOtherMesh", meshB, materialA, vec3(3.0f, 0.0f, 0.0f));

    auto dynamicSameGroup = scene.createEntity("HintDynamicSameGroup");
    dynamicSameGroup.set<scene::Transform>(MakeTransform({4.0f, 0.0f, 0.0f}));
    dynamicSameGroup.set<engine::MeshRenderer>(
        engine::MeshRenderer{.mesh = meshA, .material = materialA});
    dynamicSameGroup.add<engine::DynamicRender>();

    scene.updateTransforms();
    graph.beginFrame(Render3dSettings{});
    renderSystem.onRender(scene, graph);
    graph.endFrame();
    const Render3dStats first = GetLastRender3dStats();

    const std::vector<engine::DrawGroup>& groups = renderSystem.extractSystem().drawGroups();
    const std::vector<DrawRangeInfo3d> ranges = GetRender3dDrawRanges();

    CHECK(groups.size() == 3u);
    CHECK(ranges.size() == groups.size());
    CHECK(first.batches == groups.size());
    CHECK(first.instances == 5u);
    CHECK(renderSystem.extractSystem().groupHintCount() == groups.size());

    // Jede Engine-Gruppe trifft genau einen Draw-Bereich mit demselben Hinweis.
    for (const engine::DrawGroup& group : groups) {
        CHECK(group.group != engine::kNoDrawGroup);

        std::size_t matches = 0u;
        for (const DrawRangeInfo3d& range : ranges) {
            if (range.group != group.group) continue;
            ++matches;
            CHECK(range.mesh == group.mesh);
            CHECK(range.material == group.material);
            CHECK(range.instanceCount == group.instanceCount);
            CHECK(range.meshId == group.meshId);
        }
        CHECK(matches == 1u);
    }

    const auto hintOf = [&](const Mesh* mesh, const Material* material) {
        for (const engine::DrawGroup& group : renderSystem.extractSystem().drawGroups()) {
            if (group.mesh == mesh && group.material == material) return group.group;
        }
        return engine::kNoDrawGroup;
    };

    const u32 hintA = hintOf(meshA.get(), materialA.get());
    const u32 hintB = hintOf(meshA.get(), materialB.get());
    const u32 hintC = hintOf(meshB.get(), materialA.get());
    const u64 staticRebuilds = renderSystem.staticBatchRebuilds();

    // Eine neue Gruppe in der dynamischen Szene bekommt einen eigenen Hinweis und
    // verschiebt keine bestehende Gruppe. Der persistente Batch bleibt unangetastet.
    auto dynamicNewGroup = scene.createEntity("HintDynamicNewGroup");
    dynamicNewGroup.set<scene::Transform>(MakeTransform({5.0f, 0.0f, 0.0f}));
    dynamicNewGroup.set<engine::MeshRenderer>(
        engine::MeshRenderer{.mesh = meshB, .material = materialB});
    dynamicNewGroup.add<engine::DynamicRender>();

    scene.updateTransforms();
    graph.beginFrame(Render3dSettings{});
    renderSystem.onRender(scene, graph);
    graph.endFrame();
    const Render3dStats second = GetLastRender3dStats();

    CHECK(renderSystem.staticBatchRebuilds() == staticRebuilds);
    CHECK(renderSystem.extractSystem().groupCount() == 4u);
    CHECK(GetRender3dDrawRanges().size() == 4u);
    CHECK(second.batches == 4u);
    CHECK(second.instances == 6u);

    CHECK(hintOf(meshA.get(), materialA.get()) == hintA);
    CHECK(hintOf(meshA.get(), materialB.get()) == hintB);
    CHECK(hintOf(meshB.get(), materialA.get()) == hintC);

    const u32 newHint = hintOf(meshB.get(), materialB.get());
    CHECK(newHint != engine::kNoDrawGroup);
    CHECK(newHint != hintA);
    CHECK(newHint != hintB);
    CHECK(newHint != hintC);

    // Nur eine Transform-Aenderung: Hinweise und persistenten Batch nicht beruhren.
    dynamicSameGroup.set<scene::Transform>(MakeTransform({6.0f, 0.0f, 0.0f}));
    scene.updateTransforms();
    graph.beginFrame(Render3dSettings{});
    renderSystem.onRender(scene, graph);
    graph.endFrame();

    CHECK(renderSystem.staticBatchRebuilds() == staticRebuilds);
    CHECK(hintOf(meshA.get(), materialA.get()) == hintA);
    CHECK(hintOf(meshA.get(), materialB.get()) == hintB);
    CHECK(hintOf(meshB.get(), materialA.get()) == hintC);
    CHECK(hintOf(meshB.get(), materialB.get()) == newHint);

    const std::vector<DrawRangeInfo3d> repeated = GetRender3dDrawRanges();
    CHECK(repeated.size() == 4u);
    for (const DrawRangeInfo3d& range : repeated) {
        CHECK(range.group != engine::kNoDrawGroup);
    }

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("Render3d findet Pool-Eintraege ueber die AssetId wieder",
          "[render3d][cache][assetrebind]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl asset rebind test";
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

    AssetRegistry registry;
    const AssetId meshId = registry.add("moving_mesh");
    const AssetId materialId = registry.add("moving_material");
    REQUIRE(meshId.isValid());
    REQUIRE(materialId.isValid());

    const Render3dSettings settings = MakeTestSettings();

    Mesh mesh = MakeTestMesh();
    Material material;
    material.setAlbedo(Color{10, 200, 90, 255});

    Batch3d first;
    first.addInstance(mesh, mat4(1.0f), &material, meshId, materialId);

    BeginFrame3d(settings);
    SubmitBatch3d(first);
    EndFrame3d();
    const Render3dStats before = GetLastRender3dStats();

    CHECK(before.geometryPoolRebuilds == 1u);
    CHECK(before.geometryPoolAppends == 0u);
    CHECK(before.geometryPoolRebinds == 0u);
    CHECK(before.materialUploads == 1u);

    bool foundMesh = false;
    i32 baseVertex = -1;
    u64 entryRevision = 0;
    for (const MeshCacheInfo3d& info : GetRender3dMeshCacheInfo()) {
        if (info.mesh != &mesh) continue;
        foundMesh = true;
        baseVertex = info.baseVertex;
        entryRevision = info.revision;
    }
    REQUIRE(foundMesh);

    // Mesh und Material ziehen um: neue Objekte, aber dieselben CPU-Daten und
    // dieselbe Materialrevision. Ueber die AssetId bleibt der GPU-Eintrag erhalten.
    Mesh movedMesh = std::move(mesh);
    Material movedMaterial = std::move(material);

    Batch3d second;
    second.addInstance(movedMesh, mat4(1.0f), &movedMaterial, meshId, materialId);

    BeginFrame3d(settings);
    SubmitBatch3d(second);
    EndFrame3d();
    const Render3dStats after = GetLastRender3dStats();

    // Kein Neuaufbau, kein Anhaengen, kein Range-Update, keine Materialtextur.
    CHECK(after.geometryPoolRebuilds == before.geometryPoolRebuilds);
    CHECK(after.geometryPoolAppends == before.geometryPoolAppends);
    CHECK(after.geometryPoolUpdates == before.geometryPoolUpdates);
    CHECK(after.geometryPoolRebinds == before.geometryPoolRebinds + 1u);
    CHECK(after.geometryPoolMeshes == before.geometryPoolMeshes);
    CHECK(after.geometryPoolRevision == before.geometryPoolRevision);
    CHECK(after.materialUploads == before.materialUploads);
    CHECK(after.materialRebinds == before.materialRebinds + 1u);

    bool foundMovedMesh = false;
    for (const MeshCacheInfo3d& info : GetRender3dMeshCacheInfo()) {
        if (info.mesh != &movedMesh) continue;
        foundMovedMesh = true;
        CHECK(info.baseVertex == baseVertex);
        CHECK(info.revision == entryRevision);
        CHECK(info.assetId == meshId);
    }
    REQUIRE(foundMovedMesh);

    bool foundMovedMaterial = false;
    for (const MaterialCacheInfo3d& info : GetRender3dMaterialCacheInfo()) {
        if (info.material != &movedMaterial) continue;
        foundMovedMaterial = true;
        CHECK(info.assetId == materialId);
    }
    REQUIRE(foundMovedMaterial);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("Render3d folgt den Gruppen-Hinweisen der Extraktion",
          "[render3d][cache][grouphint]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl group hint test";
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

    const Mesh meshA = MakeTestMesh();
    const Mesh meshB = MakeTestMesh();
    Material material;
    material.setAlbedo(Color{140, 180, 220, 255});

    const Render3dSettings settings = MakeTestSettings();

    // Die Hinweise entscheiden die Reihenfolge, nicht die Objektadresse und nicht
    // die Einfuegereihenfolge: meshB traegt den niedrigeren Hinweis.
    Batch3d batch;
    batch.addInstance(meshA, mat4(1.0f), &material, AssetId{}, AssetId{}, 1u);
    batch.addInstance(meshB, mat4(1.0f), &material, AssetId{}, AssetId{}, 0u);
    batch.addInstance(meshA, glm::translate(mat4(1.0f), vec3(1.0f, 0.0f, 0.0f)), &material,
                      AssetId{}, AssetId{}, 1u);
    batch.addInstance(meshB, glm::translate(mat4(1.0f), vec3(0.0f, 1.0f, 0.0f)), &material,
                      AssetId{}, AssetId{}, 0u);
    // Dasselbe Mesh mit einem anderen Hinweis ist eine eigene Draw-Gruppe.
    batch.addInstance(meshA, glm::translate(mat4(1.0f), vec3(2.0f, 0.0f, 0.0f)), &material,
                      AssetId{}, AssetId{}, 2u);

    BeginFrame3d(settings);
    SubmitBatch3d(batch);
    EndFrame3d();
    const Render3dStats first = GetLastRender3dStats();

    const std::vector<DrawRangeInfo3d> ranges = GetRender3dDrawRanges();
    REQUIRE(ranges.size() == 3u);

    CHECK(ranges[0].group == 0u);
    CHECK(ranges[0].mesh == &meshB);
    CHECK(ranges[0].instanceCount == 2u);
    CHECK(ranges[0].instanceOffset == 0u);

    CHECK(ranges[1].group == 1u);
    CHECK(ranges[1].mesh == &meshA);
    CHECK(ranges[1].instanceCount == 2u);
    CHECK(ranges[1].instanceOffset == 2u);

    CHECK(ranges[2].group == 2u);
    CHECK(ranges[2].mesh == &meshA);
    CHECK(ranges[2].instanceCount == 1u);
    CHECK(ranges[2].instanceOffset == 4u);

    CHECK(first.instances == 5u);
    CHECK(first.batches == 3u);

    // Gleiche Geometrie, verschiedene Gruppen: dieselbe Range im Geometrie-Pool.
    CHECK(ranges[1].baseVertex == ranges[2].baseVertex);
    CHECK(ranges[1].firstIndex == ranges[2].firstIndex);
    CHECK(ranges[0].baseVertex != ranges[1].baseVertex);

    // Hinweise vertauscht: die Draw-Reihenfolge folgt den Hinweisen, nicht den
    // Objektadressen. Die Mesh-Ranges im Pool bleiben gleich.
    const i32 baseVertexA = ranges[1].baseVertex;
    const i32 baseVertexB = ranges[0].baseVertex;

    batch.clear();
    batch.addInstance(meshA, mat4(1.0f), &material, AssetId{}, AssetId{}, 0u);
    batch.addInstance(meshB, mat4(1.0f), &material, AssetId{}, AssetId{}, 1u);
    batch.addInstance(meshA, glm::translate(mat4(1.0f), vec3(1.0f, 0.0f, 0.0f)), &material,
                      AssetId{}, AssetId{}, 0u);
    batch.addInstance(meshB, glm::translate(mat4(1.0f), vec3(0.0f, 1.0f, 0.0f)), &material,
                      AssetId{}, AssetId{}, 1u);
    batch.addInstance(meshA, glm::translate(mat4(1.0f), vec3(2.0f, 0.0f, 0.0f)), &material,
                      AssetId{}, AssetId{}, 2u);

    BeginFrame3d(settings);
    SubmitBatch3d(batch);
    EndFrame3d();
    const Render3dStats second = GetLastRender3dStats();

    const std::vector<DrawRangeInfo3d> swapped = GetRender3dDrawRanges();
    REQUIRE(swapped.size() == 3u);

    CHECK(swapped[0].group == 0u);
    CHECK(swapped[0].mesh == &meshA);
    CHECK(swapped[0].instanceCount == 2u);
    CHECK(swapped[0].baseVertex == baseVertexA);

    CHECK(swapped[1].group == 1u);
    CHECK(swapped[1].mesh == &meshB);
    CHECK(swapped[1].instanceCount == 2u);
    CHECK(swapped[1].baseVertex == baseVertexB);

    CHECK(swapped[2].group == 2u);
    CHECK(swapped[2].mesh == &meshA);
    CHECK(swapped[2].instanceCount == 1u);
    CHECK(swapped[2].baseVertex == baseVertexA);

    CHECK(second.instances == 5u);
    CHECK(second.batches == 3u);
    CHECK(second.frameLayoutRebuilds > first.frameLayoutRebuilds);

    // Instanzen ohne Hinweis folgen nach den Instanzen mit Hinweis.
    Batch3d mixed;
    mixed.addInstance(meshB, mat4(1.0f), &material);
    mixed.addInstance(meshA, mat4(1.0f), &material, AssetId{}, AssetId{}, 3u);

    BeginFrame3d(settings);
    SubmitBatch3d(mixed);
    EndFrame3d();

    const std::vector<DrawRangeInfo3d> mixedRanges = GetRender3dDrawRanges();
    REQUIRE(mixedRanges.size() == 2u);
    CHECK(mixedRanges[0].group == 3u);
    CHECK(mixedRanges[0].mesh == &meshA);
    CHECK(mixedRanges[1].group == kNoDrawGroup3d);
    CHECK(mixedRanges[1].mesh == &meshB);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("Render3d haelt Instanzdaten fuer unveraenderte Frames",
          "[render3d][cache][instancebuffer]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl instance buffer test";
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

    const Render3dSettings settings = MakeTestSettings();
    const Mesh mesh = MakeTestMesh();

    Batch3d batch;
    batch.addInstance(mesh, mat4(1.0f));

    BeginFrame3d(settings);
    SubmitBatch3d(batch);
    EndFrame3d();
    const Render3dStats first = GetLastRender3dStats();

    CHECK(first.instances > 0u);
    CHECK(first.instanceUploads > 0u);
    CHECK(first.instanceUploadSkips == 0u);

    // Gleicher Batch, gleiche Szene: die Instanzmatrizen liegen schon auf der GPU.
    BeginFrame3d(settings);
    SubmitBatch3d(batch);
    EndFrame3d();
    const Render3dStats second = GetLastRender3dStats();

    CHECK(second.instances == first.instances);
    CHECK(second.drawCalls == first.drawCalls);
    CHECK(second.instanceUploads == first.instanceUploads);
    CHECK(second.instanceUploadSkips == first.instanceUploadSkips + 1u);
    CHECK(second.frameLayoutCacheHits > first.frameLayoutCacheHits);

    // Anderer Batch mit gleicher Instanzanzahl: die abweichende Matrix wird
    // einzeln nachgeladen, der Block bleibt.
    Batch3d moved;
    moved.addInstance(mesh, glm::translate(mat4(1.0f), vec3(3.0f, 0.0f, 0.0f)));

    BeginFrame3d(settings);
    SubmitBatch3d(moved);
    EndFrame3d();
    const Render3dStats third = GetLastRender3dStats();

    CHECK(third.instanceUploads == second.instanceUploads);
    CHECK(third.instanceSlotUploads == second.instanceSlotUploads + 1u);
    CHECK(third.instanceUploadSkips == second.instanceUploadSkips);

    // Und wieder unveraendert: erneut kein Upload.
    BeginFrame3d(settings);
    SubmitBatch3d(moved);
    EndFrame3d();
    const Render3dStats fourth = GetLastRender3dStats();

    CHECK(fourth.instanceUploads == third.instanceUploads);
    CHECK(fourth.instanceUploadSkips == third.instanceUploadSkips + 1u);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("Render3d laedt nur geaenderte Instanzen nach",
          "[render3d][cache][slotupload]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl slot upload test";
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

    const Render3dSettings settings = MakeTestSettings();
    const Mesh mesh = MakeTestMesh();

    const mat4 moved     = glm::translate(mat4(1.0f), vec3(4.0f, 5.0f, 0.0f));
    const mat4 movedLeft = glm::translate(mat4(1.0f), vec3(-2.0f, 1.0f, 0.0f));

    Batch3d batch;
    for (int index = 0; index < 4; ++index) {
        batch.addInstance(mesh,
                          glm::translate(mat4(1.0f), vec3(static_cast<f32>(index) * 2.0f, 0.0f, 0.0f)));
    }

    BeginFrame3d(settings);
    SubmitBatch3d(batch);
    EndFrame3d();
    const Render3dStats first = GetLastRender3dStats();

    CHECK(first.instances == 4u);
    CHECK(first.instanceUploads == 4u);
    CHECK(first.instanceSlotUploads == 0u);

    // Eine Instanz verschieben: das Layout wird neu gebaut, aber nur diese Matrix
    // geht erneut auf die GPU.
    REQUIRE(batch.setInstanceTransform(2, moved));

    BeginFrame3d(settings);
    SubmitBatch3d(batch);
    EndFrame3d();
    const Render3dStats second = GetLastRender3dStats();

    CHECK(second.instances == first.instances);
    CHECK(second.drawCalls == first.drawCalls);
    CHECK(second.instanceUploads == first.instanceUploads);
    CHECK(second.instanceSlotUploads == first.instanceSlotUploads + 1u);
    CHECK(second.instanceUploadSkips == first.instanceUploadSkips);
    CHECK(second.frameLayoutRebuilds > first.frameLayoutRebuilds);
    CHECK(second.geometryPoolMeshes == first.geometryPoolMeshes);
    CHECK(second.geometryPoolRevision == first.geometryPoolRevision);

    // Unveraendert: weiterhin kein Instanz-Upload.
    BeginFrame3d(settings);
    SubmitBatch3d(batch);
    EndFrame3d();
    const Render3dStats third = GetLastRender3dStats();

    CHECK(third.instanceUploads == first.instanceUploads);
    CHECK(third.instanceSlotUploads == second.instanceSlotUploads);
    CHECK(third.instanceUploadSkips == second.instanceUploadSkips + 1u);

    // Zwei benachbarte Instanzen: zwei Matrizen, kein Komplettaufbau.
    REQUIRE(batch.setInstanceTransform(0, movedLeft));
    REQUIRE(batch.setInstanceTransform(1, moved));

    BeginFrame3d(settings);
    SubmitBatch3d(batch);
    EndFrame3d();
    const Render3dStats fourth = GetLastRender3dStats();

    CHECK(fourth.instanceUploads == first.instanceUploads);
    CHECK(fourth.instanceSlotUploads == third.instanceSlotUploads + 2u);

    // Neue Instanz: die Zuordnung der Instanzen zu den Kommandos aendert sich,
    // deshalb fuellt der Renderer den ganzen Block neu.
    batch.addInstance(mesh, mat4(1.0f));

    BeginFrame3d(settings);
    SubmitBatch3d(batch);
    EndFrame3d();
    const Render3dStats fifth = GetLastRender3dStats();

    CHECK(fifth.instances == 5u);
    CHECK(fifth.instanceUploads > fourth.instanceUploads);
    CHECK(fifth.instanceSlotUploads == fourth.instanceSlotUploads);

    // Ungueltiger Index und identische Matrix aendern nichts am Batch.
    CHECK_FALSE(batch.setInstanceTransform(batch.getInstanceCount(), mat4(1.0f)));
    CHECK_FALSE(batch.setInstanceTransform(2, moved));

    const u64 revisionAfterNoChange = batch.getRevision();

    BeginFrame3d(settings);
    SubmitBatch3d(batch);
    EndFrame3d();
    const Render3dStats sixth = GetLastRender3dStats();

    CHECK(batch.getRevision() == revisionAfterNoChange);
    CHECK(sixth.instanceUploads == fifth.instanceUploads);
    CHECK(sixth.instanceSlotUploads == fifth.instanceSlotUploads);
    CHECK(sixth.instanceUploadSkips == fifth.instanceUploadSkips + 1u);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("RenderSystem laedt statische Instanzen nur bei Aenderung neu",
          "[engine][rendersystem][instancecache]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl static instance cache test";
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

    scene::Scene scene("StaticInstanceCache");
    engine::FrameGraph graph;
    engine::RenderSystem renderSystem;

    auto mesh = std::make_shared<Mesh>(MakeTestMesh());
    mesh->setName("static_instance_mesh");

    std::vector<flecs::entity> staticEntities;
    for (int index = 0; index < 4; ++index) {
        auto entity = scene.createEntity("Static" + std::to_string(index));
        entity.set<scene::Transform>(MakeTransform({static_cast<f32>(index) * 2.0f, 0.0f, 0.0f}));
        entity.set<engine::MeshRenderer>(engine::MeshRenderer{.mesh = mesh});
        entity.add<engine::StaticRender>();
        staticEntities.push_back(entity);
    }

    graph.beginFrame(Render3dSettings{});
    renderSystem.onRender(scene, graph);
    graph.endFrame();
    const Render3dStats first = GetLastRender3dStats();

    CHECK(renderSystem.staticMeshCount() == 4u);
    CHECK(first.instances == 4u);
    CHECK(first.instanceUploads == 4u);
    CHECK(first.instanceUploadSkips == 0u);

    // Unveraenderte Szene: keine neuen Instanzdaten, kein neues Layout.
    graph.beginFrame(Render3dSettings{});
    renderSystem.onRender(scene, graph);
    graph.endFrame();
    const Render3dStats second = GetLastRender3dStats();

    CHECK(second.instances == first.instances);
    CHECK(second.instanceUploads == first.instanceUploads);
    CHECK(second.instanceUploadSkips == first.instanceUploadSkips + 1u);
    CHECK(second.geometryPoolRebuilds == first.geometryPoolRebuilds);
    CHECK(second.frameLayoutCacheHits > first.frameLayoutCacheHits);

    // RenderDirty an einer Instanz: das Layout wird neu gebaut, aber nur die
    // geaenderte Instanz laedt ihre Matrix nach.
    staticEntities[1].set<scene::Transform>(MakeTransform({3.0f, 1.0f, 0.0f}));
    staticEntities[1].add<engine::RenderDirty>();

    graph.beginFrame(Render3dSettings{});
    renderSystem.onRender(scene, graph);
    graph.endFrame();
    const Render3dStats third = GetLastRender3dStats();

    CHECK(third.instances == first.instances);
    CHECK(third.instanceUploads == second.instanceUploads);
    CHECK(third.instanceSlotUploads == second.instanceSlotUploads + 1u);
    CHECK(third.instanceUploadSkips == second.instanceUploadSkips);

    // Danach wieder unveraendert.
    graph.beginFrame(Render3dSettings{});
    renderSystem.onRender(scene, graph);
    graph.endFrame();
    const Render3dStats fourth = GetLastRender3dStats();

    CHECK(fourth.instanceUploads == third.instanceUploads);
    CHECK(fourth.instanceUploadSkips == third.instanceUploadSkips + 1u);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("Render3d cacht das Frame-Layout einer unveraenderten Szene",
          "[render3d][cache][framelayout]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl frame layout test";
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

    const Mesh mesh = MakeTestMesh();
    Material material;
    material.setAlbedo(Color{200, 120, 90, 255});

    const Render3dSettings settings = MakeTestSettings();

    Batch3d staticBatch;
    staticBatch.addInstance(mesh, mat4(1.0f), &material);

    Batch3d dynamicBatch;
    dynamicBatch.addInstance(mesh, glm::translate(mat4(1.0f), vec3(3.0f, 0.0f, 0.0f)), &material);

    BeginFrame3d(settings);
    SubmitBatch3d(staticBatch);
    SubmitBatch3d(dynamicBatch);
    EndFrame3d();
    const Render3dStats first = GetLastRender3dStats();

    // Gleiche Batches, gleiche Mesh-Daten, gleiche Materialien: das fertige
    // Layout wird uebernommen, ohne erneut zu sortieren und zu gruppieren.
    BeginFrame3d(settings);
    SubmitBatch3d(staticBatch);
    SubmitBatch3d(dynamicBatch);
    EndFrame3d();
    const Render3dStats second = GetLastRender3dStats();

    CHECK(second.frameLayoutCacheHits == first.frameLayoutCacheHits + 1u);
    CHECK(second.frameLayoutRebuilds == first.frameLayoutRebuilds);
    CHECK(second.instances == first.instances);
    CHECK(second.drawCalls == first.drawCalls);
    CHECK(second.geometryPoolRebuilds == first.geometryPoolRebuilds);

    // Neue Instanz im dynamischen Batch: nur das Frame-Layout wird neu gebaut.
    dynamicBatch.addInstance(mesh, glm::translate(mat4(1.0f), vec3(5.0f, 0.0f, 0.0f)), &material);

    BeginFrame3d(settings);
    SubmitBatch3d(staticBatch);
    SubmitBatch3d(dynamicBatch);
    EndFrame3d();
    const Render3dStats third = GetLastRender3dStats();

    CHECK(third.frameLayoutRebuilds == first.frameLayoutRebuilds + 1u);
    CHECK(third.frameLayoutCacheHits == second.frameLayoutCacheHits);
    CHECK(third.instances == first.instances + 1u);
    CHECK(third.geometryPoolRebuilds == first.geometryPoolRebuilds);

    // Material-Aenderung ohne Batch-Aenderung verwirft das Layout ebenfalls.
    material.setRoughness(0.25f);

    BeginFrame3d(settings);
    SubmitBatch3d(staticBatch);
    SubmitBatch3d(dynamicBatch);
    EndFrame3d();
    const Render3dStats fourth = GetLastRender3dStats();

    CHECK(fourth.frameLayoutRebuilds == third.frameLayoutRebuilds + 1u);
    CHECK(fourth.materialUploads > third.materialUploads);
    CHECK(fourth.geometryPoolRebuilds == third.geometryPoolRebuilds);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("FormatRender3dStats zeigt Diagnosezaehler", "[render3d][stats]") {
    Render3dStats stats;
    stats.drawCalls = 3;
    stats.instances = 12;
    stats.geometryPoolRebuilds = 1;
    stats.geometryPoolCacheHits = 4;
    stats.geometryPoolMeshes = 2;
    stats.geometryPoolRevision = 7;
    stats.geometryPoolAppends = 2;
    stats.geometryPoolUpdates = 1;
    stats.geometryPoolRebinds = 3;
    stats.geometryPoolEvictions = 4;
    stats.materialUploads = 5;
    stats.materialRebinds = 2;
    stats.materialCacheSize = 3;
    stats.instanceUploads = 12;
    stats.instanceUploadSkips = 7;
    stats.batchLayoutRebuilds = 2;
    stats.batchLayoutCacheHits = 6;
    stats.frameLayoutRebuilds = 1;
    stats.frameLayoutCacheHits = 5;

    const std::string text = FormatRender3dStats(stats);

    CHECK(text.find("draw=3") != std::string::npos);
    CHECK(text.find("inst=12") != std::string::npos);
    CHECK(text.find("pool=1") != std::string::npos);
    CHECK(text.find("cache=4") != std::string::npos);
    CHECK(text.find("meshes=2") != std::string::npos);
    CHECK(text.find("rev=7") != std::string::npos);
    CHECK(text.find("append=2") != std::string::npos);
    CHECK(text.find("update=1") != std::string::npos);
    CHECK(text.find("rebind=3") != std::string::npos);
    CHECK(text.find("evict=4") != std::string::npos);
    CHECK(text.find("mat=5") != std::string::npos);
    CHECK(text.find("matRebind=2") != std::string::npos);
    CHECK(text.find("mats=3") != std::string::npos);
    CHECK(text.find("upload=12") != std::string::npos);
    CHECK(text.find("uploadSkip=7") != std::string::npos);
    CHECK(text.find("layout=2") != std::string::npos);
    CHECK(text.find("layoutHit=6") != std::string::npos);
    CHECK(text.find("frame=1") != std::string::npos);
    CHECK(text.find("frameHit=5") != std::string::npos);
}

TEST_CASE("Render3d gibt ungenutzte Pool-Ranges nach Karenzzeit frei",
          "[render3d][cache][eviction]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl pool eviction test";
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

    Render3dSettings settings = MakeTestSettings();
    settings.meshGraceFrames = 2;

    const Mesh mesh = MakeTestMesh();
    const Mesh keepMesh = MakeTestMesh();

    Batch3d withMesh;
    withMesh.addInstance(mesh, mat4(1.0f));
    withMesh.addInstance(keepMesh, mat4(1.0f));

    Batch3d withoutMesh;
    withoutMesh.addInstance(keepMesh, mat4(1.0f));

    BeginFrame3d(settings);
    SubmitBatch3d(withMesh);
    EndFrame3d();
    const Render3dStats first = GetLastRender3dStats();

    CHECK(first.geometryPoolMeshes == 2u);
    CHECK(first.geometryPoolEvictions == 0u);

    // Frames ohne das Mesh: die Karenzzeit laesst die Range bestehen.
    BeginFrame3d(settings);
    SubmitBatch3d(withoutMesh);
    EndFrame3d();
    const Render3dStats second = GetLastRender3dStats();

    CHECK(second.geometryPoolMeshes == 2u);
    CHECK(second.geometryPoolEvictions == 0u);

    BeginFrame3d(settings);
    SubmitBatch3d(withoutMesh);
    EndFrame3d();
    const Render3dStats third = GetLastRender3dStats();

    CHECK(third.geometryPoolMeshes == 2u);
    CHECK(third.geometryPoolEvictions == 0u);

    // Nach Ablauf der Karenzzeit wird der Eintrag freigegeben.
    BeginFrame3d(settings);
    SubmitBatch3d(withoutMesh);
    EndFrame3d();
    const Render3dStats fourth = GetLastRender3dStats();

    CHECK(fourth.geometryPoolEvictions == 1u);
    CHECK(fourth.geometryPoolMeshes == 1u);

    bool foundEvictedMesh = true;
    for (const MeshCacheInfo3d& info : GetRender3dMeshCacheInfo()) {
        if (info.mesh == &mesh) foundEvictedMesh = false;
    }
    CHECK(foundEvictedMesh);

    // Die Range des lebenden Meshes bleibt erhalten: kein Pool-Rebuild.
    CHECK(fourth.geometryPoolRebuilds == first.geometryPoolRebuilds);

    // Das Mesh ist wieder da: es wird an den bestehenden Pool angehaengt.
    BeginFrame3d(settings);
    SubmitBatch3d(withMesh);
    EndFrame3d();
    const Render3dStats fifth = GetLastRender3dStats();

    CHECK(fifth.geometryPoolMeshes == 2u);
    CHECK(fifth.geometryPoolAppends == first.geometryPoolAppends + 1u);

    const std::string text = FormatRender3dStats(fourth);
    CHECK(text.find("evict=1") != std::string::npos);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("Render3d begrenzt die Groesse des Geometrie-Pools",
          "[render3d][cache][poolcap]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl pool cap test";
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

    Render3dSettings settings = MakeTestSettings();
    // Die Karenzzeit allein wuerde nichts entfernen: die Grenze muss es tun.
    settings.meshGraceFrames = 100;
    settings.maxPoolMeshes = 1;

    const Mesh meshA = MakeTestMesh();
    const Mesh meshB = MakeTestMesh();

    Batch3d onlyA;
    onlyA.addInstance(meshA, mat4(1.0f));

    Batch3d bothAAndB;
    bothAAndB.addInstance(meshA, mat4(1.0f));
    bothAAndB.addInstance(meshB, mat4(1.0f));

    const auto baseVertexOf = [](const Mesh* mesh) {
        for (const MeshCacheInfo3d& info : GetRender3dMeshCacheInfo()) {
            if (info.mesh == mesh) return info.baseVertex;
        }
        return -1;
    };

    BeginFrame3d(settings);
    SubmitBatch3d(onlyA);
    EndFrame3d();
    const Render3dStats first = GetLastRender3dStats();
    const i32 baseVertexA = baseVertexOf(&meshA);

    CHECK(first.geometryPoolMeshes == 1u);
    CHECK(first.geometryPoolEvictions == 0u);
    CHECK(baseVertexA >= 0);

    // Der Frame braucht beide Meshes: die Grenze wird voruebergehend ueberschritten,
    // aber kein Eintrag des Frames wird entfernt.
    BeginFrame3d(settings);
    SubmitBatch3d(bothAAndB);
    EndFrame3d();
    const Render3dStats second = GetLastRender3dStats();

    CHECK(second.geometryPoolMeshes == 2u);
    CHECK(second.geometryPoolEvictions == 0u);
    CHECK(baseVertexOf(&meshA) == baseVertexA);

    // Nur A ist eingereicht: B weicht der Grenze, obwohl die Karenzzeit laeuft.
    BeginFrame3d(settings);
    SubmitBatch3d(onlyA);
    EndFrame3d();
    const Render3dStats third = GetLastRender3dStats();

    CHECK(third.geometryPoolEvictions == 1u);
    CHECK(third.geometryPoolMeshes == 1u);
    CHECK(baseVertexOf(&meshA) == baseVertexA);

    bool foundMeshB = false;
    for (const MeshCacheInfo3d& info : GetRender3dMeshCacheInfo()) {
        if (info.mesh == &meshB) foundMeshB = true;
    }
    CHECK_FALSE(foundMeshB);

    // Unveraendert: keine weitere Verdraengung.
    BeginFrame3d(settings);
    SubmitBatch3d(onlyA);
    EndFrame3d();
    const Render3dStats fourth = GetLastRender3dStats();

    CHECK(fourth.geometryPoolEvictions == 1u);
    CHECK(fourth.geometryPoolMeshes == 1u);
    CHECK(fourth.geometryPoolRebuilds == first.geometryPoolRebuilds);

    const std::string text = FormatRender3dStats(third);
    CHECK(text.find("evict=1") != std::string::npos);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("Render3d begrenzt die GPU-Bytes des Geometrie-Pools",
          "[render3d][cache][poolbytes]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl pool byte cap test";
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

    const Mesh meshA = MakeTestMesh();
    const Mesh meshB = MakeTestMesh();

    // Ein Mesh passt in die Grenze, zwei nicht. Die Karenzzeit allein wuerde B
    // behalten: nur die Byte-Grenze entfernt es.
    const std::size_t meshBytes =
        meshA.getVertices().size() * sizeof(MeshVertex) + meshA.getIndices().size() * sizeof(u32);

    Render3dSettings settings = MakeTestSettings();
    settings.meshGraceFrames = 100;
    settings.maxPoolBytes = meshBytes * 3u / 2u;

    Batch3d onlyA;
    onlyA.addInstance(meshA, mat4(1.0f));

    Batch3d bothAAndB;
    bothAAndB.addInstance(meshA, mat4(1.0f));
    bothAAndB.addInstance(meshB, mat4(1.0f));

    BeginFrame3d(settings);
    SubmitBatch3d(onlyA);
    EndFrame3d();
    const Render3dStats first = GetLastRender3dStats();

    // Das Wachstum bleibt bei der Grenze stehen, statt auf 4096 Eintraege zu springen.
    CHECK(first.geometryPoolMeshes == 1u);
    CHECK(first.geometryPoolEvictions == 0u);
    CHECK(first.geometryPoolBytes <= settings.maxPoolBytes);
    CHECK(first.geometryPoolBytes >= meshBytes);

    // Der Frame braucht beide Meshes: die Grenze wird voruebergehend ueberschritten.
    BeginFrame3d(settings);
    SubmitBatch3d(bothAAndB);
    EndFrame3d();
    const Render3dStats second = GetLastRender3dStats();

    CHECK(second.geometryPoolMeshes == 2u);
    CHECK(second.geometryPoolEvictions == 0u);
    CHECK(second.geometryPoolBytes > settings.maxPoolBytes);

    // Nur A ist eingereicht: B weicht der Byte-Grenze, obwohl die Karenzzeit laeuft,
    // und der tote Raum wird durch einen kompakten Neuaufbau zurueckgewonnen.
    BeginFrame3d(settings);
    SubmitBatch3d(onlyA);
    EndFrame3d();
    const Render3dStats third = GetLastRender3dStats();

    CHECK(third.geometryPoolEvictions == 1u);
    CHECK(third.geometryPoolMeshes == 1u);
    CHECK(third.geometryPoolRebuilds == first.geometryPoolRebuilds + 1u);
    CHECK(third.geometryPoolBytes <= settings.maxPoolBytes);

    bool foundMeshB = false;
    for (const MeshCacheInfo3d& info : GetRender3dMeshCacheInfo()) {
        if (info.mesh == &meshB) foundMeshB = true;
    }
    CHECK_FALSE(foundMeshB);

    // Unveraendert: Grenze gehalten, kein weiterer Neuaufbau.
    BeginFrame3d(settings);
    SubmitBatch3d(onlyA);
    EndFrame3d();
    const Render3dStats fourth = GetLastRender3dStats();

    CHECK(fourth.geometryPoolEvictions == 1u);
    CHECK(fourth.geometryPoolMeshes == 1u);
    CHECK(fourth.geometryPoolRebuilds == third.geometryPoolRebuilds);
    CHECK(fourth.geometryPoolBytes <= settings.maxPoolBytes);

    const std::string text = FormatRender3dStats(third);
    CHECK(text.find("evict=1") != std::string::npos);
    CHECK(text.find("poolBytes=") != std::string::npos);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("Render3d begrenzt die GPU-Bytes der persistenten Instanzpuffer",
          "[render3d][cache][instancebytes]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl instance byte cap test";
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

    const Mesh mesh = MakeTestMesh();
    Material material;
    material.setAlbedo(Color{180, 180, 120, 255});

    // Die Grenze ist kleiner als die Instanzmatrizen eines Frames mit 300 Instanzen.
    constexpr std::size_t kInstanceByteCap = 4096u;
    constexpr std::size_t kManyInstances = 300u;

    Render3dSettings settings = MakeTestSettings();
    settings.maxInstanceBytes = kInstanceByteCap;

    Batch3d many;
    for (std::size_t index = 0; index < kManyInstances; ++index) {
        many.addInstance(mesh, glm::translate(mat4(1.0f), vec3(static_cast<f32>(index) * 0.01f,
                                                              0.0f, 0.0f)),
                         &material);
    }

    BeginFrame3d(settings);
    SubmitBatch3d(many);
    EndFrame3d();
    const Render3dStats manyFrame = GetLastRender3dStats();

    // Der Frame braucht die Daten: die Grenze ueberschreitet den Puffer voruebergehend.
    CHECK(manyFrame.instances == kManyInstances);
    CHECK(manyFrame.instanceBytes >= kManyInstances * sizeof(mat4));
    CHECK(manyFrame.instanceBytes > kInstanceByteCap);

    Batch3d few;
    few.addInstance(mesh, mat4(1.0f), &material);
    few.addInstance(mesh, glm::translate(mat4(1.0f), vec3(1.0f, 0.0f, 0.0f)), &material);

    BeginFrame3d(settings);
    SubmitBatch3d(few);
    EndFrame3d();
    const Render3dStats fewFrame = GetLastRender3dStats();

    // Die ueberschuessige Kapazitaet weicht der Grenze.
    CHECK(fewFrame.instances == 2u);
    CHECK(fewFrame.instanceBytes <= kInstanceByteCap);
    CHECK(fewFrame.instanceBytes < manyFrame.instanceBytes);

    // Unveraendert: Grenze weiter gehalten.
    BeginFrame3d(settings);
    SubmitBatch3d(few);
    EndFrame3d();
    const Render3dStats repeated = GetLastRender3dStats();

    CHECK(repeated.instanceBytes <= kInstanceByteCap);
    CHECK(repeated.frameLayoutCacheHits > fewFrame.frameLayoutCacheHits);

    const std::string text = FormatRender3dStats(repeated);
    CHECK(text.find("instBytes=") != std::string::npos);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("Render2d haelt Batch-Geometrie auf der GPU", "[render2d][cache]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl render2d cache test";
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

    Batch2d batch;

    // Erster Frame: Geometrie muss hochgeladen werden.
    BeginBatch2d(&batch);
    DrawRectangle(Rectangle{10.0f, 10.0f, 40.0f, 30.0f}, RED);
    DrawCircle(vec2(80.0f, 40.0f), 20.0f, BLUE);
    EndBatch2d();

    BeginRender2d(&batch);
    EndRender2d();
    const Render2dStats first = GetLastRender2dStats();

    CHECK(first.commands == 2u);
    CHECK(first.geometryUploads == 1u);
    CHECK(first.geometryCacheHits == 0u);
    CHECK(first.shapeCommands == 2u);
    CHECK(first.shapeBatches == 1u);
    CHECK(first.lineCommands == 0u);
    CHECK(first.texturedCommands == 0u);
    CHECK(first.textCommands == 0u);

    // Zweiter Frame: derselbe Batch, keine Aenderung -> kein Upload.
    BeginRender2d(&batch);
    EndRender2d();
    const Render2dStats second = GetLastRender2dStats();

    CHECK(second.commands == first.commands);
    CHECK(second.vertices == first.vertices);
    CHECK(second.geometryUploads == 0u);
    CHECK(second.geometryCacheHits == 1u);

    // Neuer Inhalt: der Batch wird veraendert und muss neu hochladen.
    BeginBatch2d(&batch);
    DrawRectangle(Rectangle{10.0f, 10.0f, 40.0f, 30.0f}, GREEN);
    EndBatch2d();

    BeginRender2d(&batch);
    EndRender2d();
    const Render2dStats third = GetLastRender2dStats();

    CHECK(third.commands == 1u);
    CHECK(third.geometryUploads == 1u);
    CHECK(third.geometryCacheHits == 0u);

    // Wieder unveraendert: kein Upload.
    BeginRender2d(&batch);
    EndRender2d();
    const Render2dStats fourth = GetLastRender2dStats();

    CHECK(fourth.geometryUploads == 0u);
    CHECK(fourth.geometryCacheHits == 1u);

    // Derselbe Inhalt in einem anderen Batch-Objekt: eigener Eintrag, eigener Upload.
    Batch2d other;
    BeginBatch2d(&other);
    DrawRectangle(Rectangle{10.0f, 10.0f, 40.0f, 30.0f}, GREEN);
    EndBatch2d();

    BeginRender2d(&other);
    EndRender2d();
    const Render2dStats fifth = GetLastRender2dStats();

    CHECK(fifth.geometryUploads == 1u);
    CHECK(fifth.geometryCacheHits == 0u);

    const std::string text = FormatRender2dStats(fifth);
    CHECK(text.find("cmd=1") != std::string::npos);
    CHECK(text.find("upload=1") != std::string::npos);
    CHECK(text.find("cache=0") != std::string::npos);

    // Shape und dicke Linie sind getrennte Pfade: je ein Kommando und ein Batch.
    Batch2d mixed;
    BeginBatch2d(&mixed);
    DrawRectangle(Rectangle{0.0f, 0.0f, 20.0f, 20.0f}, WHITE);
    DrawLine(vec2(0.0f, 40.0f), vec2(40.0f, 40.0f), RED, 6.0f);
    EndBatch2d();

    BeginRender2d(&mixed);
    EndRender2d();
    const Render2dStats mixedStats = GetLastRender2dStats();

    CHECK(mixedStats.shapeCommands == 1u);
    CHECK(mixedStats.lineCommands == 1u);
    CHECK(mixedStats.shapeBatches == 1u);
    CHECK(mixedStats.lineBatches == 1u);
    CHECK(mixedStats.texturedCommands == 0u);
    CHECK(mixedStats.textCommands == 0u);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("Render3d begrenzt den Geometrie-Pool bei dauerendem Szenenwechsel",
          "[render3d][cache][churn]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl pool churn test";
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

    Material material;
    material.setAlbedo(Color{160, 160, 160, 255});

    constexpr int kMeshCount = 48;
    std::vector<Mesh> meshes;
    meshes.reserve(kMeshCount);
    for (int index = 0; index < kMeshCount; ++index) meshes.push_back(MakeVariantMesh(index));

    Render3dSettings settings = MakeTestSettings();
    settings.meshGraceFrames = 4;
    settings.maxPoolMeshes = 12;
    settings.maxPoolBytes = 120u * 1024u;

    constexpr u64 kFrames = 60;
    constexpr u64 kLiveMeshes = 8;

    u64 peakPoolMeshes = 0;
    u64 peakPoolBytes = 0;
    u64 previousRebuilds = 0;
    Render3dStats last;

    for (u64 frame = 0; frame < kFrames; ++frame) {
        Batch3d batch;
        for (u64 offset = 0; offset < kLiveMeshes; ++offset) {
            const Mesh& mesh =
                meshes[static_cast<std::size_t>((frame * 3u + offset) % kMeshCount)];
            batch.addInstance(mesh, mat4(1.0f), &material);
        }

        BeginFrame3d(settings);
        SubmitBatch3d(batch);
        EndFrame3d();
        last = GetLastRender3dStats();

        peakPoolMeshes = std::max(peakPoolMeshes, last.geometryPoolMeshes);
        peakPoolBytes = std::max(peakPoolBytes, last.geometryPoolBytes);

        CHECK(last.instances == kLiveMeshes);
        // Die lebenden Meshes eines Frames duerfen die Grenze voruebergehend
        // ueberschreiten, danach bleibt der Pool bei der Grenze.
        CHECK(last.geometryPoolMeshes <= settings.maxPoolMeshes + kLiveMeshes);
        // Der Pool waechst haengeweise: pro Frame hochstens ein Neuaufbau, in der
        // Regel gar keiner.
        CHECK(last.geometryPoolRebuilds - previousRebuilds <= 1u);
        previousRebuilds = last.geometryPoolRebuilds;
    }

    CHECK(last.geometryPoolRebuilds <= 2u);
    CHECK(last.geometryPoolAppends > 8u);
    CHECK(last.geometryPoolEvictions > 0u);
    CHECK(peakPoolMeshes <= settings.maxPoolMeshes + kLiveMeshes);
    // Die Kapazitaet bleibt nahe der Byte-Grenze, statt mit den Meshes zu wachsen.
    CHECK(peakPoolBytes <= 160u * 1024u);

    // Szenenwechsel beendet: nach der Karenzzeit bleibt nur das verwendete Mesh.
    for (int settle = 0; settle < 12; ++settle) {
        Batch3d batch;
        batch.addInstance(meshes[0], mat4(1.0f), &material);

        BeginFrame3d(settings);
        SubmitBatch3d(batch);
        EndFrame3d();
        last = GetLastRender3dStats();
    }

    CHECK(last.geometryPoolMeshes == 1u);
    CHECK(last.geometryPoolEvictions > 0u);
    CHECK(last.geometryPoolRebuilds <= 2u);
    CHECK(last.instances == 1u);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("Render3d verdichtet den Geometrie-Pool zu einem gesetzten Zeitpunkt",
          "[render3d][cache][compaction]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl pool compaction test";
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

    Material material;
    material.setAlbedo(Color{150, 170, 190, 255});

    constexpr int kMeshCount = 16;
    std::vector<Mesh> meshes;
    meshes.reserve(kMeshCount);
    for (int index = 0; index < kMeshCount; ++index) meshes.push_back(MakeChurnMesh(index));

    // Phase A: ohne Intervall. Es entsteht toter Raum, aber der Pool wird nicht
    // verdichtet - die Fragmentierungsregel allein reicht hier nicht aus, weil der
    // Pool noch deutlich unter ihrer Schwelle bleibt.
    Render3dSettings settings = MakeTestSettings();
    settings.meshGraceFrames = 4;
    settings.poolCompactionFrames = 0;

    u64 peakBytesWithoutCompaction = 0;
    u64 rebuildsWithoutCompaction = 0;
    for (u64 frame = 0; frame < 32u; ++frame) {
        Batch3d batch;
        batch.addInstance(meshes[static_cast<std::size_t>(frame % kMeshCount)], mat4(1.0f),
                          &material);

        BeginFrame3d(settings);
        SubmitBatch3d(batch);
        EndFrame3d();
        const Render3dStats stats = GetLastRender3dStats();

        // Die Karenzzeit haelt die Eintraege: der Pool waechst, ohne neu aufgebaut
        // zu werden.
        CHECK(stats.geometryPoolMeshes >= 1u);
        CHECK(stats.geometryPoolMeshes <= 5u);
        CHECK(stats.geometryPoolCompactions == 0u);
        CHECK(stats.geometryPoolRebuilds == 1u);

        peakBytesWithoutCompaction = std::max(peakBytesWithoutCompaction, stats.geometryPoolBytes);
        rebuildsWithoutCompaction = stats.geometryPoolRebuilds;
    }

    // Der Pool ist gewachsen, ohne neu aufgebaut zu werden.
    CHECK(GetLastRender3dStats().geometryPoolAppends > 5u);
    CHECK(peakBytesWithoutCompaction > 0u);

    // Phase B: Intervall auf 8 Frames. Derselbe Szenenwechsel verdichtet jetzt
    // regelmaessig, obwohl die Fragmentierungsregel nie anschlaegt.
    settings.poolCompactionFrames = 8;

    u64 peakBytesWithCompaction = 0;
    u64 compactions = 0;
    u64 rebuilds = rebuildsWithoutCompaction;

    for (u64 frame = 0; frame < 40u; ++frame) {
        Batch3d batch;
        batch.addInstance(meshes[static_cast<std::size_t>(frame % kMeshCount)], mat4(1.0f),
                          &material);

        BeginFrame3d(settings);
        SubmitBatch3d(batch);
        EndFrame3d();
        const Render3dStats stats = GetLastRender3dStats();

        // Jeder Neuaufbau dieser Phase ist ein Intervall-Compaction: weder
        // Fragmentierung noch Byte-Grenze schlagen an.
        CHECK(stats.geometryPoolRebuilds - rebuilds == stats.geometryPoolCompactions - compactions);
        compactions = stats.geometryPoolCompactions;
        rebuilds = stats.geometryPoolRebuilds;

        CHECK(stats.geometryPoolMeshes >= 1u);
        CHECK(stats.geometryPoolMeshes <= 5u);

        peakBytesWithCompaction = std::max(peakBytesWithCompaction, stats.geometryPoolBytes);
    }

    // Regelmaessig: ueber 40 Frames mehrere Compactions, aber nicht pro Frame.
    CHECK(compactions >= 2u);
    CHECK(compactions <= 8u);
    CHECK(rebuilds == rebuildsWithoutCompaction + compactions);

    // Der verdichtete Pool waechst nicht mit dem Szenenwechsel mit: seine
    // Kapazitaet bleibt deutlich unter der ohne Intervall.
    CHECK(peakBytesWithCompaction < peakBytesWithoutCompaction);

    const std::string text = FormatRender3dStats(GetLastRender3dStats());
    CHECK(text.find("compact=") != std::string::npos);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("Compaction entscheidet pro Puffer in Bytes",
          "[render3d][cache][compaction][balance]") {
    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl pool balance test";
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

    Material material;
    material.setAlbedo(Color{150, 170, 190, 255});

    constexpr int kMeshCount = 12;
    std::vector<Mesh> meshes;
    meshes.reserve(kMeshCount);
    for (int index = 0; index < kMeshCount; ++index) meshes.push_back(MakeChurnMesh(index));

    Render3dSettings settings = MakeTestSettings();
    settings.meshGraceFrames = 1;
    settings.poolCompactionFrames = 1;

    // Phase A: pro Frame ein neues Mesh, Karenzzeit 1. Nach sieben Frames stehen
    // 170 tote Vertexe und 480 tote Indizes im Pool. Die alte Indexregel (ab 512
    // Indizes) haelt das fuer verdichtungswuerdig; die Byte-Bilanz nicht: 1920
    // tote Index-Bytes und 16320 tote Vertex-Bytes bleiben unter der
    // Untergrenze von 16 KiB pro Puffer.
    for (u64 frame = 0; frame < 7u; ++frame) {
        Batch3d batch;
        batch.addInstance(meshes[static_cast<std::size_t>(frame)], mat4(1.0f), &material);

        BeginFrame3d(settings);
        SubmitBatch3d(batch);
        EndFrame3d();

        const Render3dStats stats = GetLastRender3dStats();
        // Nur der Erstaufbau: kein Intervall-Compaction unter der Byte-Untergrenze.
        CHECK(stats.geometryPoolRebuilds == 1u);
        CHECK(stats.geometryPoolCompactions == 0u);
    }

    const Render3dStats grown = GetLastRender3dStats();
    CHECK(grown.geometryPoolAppends == 6u);

    // Phase B: zwei weitere Meshes. Jetzt stehen 22848 Byte im Vertex-Puffer tot -
    // der Vertex-Puffer entscheidet allein, obwohl der Index-Puffer mit 2688
    // Byte totem Raum weit unter seiner Untergrenze bleibt.
    for (u64 frame = 7u; frame < 9u; ++frame) {
        Batch3d batch;
        batch.addInstance(meshes[static_cast<std::size_t>(frame)], mat4(1.0f), &material);

        BeginFrame3d(settings);
        SubmitBatch3d(batch);
        EndFrame3d();
    }

    const Render3dStats compacted = GetLastRender3dStats();
    CHECK(compacted.geometryPoolCompactions == 1u);
    CHECK(compacted.geometryPoolRebuilds == 2u);

    // Der Compaction gibt Kapazitaet zurueck: der Pool ist nach der Bilanz
    // deutlich kleiner als vorher.
    CHECK(compacted.geometryPoolBytes < grown.geometryPoolBytes);

    DestroyMainWindow();
    Terminate();
}
