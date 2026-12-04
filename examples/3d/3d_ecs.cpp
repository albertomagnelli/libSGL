// 3D ECS · Single Window + InputSystem + RenderSystem
//
// Ein statischer Boden, ein dynamischer Spieler und viele Wuerfel-Instanzen.
// Kamera und Bewegung lesen ausschliesslich den zentralen engine::InputState.

#include <sgl/engine.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <span>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

#include <sgl/DefaultFont.hpp>
#include <sgl/Image.hpp>

namespace {

struct CameraController {
    float yaw{180.0f};
    float pitch{-17.3f};
    float sensitivity{80.0f};
};

struct PlayerController {
    float speed{5.0f};
};

void AddQuad(std::vector<sgl::MeshVertex>& vertices, std::vector<u32>& indices,
             const vec3& normal, const vec3& a, const vec3& b,
             const vec3& c, const vec3& d) {
    const u32 base = static_cast<u32>(vertices.size());

    for (const vec3& position : {a, b, c, d}) {
        sgl::MeshVertex vertex;
        vertex.setPosition(position);
        vertex.setNormal(normal);
        vertex.setUv({position.x + 0.5f, position.y + 0.5f});
        vertex.setTangent({1.0f, 0.0f, 0.0f, 1.0f});
        vertices.push_back(vertex);
    }

    indices.insert(indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
}

std::shared_ptr<sgl::Mesh> MakeUnitCubeMesh() {
    auto mesh = std::make_shared<sgl::Mesh>();
    mesh->setName("unit_cube");

    std::vector<sgl::MeshVertex> vertices;
    std::vector<u32> indices;
    vertices.reserve(24);
    indices.reserve(36);

    constexpr float h = 0.5f;

    AddQuad(vertices, indices, {1.0f, 0.0f, 0.0f}, {h, -h, -h}, {h, -h, h}, {h, h, h}, {h, h, -h});
    AddQuad(vertices, indices, {-1.0f, 0.0f, 0.0f}, {-h, -h, h}, {-h, -h, -h}, {-h, h, -h}, {-h, h, h});
    AddQuad(vertices, indices, {0.0f, 1.0f, 0.0f}, {-h, h, -h}, {h, h, -h}, {h, h, h}, {-h, h, h});
    AddQuad(vertices, indices, {0.0f, -1.0f, 0.0f}, {-h, -h, h}, {h, -h, h}, {h, -h, -h}, {-h, -h, -h});
    AddQuad(vertices, indices, {0.0f, 0.0f, 1.0f}, {-h, -h, h}, {h, -h, h}, {h, h, h}, {-h, h, h});
    AddQuad(vertices, indices, {0.0f, 0.0f, -1.0f}, {h, -h, -h}, {-h, -h, -h}, {-h, h, -h}, {h, h, -h});

    mesh->setVertices(std::move(vertices));
    mesh->setIndices(std::move(indices));
    return mesh;
}

std::shared_ptr<sgl::Material> MakeMaterial(const sgl::Color& albedo, float roughness) {
    auto material = std::make_shared<sgl::Material>();
    material->setAlbedo(albedo);
    material->setMetallic(0.0f);
    material->setRoughness(roughness);
    return material;
}

sgl::engine::MeshRenderer MakeMeshRenderer(std::shared_ptr<sgl::Mesh> mesh,
                                           std::shared_ptr<sgl::Material> material) {
    sgl::engine::MeshRenderer renderer;
    renderer.mesh = std::move(mesh);
    renderer.material = std::move(material);
    renderer.castShadow = true;
    renderer.visible = true;
    return renderer;
}

sgl::Transform MakeTransform(const vec3& position, const vec3& scale = {1.0f, 1.0f, 1.0f}) {
    sgl::Transform transform;
    transform.position = position;
    transform.scale = scale;
    return transform;
}

// Form-Meshes liegen in der Ebene z = 0 (XY-Ebene). Diese Drehung legt sie flach
// auf den Boden.
sgl::Transform MakeGroundTransform(const vec3& position) {
    sgl::Transform transform;
    transform.position = position;
    transform.rotation = glm::angleAxis(glm::radians(-90.0f), vec3(1.0f, 0.0f, 0.0f));
    return transform;
}

vec3 CameraDirection(const CameraController& controller) {
    const float yaw = glm::radians(controller.yaw);
    const float pitch = glm::radians(controller.pitch);
    return {std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw)};
}

}  // namespace

