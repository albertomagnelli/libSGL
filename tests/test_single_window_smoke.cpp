// Single-Window-Smoke-Test: Fenster -> InputState -> Gameplay-System ->
// 2D/3D-Extraktion -> HUD. Der Test laeuft headless (unsichtbares Fenster) und
// ueberspringt sich ohne DISPLAY bzw. ohne OpenGL-Kontext.

#include <catch_amalgamated.hpp>

#include <cstdlib>
#include <memory>
#include <vector>

#include <sgl/Window.hpp>
#include <sgl/engine.hpp>

using namespace sgl;

namespace {

struct PlayerController {
    f32 speed{10.0f};
};

Mesh MakeTriangle() {
    Mesh mesh;
    mesh.setName("smoke triangle");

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

}  // namespace

TEST_CASE("Single-Window-Smoke-Test: Input, 2D/3D und HUD", "[window][smoke]") {
    if (std::getenv("DISPLAY") == nullptr) {
        SKIP("DISPLAY ist nicht gesetzt.");
    }

    DestroyMainWindow();

    WindowHints hints;
    hints.width = 128;
    hints.height = 128;
    hints.title = "sgl single window smoke test";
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
    REQUIRE(HasMainWindow());
    REQUIRE(GetMainWindow() == window);

    scene::Scene scene("Smoke");
    engine::FrameGraph graph;
    auto renderSystem = engine::RegisterRenderSystem(scene.world, scene, graph);
    REQUIRE(renderSystem != nullptr);

    // Genau eine Input-Quelle: der Test setzt den zentralen InputState, die
    // Gameplay-Systeme lesen ausschliesslich daraus.
    engine::InputState input;
    input.move = vec2(1.0f, 0.0f);
    scene.world.set<engine::InputState>(input);

    scene.createEntity("Camera")
        .set<engine::Camera>(engine::Camera{.camera3d = Camera3d{.position = vec3(0.0f, 0.0f, 3.0f),
                                                                 .target = vec3(0.0f, 0.0f, 0.0f)},
                                            .is3d = true,
                                            .primary = true});

    auto mesh = std::make_shared<Mesh>(MakeTriangle());
    auto material = std::make_shared<Material>();
    material->setAlbedo(Color{200, 180, 120, 255});

    auto entity = scene.createEntity("Triangle");
    entity.set<scene::Transform>(scene::Transform{});
    entity.set<engine::MeshRenderer>(
        engine::MeshRenderer{.mesh = mesh, .material = material});
    entity.add<engine::StaticRender>();
    entity.set<PlayerController>(PlayerController{});

    auto hud = scene.createEntity("Hud");
    hud.set<scene::Transform>(scene::Transform{.position = vec3(4.0f, 4.0f, 0.0f)});
    hud.set<engine::Text2d>(engine::Text2d{.text = "SMOKE", .size = 12.0f, .color = WHITE});

    // 2D-Hintergrund aus dem StaticBatch2d des RenderSystems.
    renderSystem->staticBatch2d().addRectangle(0.0f, 0.0f, 32.0f, 16.0f,
                                               Color{20, 30, 40, 255});

    // Gameplay-System: liest nur InputState und bewegt die Entity.
    scene.world.system<scene::Transform, const PlayerController>("SmokeMovement")
        .kind(flecs::OnUpdate)
        .each([&scene](flecs::entity, scene::Transform& transform,
                       const PlayerController& controller) {
            const engine::InputState& state = scene.world.get<engine::InputState>();
            if (glm::length(state.move) <= 0.0f) return;

            const vec2 movement = glm::normalize(state.move) * controller.speed * 0.016f;
            transform.position += vec3(movement, 0.0f);
        });

    scene.world.progress();
    CHECK(entity.get<scene::Transform>().position.x > 0.0f);

    Render3dSettings settings;
    settings.camera.position = vec3(0.0f, 0.0f, 3.0f);
    settings.camera.target = vec3(0.0f, 0.0f, 0.0f);
    settings.shadows.mode = ShadowMode::None;
    settings.frustumCulling = false;
    settings.gpuCulling = false;
    settings.bindlessTextures = false;
    settings.gpuTiming = false;
    settings.msaaSamples = SampleCount::One;

    graph.setViewport({128.0f, 128.0f});
    graph.beginFrame(settings);
    renderSystem->onRender(scene, graph);
    graph.endFrame();

    const Render3dStats stats = GetLastRender3dStats();
    CHECK(stats.instances >= 1u);
    CHECK(stats.vertices > 0u);
    CHECK_FALSE(FormatRender2dStats(GetLastRender2dStats()).empty());

    DestroyMainWindow();
    Terminate();
}
