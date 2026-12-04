// T34/T35/T36 mit geladenen Assets: Model-Meshes und 3D-Text aus der
// eingebetteten Schrift laufen durch den persistenten Geometrie-Pool. Ein Asset
// wird einmal hochgeladen und danach nur noch aus dem Pool gezeichnet.

#include <catch_amalgamated.hpp>

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <sgl/AssetRegistry.hpp>
#include <sgl/DefaultFont.hpp>
#include <sgl/MeshFont.hpp>
#include <sgl/MeshVertex.hpp>
#include <sgl/Model.hpp>
#include <sgl/Render3d.hpp>
#include <sgl/Window.hpp>
#include <sgl/engine/FrameGraph.hpp>
#include <sgl/engine/RenderComponents.hpp>
#include <sgl/engine/RenderSystem.hpp>
#include <sgl/scene/Scene.hpp>

using namespace sgl;

namespace {

Window* CreateAssetWindow(const char* title) {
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

Render3dSettings AssetSettings() {
    Render3dSettings settings;
    settings.camera.position = vec3(0.0f, 0.0f, 6.0f);
    settings.camera.target = vec3(0.0f, 0.0f, 0.0f);
    settings.shadows.mode = ShadowMode::None;
    settings.frustumCulling = false;
    settings.gpuCulling = false;
    settings.bindlessTextures = false;
    settings.gpuTiming = false;
    settings.msaaSamples = SampleCount::One;
    settings.meshGraceFrames = 120;
    settings.poolCompactionFrames = 0;
    return settings;
}

// Laedt ein Model-Asset oder liefert nullptr, wenn es fehlt oder nicht lesbar ist.
const Model* LoadModelAsset(const std::string& filename) {
    static std::unordered_map<std::string, Model> models;
    static std::unordered_set<std::string> failed;

    if (models.contains(filename)) return &models.at(filename);
    if (failed.contains(filename)) return nullptr;

    const auto path = std::filesystem::path(SGL_TEST_MODEL_RESOURCES) / filename;
    if (!std::filesystem::exists(path)) {
        failed.insert(filename);
        return nullptr;
    }

    auto result = ModelIO::Load(path);
    if (!result) {
        failed.insert(filename);
        return nullptr;
    }

    models.emplace(filename, std::move(*result));
    return &models.at(filename);
}

// Alle Meshes eines Modells, die gezeichnet werden koennen.
std::vector<const Mesh*> DrawableMeshes(const Model& model) {
    std::vector<const Mesh*> meshes;
    for (const Mesh& mesh : model.getMeshes()) {
        if (mesh.getVertices().empty() || mesh.getIndices().empty()) continue;
        meshes.push_back(&mesh);
    }
    return meshes;
}

std::size_t CountMesh(const std::vector<const Mesh*>& meshes, const Mesh* needle) {
    std::size_t found = 0;
    for (const Mesh* mesh : meshes) {
        if (mesh == needle) ++found;
    }
    return found;
}

std::shared_ptr<Mesh> CopyMesh(const Mesh& source) {
    auto copy = std::make_shared<Mesh>(source);
    copy->setName(source.getName() + "_copy");
    return copy;
}

}  // namespace

TEST_CASE("Model-Meshes werden einmal hochgeladen und dann persistent gezeichnet",
          "[drawapi][assets][model]") {
    const Model* model = LoadModelAsset("character.glb");
    if (model == nullptr) SKIP("Model-Asset character.glb nicht verfuegbar");

    Window* window = CreateAssetWindow("sgl asset model test");
    if (window == nullptr) SKIP("Kein OpenGL-Kontext verfuegbar");
    REQUIRE(window != nullptr);

    const std::vector<const Mesh*> meshes = DrawableMeshes(*model);
    REQUIRE_FALSE(meshes.empty());

    const Render3dSettings settings = AssetSettings();

    // Ein persistentes Batch: dasselbe Batch wird unveraendert pro Frame
    // eingereicht, genau wie die Engine es fuer eine statische Szene tut.
    Batch3d batch;
    for (const Mesh* mesh : meshes) {
        batch.addInstance(*mesh, mat4(1.0f), mesh->getMaterial().get());
    }
    REQUIRE(batch.getInstanceCount() == meshes.size());

    u64 rebuildsAfterFirst = 0;
    for (u64 frame = 0; frame < 4u; ++frame) {
        BeginFrame3d(settings);
        SubmitBatch3d(batch);
        EndFrame3d();

        const Render3dStats stats = GetLastRender3dStats();
        CHECK(stats.instances == meshes.size());
        CHECK(stats.drawCalls >= meshes.size());

        if (frame == 0u) {
            // Erstes Hochladen: ein Neuaufbau, keine Cache-Treffer.
            CHECK(stats.geometryPoolRebuilds == 1u);
            CHECK(stats.geometryPoolCacheHits == 0u);
            rebuildsAfterFirst = stats.geometryPoolRebuilds;
        } else {
            // Kein weiteres Hochladen: das Frame-Layout wird aus dem Cache
            // wiederholt, der Pool gar nicht erst durchlaufen.
            CHECK(stats.geometryPoolRebuilds == rebuildsAfterFirst);
            CHECK(stats.geometryPoolAppends == 0u);
            CHECK(stats.geometryPoolUpdates == 0u);
            CHECK(stats.frameLayoutCacheHits > 0u);
        }

        CHECK(stats.geometryPoolMeshes == meshes.size());
    }

    // Die Draw-Bereiche des letzten Frames liegen auf den Meshes des Modells.
    const std::vector<DrawRangeInfo3d> ranges = GetRender3dDrawRanges();
    CHECK_FALSE(ranges.empty());

    for (const DrawRangeInfo3d& range : ranges) {
        CHECK(range.mesh != nullptr);
        CHECK(range.indexCount > 0u);
        CHECK(CountMesh(meshes, range.mesh) == 1u);
    }

    for (const Mesh* mesh : meshes) {
        bool covered = false;
        for (const DrawRangeInfo3d& range : ranges) {
            if (range.mesh == mesh) covered = true;
        }
        CHECK(covered);
    }

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("Engine zeichnet Model-Meshes ueber statische ECS-Instanzen",
          "[drawapi][assets][model][ecs]") {
    // Ein Modell mit mehreren Meshes: der Pool soll pro Mesh, nicht pro Instanz
    // wachsen.
    const Model* model = LoadModelAsset("zombie.fbx");
    if (model == nullptr) SKIP("Model-Asset zombie.fbx nicht verfuegbar");

    Window* window = CreateAssetWindow("sgl asset model ecs test");
    if (window == nullptr) SKIP("Kein OpenGL-Kontext verfuegbar");
    REQUIRE(window != nullptr);

    const std::vector<const Mesh*> source = DrawableMeshes(*model);
    REQUIRE(source.size() >= 2u);

    scene::Scene scene("AssetModelScene");
    engine::FrameGraph graph;
    engine::RenderSystem renderSystem;

    // Zwei Instanzen pro Modell-Mesh: dieselbe Geometrie, zwei Transformate.
    std::size_t entityCount = 0;
    for (std::size_t index = 0; index < source.size(); ++index) {
        auto mesh = CopyMesh(*source[index]);
        auto material = std::make_shared<Material>();
        material->setAlbedo(Color{180, 190, 200, 255});

        for (u32 copy = 0u; copy < 2u; ++copy) {
            auto entity = scene.createEntity("model_" + std::to_string(index) + "_" +
                                             std::to_string(copy));
            scene::Transform transform;
            transform.position = vec3(static_cast<f32>(index) * 1.5f,
                                      static_cast<f32>(copy) * 1.5f, 0.0f);
            entity.set<scene::Transform>(transform);
            entity.set<engine::MeshRenderer>(
                engine::MeshRenderer{.mesh = mesh, .material = material});
            entity.add<engine::StaticRender>();
            ++entityCount;
        }
    }

    const Render3dSettings settings = AssetSettings();

    u64 rebuildsAfterFirst = 0;
    for (u64 frame = 0; frame < 4u; ++frame) {
        graph.beginFrame(settings);
        renderSystem.onRender(scene, graph);
        graph.endFrame();

        const Render3dStats stats = GetLastRender3dStats();

        CHECK(renderSystem.staticBatch3d().getInstanceCount() == entityCount);
        CHECK(renderSystem.getBatch3d().getInstanceCount() == 0u);
        CHECK(stats.instances == entityCount);

        if (frame == 0u) {
            CHECK(stats.geometryPoolRebuilds == 1u);
            rebuildsAfterFirst = stats.geometryPoolRebuilds;
        } else {
            CHECK(stats.geometryPoolRebuilds == rebuildsAfterFirst);
            CHECK(stats.geometryPoolAppends == 0u);
        }

        // Ein Pool-Eintrag pro Modell-Mesh, nicht pro Instanz.
        CHECK(stats.geometryPoolMeshes == source.size());
    }

    // Zwei Instanzen desselben Meshes teilen sich denselben Index-Range.
    const std::vector<DrawRangeInfo3d> ranges = GetRender3dDrawRanges();
    CHECK_FALSE(ranges.empty());
    for (const DrawRangeInfo3d& range : ranges) {
        CHECK(range.instanceCount >= 1u);
        CHECK(range.indexCount > 0u);
    }

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("3D-Text aus der eingebetteten Schrift bleibt im Cache und im Pool",
          "[drawapi][assets][text3d]") {
    Window* window = CreateAssetWindow("sgl asset text3d test");
    if (window == nullptr) SKIP("Kein OpenGL-Kontext verfuegbar");
    REQUIRE(window != nullptr);

    auto font = std::make_shared<Font3d>(Font3d::FromMemory(GetDefaultFontData()));
    REQUIRE(font->isValid());

    scene::Scene scene("AssetTextScene");
    engine::FrameGraph graph;
    engine::RenderSystem renderSystem;

    auto makeText = [&](std::string name, std::string text, vec3 position) {
        auto entity = scene.createEntity(std::move(name));
        scene::Transform transform;
        transform.position = position;
        entity.set<scene::Transform>(transform);
        entity.set<engine::Text3d>(engine::Text3d{
            .font = font,
            .text = std::move(text),
            .size = 1.0f,
            .depth = 0.2f,
            .quality = MeshQuality::Low,
            .material = nullptr,
            .visible = true,
        });
        entity.add<engine::StaticRender>();
        return entity;
    };

    auto first = makeText("Title", "Hallo Welt", vec3(-2.0f, 1.0f, 0.0f));
    auto label = makeText("Label", "Hallo Welt", vec3(-2.0f, 0.0f, 0.0f));

    Render3dSettings settings = AssetSettings();

    u64 rebuildsAfterFirst = 0;
    for (u64 frame = 0; frame < 4u; ++frame) {
        graph.beginFrame(settings);
        renderSystem.onRender(scene, graph);
        graph.endFrame();

        const Render3dStats stats = GetLastRender3dStats();

        // Derselbe Text bei derselben Font: eine Mesh-Cache-Instanz, zwei
        // ECS-Instanzen. Statische Texte laufen ueber den persistenten Batch.
        CHECK(renderSystem.textMeshCacheSize() == 1u);
        CHECK(renderSystem.staticBatch3d().getInstanceCount() == 2u);
        CHECK(renderSystem.getBatch3d().getInstanceCount() == 0u);
        CHECK(stats.instances == 2u);

        if (frame == 0u) {
            CHECK(stats.geometryPoolRebuilds == 1u);
            rebuildsAfterFirst = stats.geometryPoolRebuilds;
        } else {
            CHECK(stats.geometryPoolRebuilds == rebuildsAfterFirst);
            CHECK(stats.geometryPoolAppends == 0u);
            CHECK(stats.frameLayoutCacheHits > 0u);
        }

        CHECK(stats.geometryPoolMeshes == 1u);
    }

    // Ein geaenderter Text bringt ein neues Mesh: der Pool haengt es an, ohne
    // den bestehenden Eintrag neu aufzubauen.
    first.set<engine::Text3d>(engine::Text3d{
        .font = font,
        .text = "Hallo Welt!",
        .size = 1.0f,
        .depth = 0.2f,
        .quality = MeshQuality::Low,
        .material = nullptr,
        .visible = true,
    });
    first.add<engine::RenderDirty>();

    graph.beginFrame(settings);
    renderSystem.onRender(scene, graph);
    graph.endFrame();

    const Render3dStats changed = GetLastRender3dStats();
    CHECK(renderSystem.textMeshCacheSize() == 2u);
    CHECK(renderSystem.staticBatch3d().getInstanceCount() == 2u);
    CHECK(changed.geometryPoolRebuilds == rebuildsAfterFirst);
    CHECK(changed.geometryPoolAppends == 1u);
    // Beide Texte sind noch im Bild: zwei Meshes im Pool.
    CHECK(changed.geometryPoolMeshes == 2u);

    // Der zweite Text entfaellt: nach der Karenzzeit bleibt nur das Mesh des
    // ersten Textes uebrig.
    label.destruct();

    settings.meshGraceFrames = 0;
    graph.beginFrame(settings);
    renderSystem.onRender(scene, graph);
    graph.endFrame();

    const Render3dStats pruned = GetLastRender3dStats();
    CHECK(renderSystem.staticBatch3d().getInstanceCount() == 1u);
    CHECK(pruned.instances == 1u);
    CHECK(pruned.geometryPoolMeshes == 1u);
    CHECK(pruned.geometryPoolEvictions > 0u);
    CHECK(pruned.geometryPoolRebuilds == rebuildsAfterFirst);

    DestroyMainWindow();
    Terminate();
}

TEST_CASE("MeshFont-Datei laeuft als Asset durch den persistenten 3D-Text-Pfad",
          "[drawapi][assets][text3d][file]") {
    Window* window = CreateAssetWindow("sgl asset meshfont test");
    if (window == nullptr) SKIP("Kein OpenGL-Kontext verfuegbar");
    REQUIRE(window != nullptr);

    // Aus der eingebetteten Schrift eine .sglfont-Datei backen und als Datei
    // zurueckladen: das gezeichnete Asset ist die Datei, nicht der eingebettete
    // Vorrat.
    const std::filesystem::path directory =
        std::filesystem::temp_directory_path() / "sgl-meshfont-asset-test";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    const std::filesystem::path file = directory / "level.sglfont";

    {
        Font3d baked = Font3d::FromMemory(GetDefaultFontData());
        REQUIRE(baked.isValid());
        baked.saveBinary(file, 0.2f, MeshQuality::Low);
    }
    REQUIRE(std::filesystem::exists(file));

    auto font = std::make_shared<Font3d>(Font3d::FromFile(file));
    REQUIRE(font->isValid());
    CHECK(font->getGlyphCount() > 0u);

    // AssetRegistry: das Font-Asset traegt eine stabile ID mit Generation.
    AssetRegistry assets;
    const AssetId fontId = assets.add("fonts/level.sglfont");
    CHECK(fontId.isValid());
    CHECK(assets.contains(fontId));
    CHECK(assets.name(fontId) == "fonts/level.sglfont");

    scene::Scene scene("MeshFontAssetScene");
    engine::FrameGraph graph;
    engine::RenderSystem renderSystem;

    auto entity = scene.createEntity("Sign");
    scene::Transform transform;
    transform.position = vec3(-2.0f, 0.5f, 0.0f);
    entity.set<scene::Transform>(transform);
    entity.set<engine::Text3d>(engine::Text3d{
        .font = font,
        .text = "Hallo Welt",
        .size = 1.0f,
        .depth = 0.2f,
        .quality = MeshQuality::Low,
        .material = nullptr,
        .visible = true,
    });
    entity.add<engine::StaticRender>();

    const Render3dSettings settings = AssetSettings();

    u64 rebuildsAfterFirst = 0;
    for (u64 frame = 0; frame < 3u; ++frame) {
        graph.beginFrame(settings);
        renderSystem.onRender(scene, graph);
        graph.endFrame();

        const Render3dStats stats = GetLastRender3dStats();

        // Das geladene Font-Asset verhaelt sich wie jedes andere Asset: ein
        // Mesh-Cache-Eintrag, ein Pool-Mesh, danach nur Instanzen.
        CHECK(renderSystem.textMeshCacheSize() == 1u);
        CHECK(renderSystem.staticBatch3d().getInstanceCount() == 1u);
        CHECK(stats.instances == 1u);

        if (frame == 0u) {
            CHECK(stats.geometryPoolRebuilds == 1u);
            rebuildsAfterFirst = stats.geometryPoolRebuilds;
        } else {
            CHECK(stats.geometryPoolRebuilds == rebuildsAfterFirst);
            CHECK(stats.geometryPoolAppends == 0u);
            CHECK(stats.frameLayoutCacheHits > 0u);
        }

        CHECK(stats.geometryPoolMeshes == 1u);
    }

    // Der Draw-Bereich nennt ein echtes Text-Mesh: Inhaltart Text, Dreiecke,
    // Schatten uber das Material.
    const std::vector<DrawRangeInfo3d> ranges = GetRender3dDrawRanges();
    REQUIRE(ranges.size() == 1u);
    CHECK(ranges[0].mesh != nullptr);
    CHECK(ranges[0].contentKind == RenderContentKind::Text);
    CHECK(ranges[0].drawMode == RenderDrawMode3d::Triangles);
    CHECK(ranges[0].castsShadow);
    CHECK(ranges[0].indexCount > 0u);

    // Die AssetId des Font-Assets bleibt gueltig, solange das Asset lebt.
    CHECK(assets.contains(fontId));
    CHECK(assets.remove(fontId));
    CHECK_FALSE(assets.contains(fontId));

    std::filesystem::remove_all(directory);
    DestroyMainWindow();
    Terminate();
}