auto main() -> int {
    auto main = sgl::CreateMainWindow(1280, 720, "3D ECS");
    if (!main) {
        std::fprintf(stderr, "Hauptfenster: %s\n", main.error().message.c_str());
        return 1;
    }
    sgl::Window* window = *main;

    sgl::Scene scene("3D ECS");
    sgl::engine::FrameGraph graph;

    auto inputSystem = sgl::engine::RegisterInputSystem(scene.world, scene);
    auto renderSystem = sgl::engine::RegisterRenderSystem(scene.world, scene, graph);

    auto cubeMesh = MakeUnitCubeMesh();
    auto floorMaterial = MakeMaterial(sgl::Color{90, 96, 108, 255}, 0.85f);
    auto playerMaterial = MakeMaterial(sgl::Color{240, 140, 70, 255}, 0.45f);
    auto blockMaterial = MakeMaterial(sgl::Color{120, 200, 240, 255}, 0.65f);

    auto cameraEntity = scene.createEntity("Camera3d");
    sgl::engine::Camera camera;
    camera.is3d = true;
    camera.primary = true;
    camera.camera3d.position = {0.0f, 3.0f, 8.0f};
    camera.camera3d.target = {0.0f, 0.5f, 0.0f};
    cameraEntity.set<sgl::engine::Camera>(camera);
    cameraEntity.set<CameraController>(CameraController{});

    auto sun = scene.createEntity("Sun");
    sgl::engine::Light light;
    light.data.type = sgl::LightType::Directional;
    light.data.direction = {-0.45f, -1.0f, -0.35f};
    light.data.color = {1.0f, 0.97f, 0.92f};
    light.data.intensity = 2.5f;
    sun.set<sgl::engine::Light>(light);

    // Statischer Boden als Einheitsprimitive: kein eigenes Mesh-Asset, das Mesh
    // kommt aus dem Primitive-Cache von Render3d.
    auto floor = scene.createEntity("Floor");
    floor.set<sgl::Transform>(MakeTransform({0.0f, -0.1f, 0.0f}, {18.0f, 0.2f, 18.0f}));
    floor.set<sgl::engine::PrimitiveRenderer>(sgl::engine::PrimitiveRenderer{
        .kind = sgl::PrimitiveKind3d::Cube,
        .material = floorMaterial,
    });
    floor.add<sgl::engine::StaticRender>();

    // Statische Formen als 3D-Meshes: die ShapeDescription ist der Schluessel des
    // Form-Mesh-Caches, beide Pads teilen sich deshalb ein Mesh und eine Pool-Range.
    auto padMaterial = MakeMaterial(sgl::Color{90, 140, 200, 255}, 0.6f);

    auto padA = scene.createEntity("ShapePadA");
    padA.set<sgl::Transform>(MakeGroundTransform({-3.5f, 0.02f, 3.0f}));
    padA.set<sgl::engine::ShapeRenderer>(
        sgl::engine::ShapeRenderer::circle(vec2(0.0f, 0.0f), 1.1f, 24, padMaterial));
    padA.add<sgl::engine::StaticRender>();

    auto padB = scene.createEntity("ShapePadB");
    padB.set<sgl::Transform>(MakeGroundTransform({3.5f, 0.02f, 3.0f}));
    padB.set<sgl::engine::ShapeRenderer>(
        sgl::engine::ShapeRenderer::circle(vec2(0.0f, 0.0f), 1.1f, 24, padMaterial));
    padB.add<sgl::engine::StaticRender>();

    auto strip = scene.createEntity("ShapeStrip");
    strip.set<sgl::Transform>(MakeGroundTransform({0.0f, 0.02f, -3.5f}));
    strip.set<sgl::engine::ShapeRenderer>(sgl::engine::ShapeRenderer::spline(
        std::vector<vec2>{vec2(-3.0f, -1.0f), vec2(-1.0f, 1.2f),
                          vec2(1.0f, -1.2f), vec2(3.0f, 1.0f)},
        0.35f, true, 24, padMaterial));
    strip.add<sgl::engine::StaticRender>();

    // Levelgrenzen als statische Linien-Meshes: dieselbe Tessellation wie die
    // dynamischen 2D-Linien (Joins, Caps, Strichmuster), aber persistent im
    // Geometrie-Pool und per Instanz vervielfaeltigbar.
    auto lineMaterial = MakeMaterial(sgl::Color{230, 210, 140, 255}, 0.5f);

    sgl::LineStyle borderStyle;
    borderStyle.width = 0.18f;
    borderStyle.join  = sgl::LineJoin::Round;

    auto border = scene.createEntity("LevelBorder");
    border.set<sgl::Transform>(MakeGroundTransform({0.0f, 0.03f, 0.0f}));
    border.set<sgl::engine::ShapeRenderer>(sgl::engine::ShapeRenderer::polyline(
        std::vector<vec2>{vec2(-8.0f, -8.0f), vec2(8.0f, -8.0f),
                          vec2(8.0f, 8.0f), vec2(-8.0f, 8.0f)},
        borderStyle, true, lineMaterial));
    border.add<sgl::engine::StaticRender>();

    // Zwei Linien mit identischer Beschreibung teilen sich Mesh und Pool-Range.
    sgl::LineStyle roadStyle;
    roadStyle.width      = 0.12f;
    roadStyle.cap        = sgl::LineCap::Round;
    roadStyle.dashed     = true;
    roadStyle.dashLength = 0.9f;
    roadStyle.gapLength  = 0.6f;

    auto roadA = scene.createEntity("GuideLineA");
    roadA.set<sgl::Transform>(MakeGroundTransform({0.0f, 0.03f, -1.6f}));
    roadA.set<sgl::engine::ShapeRenderer>(
        sgl::engine::ShapeRenderer::line(vec2(-7.0f, 0.0f), vec2(7.0f, 0.0f), roadStyle, lineMaterial));
    roadA.add<sgl::engine::StaticRender>();

    auto roadB = scene.createEntity("GuideLineB");
    roadB.set<sgl::Transform>(MakeGroundTransform({0.0f, 0.03f, 1.6f}));
    roadB.set<sgl::engine::ShapeRenderer>(
        sgl::engine::ShapeRenderer::line(vec2(-7.0f, 0.0f), vec2(7.0f, 0.0f), roadStyle, lineMaterial));
    roadB.add<sgl::engine::StaticRender>();

    // Kurve mit Cap und Join statt als Band.
    auto curve = scene.createEntity("ShapeCurve");
    curve.set<sgl::Transform>(MakeGroundTransform({0.0f, 0.04f, 5.5f}));
    curve.set<sgl::engine::ShapeRenderer>(sgl::engine::ShapeRenderer::splineStroke(
        std::vector<vec2>{vec2(-2.5f, -1.0f), vec2(-0.8f, 1.4f),
                          vec2(0.8f, -1.4f), vec2(2.5f, 1.0f)},
        borderStyle, true, 16, lineMaterial));
    curve.add<sgl::engine::StaticRender>();

    // Kachelebene als ein Mesh: vier Kacheln mit eigenen UVs in die Albedo-Textur
    // des Materials. Die Ebene ist eine persistente Pool-Range und wird ueber
    // Instanzen vervielfaeltigt, statt pro Frame Kommandos zu bauen.
    auto tileMaterial = std::make_shared<sgl::Material>();
    {
        // 8x8-Schachbrett als Albedo-Textur, vier 4x4-Quellen als Kacheln.
        std::vector<u8> pixels;
        pixels.reserve(8 * 8 * 4);
        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < 8; ++x) {
                const sgl::Color color = ((x + y) % 2) == 0 ? sgl::Color{215, 215, 225, 255}
                                                            : sgl::Color{90, 115, 145, 255};
                pixels.push_back(color.r);
                pixels.push_back(color.g);
                pixels.push_back(color.b);
                pixels.push_back(color.a);
            }
        }
        tileMaterial->setAlbedo(
            sgl::Image(8, 8, sgl::ImageFormat::Rgba, std::span<const u8>(pixels)));
    }
    tileMaterial->setRoughness(0.85f);

    const std::vector<sgl::Rectangle> tileSources{
        sgl::Rectangle{0.0f, 0.0f, 4.0f, 4.0f},  sgl::Rectangle{4.0f, 0.0f, 4.0f, 4.0f},
        sgl::Rectangle{0.0f, 4.0f, 4.0f, 4.0f},  sgl::Rectangle{4.0f, 4.0f, 4.0f, 4.0f},
    };

    const std::vector<sgl::ShapeTile> tiles = sgl::MakeShapeTiles(
        vec2(-2.0f, -2.0f), vec2(2.0f, 2.0f), 2, 2, tileSources, vec2(8.0f, 8.0f));

    auto tilemap = scene.createEntity("TilemapPatch");
    tilemap.set<sgl::Transform>(MakeGroundTransform({6.0f, 0.02f, -6.0f}));
    tilemap.set<sgl::engine::ShapeRenderer>(
        sgl::engine::ShapeRenderer::tilemap(tiles, tileMaterial));
    tilemap.add<sgl::engine::StaticRender>();

    auto player = scene.createEntity("Player");
    player.set<sgl::Transform>(MakeTransform({0.0f, 0.5f, 0.0f}));
    player.set<sgl::engine::MeshRenderer>(MakeMeshRenderer(cubeMesh, playerMaterial));
    player.set<PlayerController>(PlayerController{});
    player.add<sgl::engine::DynamicRender>();

    for (int i = 0; i < 120; ++i) {
        auto block = scene.createEntity();

        const int side = 12;
        const int x = i % side;
        const int z = i / side;
        const vec3 position{
            (static_cast<float>(x) - side * 0.5f) * 1.25f,
            0.35f + (static_cast<float>((i * 7) % 5) * 0.18f),
            (static_cast<float>(z) - side * 0.5f) * 1.25f,
        };
        block.set<sgl::Transform>(MakeTransform(position, {0.45f, 0.45f, 0.45f}));
        block.set<sgl::engine::PrimitiveRenderer>(sgl::engine::PrimitiveRenderer{
            .kind = sgl::PrimitiveKind3d::Cube,
            .material = blockMaterial,
        });
        block.add<sgl::engine::DynamicRender>();
    }

    // Statischer 3D-Text: RenderSystem cached das BuildTextMesh-Mesh intern in
    // TextMeshCache3d und zeichnet es als normales 3D-Mesh.
    auto font3d = std::make_shared<sgl::Font3d>(sgl::Font3d::FromMemory(sgl::GetDefaultFontData()));
    auto textMaterial = MakeMaterial(sgl::Color{240, 240, 240, 255}, 0.7f);

    auto textEntity = scene.createEntity("StaticText3d");
    textEntity.set<sgl::Transform>(MakeTransform({-2.6f, 1.8f, -4.0f}, {0.35f, 0.35f, 0.35f}));
    textEntity.set<sgl::engine::Text3d>(sgl::engine::Text3d{
        .font = font3d,
        .text = "Static 3D Text",
        .size = 1.0f,
        .depth = 0.2f,
        .quality = sgl::MeshQuality::Low,
        .material = textMaterial,
    });
    // StaticRender hoelt den Text in den persistenten 3D-Batch: gleiche
    // Instanzplaetze und gleiche Delta-Uploads wie die statischen Meshes.
    textEntity.add<sgl::engine::StaticRender>();

    auto hud = scene.createEntity("Hud");
    hud.set<sgl::Transform>(MakeTransform({20.0f, 20.0f, 0.0f}));
    hud.set<sgl::engine::Text2d>(sgl::engine::Text2d{
        .text = "WASD = Move   Arrows = Look   ESC = Quit",
        .size = 22.0f,
        .color = sgl::WHITE,
    });

    auto hudStats = scene.createEntity("HudStats");
    hudStats.set<sgl::Transform>(MakeTransform({20.0f, 48.0f, 0.0f}));
    hudStats.set<sgl::engine::Text2d>(sgl::engine::Text2d{
        .text = "stats",
        .size = 18.0f,
        .color = sgl::Color{180, 180, 180, 255},
    });

    float frameDelta = 0.0f;

    scene.world.system<sgl::engine::Camera, CameraController>("CameraSystem")
        .kind(flecs::OnUpdate)
        .each([&scene, &frameDelta](flecs::entity, sgl::engine::Camera& camera,
                                    CameraController& controller) {
            const auto& input = scene.world.get<sgl::engine::InputState>();
            controller.yaw += input.look.x * controller.sensitivity * frameDelta;
            controller.pitch = std::clamp(controller.pitch + input.look.y * controller.sensitivity * frameDelta,
                                          -80.0f, 80.0f);
            camera.camera3d.target = camera.camera3d.position + CameraDirection(controller);
        });

    scene.world.system<sgl::Transform, const PlayerController>("PlayerMovement")
        .kind(flecs::OnUpdate)
        .each([&scene, &cameraEntity, &frameDelta](flecs::entity, sgl::Transform& transform,
                                                   const PlayerController& controller) {
            const auto& input = scene.world.get<sgl::engine::InputState>();
            if (glm::length(input.move) <= 0.0f) return;

            const auto& camera = cameraEntity.get<sgl::engine::Camera>().camera3d;
            vec3 forward = camera.target - camera.position;
            forward.y = 0.0f;
            if (glm::length(forward) <= 0.001f) return;

            forward = glm::normalize(forward);
            const vec3 right = glm::normalize(glm::cross({0.0f, 1.0f, 0.0f}, forward));
            const vec3 direction = forward * -input.move.y + right * input.move.x;

            transform.position += glm::normalize(direction) * controller.speed * frameDelta;
        });

    double previous = sgl::GetTime();

    while (!window->isCloseRequested()) {
        sgl::PollEvents();

        const double now = sgl::GetTime();
        frameDelta = static_cast<float>(std::clamp(now - previous, 0.0, 0.1));
        previous = now;

        graph.setViewport({static_cast<float>(sgl::GetRenderWidth()),
                           static_cast<float>(sgl::GetRenderHeight())});
        graph.beginFrame(sgl::Render3dSettings{});

        scene.world.progress(frameDelta);
        scene.world.run_pipeline(scene.renderPipeline(), frameDelta);

        graph.endFrame();

        hudStats.get_mut<sgl::engine::Text2d>().text =
            sgl::FormatRender3dStats(sgl::GetLastRender3dStats());

        if (scene.world.get<sgl::engine::InputState>().quit) {
            window->setCloseRequested(true);
        }

        window->swapBuffers();
    }

    sgl::DestroyMainWindow();
    sgl::Terminate();
    return 0;
}
