// 2D ECS · Single Window + InputSystem + RenderSystem
//
// WASD/Pfeile bewegen eine Sprite-Instanz, ESC beendet. Die Szene liegt in
// flecs; Input wird zentral vom Hauptfenster in engine::InputState uebersetzt.

#include <sgl/engine.hpp>
#include <sgl/StaticBatch2d.hpp>

#include <algorithm>
#include <cstdio>
#include <memory>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

namespace {

struct PlayerController {
    float speed{260.0f};
};

sgl::Transform MakeTransform(const vec3& position, const vec3& scale = {1.0f, 1.0f, 1.0f}) {
    sgl::Transform transform;
    transform.position = position;
    transform.scale = scale;
    return transform;
}

}  // namespace

auto main() -> int {
    auto main = sgl::CreateMainWindow(1280, 720, "2D ECS");
    if (!main) {
        std::fprintf(stderr, "Hauptfenster: %s\n", main.error().message.c_str());
        return 1;
    }
    sgl::Window* window = *main;

    sgl::Scene scene("2D ECS");
    sgl::engine::FrameGraph graph;

    auto inputSystem = sgl::engine::RegisterInputSystem(scene.world, scene);
    auto renderSystem = sgl::engine::RegisterRenderSystem(scene.world, scene, graph);

    // 2D-Kamera in Pixelkoordinaten: RenderSystem nutzt dann Identity-View.
    sgl::engine::Camera camera;
    camera.is3d = false;
    camera.primary = true;
    camera.pixelSpace = true;
    scene.createEntity("Camera2d").set<sgl::engine::Camera>(camera);

    // Statischer 2D-Hintergrund: RenderSystem besitzt den StaticBatch2d, baut ihn
    // und reicht ihn pro Frame als Batch ein.
    auto& level = renderSystem->staticBatch2d();
    level.addRectangle(0.0f, 0.0f, 1280.0f, 720.0f, sgl::Color{24, 28, 38, 255});
    level.addRectangle(80.0f, 520.0f, 1120.0f, 120.0f, sgl::Color{42, 54, 72, 255});
    level.addCircle({640.0f, 360.0f}, 180.0f, sgl::Color{36, 44, 60, 255});
    const std::vector<vec2> levelRidge{{80.0f, 520.0f}, {360.0f, 430.0f}, {640.0f, 500.0f},
                                            {920.0f, 420.0f}, {1200.0f, 520.0f}};

    // Linienstil: runde Ecken an der Gratlinie, gestrichelte Weglinie und ein
    // Polygon-Umriss als eigenes Kommando. Alles laeuft ueber dieselbe
    // Strich-Tessellation wie die dynamischen 2D-Linien.
    sgl::LineStyle ridgeStyle;
    ridgeStyle.width = 4.0f;
    ridgeStyle.join  = sgl::LineJoin::Round;
    level.addPolyline(levelRidge, sgl::Color{120, 170, 220, 255}, ridgeStyle);

    sgl::LineStyle pathStyle;
    pathStyle.width      = 3.0f;
    pathStyle.cap        = sgl::LineCap::Round;
    pathStyle.dashed     = true;
    pathStyle.dashLength = 16.0f;
    pathStyle.gapLength  = 10.0f;

    const std::vector<vec2> levelPath{{140.0f, 470.0f}, {420.0f, 330.0f}, {700.0f, 400.0f},
                                      {980.0f, 300.0f}, {1140.0f, 380.0f}};
    level.addPolyline(levelPath, sgl::Color{232, 202, 122, 230}, pathStyle);

    const std::vector<vec2> levelPad{{560.0f, 250.0f}, {720.0f, 250.0f}, {720.0f, 340.0f},
                                     {560.0f, 340.0f}};
    level.addPolygonOutline(levelPad, sgl::Color{200, 220, 255, 210}, pathStyle);

    // HUD-Text.
    auto hud = scene.createEntity("Hud");
    hud.set<sgl::Transform>(MakeTransform({20.0f, 20.0f, 0.0f}));
    hud.set<sgl::engine::Text2d>(sgl::engine::Text2d{
        .text = "WASD = Move   ESC = Quit",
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

    // Spieler-Sprite aus einem prozeduralen CPU-Bild.
    sgl::Image image(64, 64, sgl::ImageFormat::Rgba);
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            const bool ring = ((x / 8) + (y / 8)) % 2 == 0;
            image.setChannel(x, y, 0, ring ? 240 : 60);
            image.setChannel(x, y, 1, 140);
            image.setChannel(x, y, 2, ring ? 80 : 220);
            image.setChannel(x, y, 3, 255);
        }
    }

    auto player = scene.createEntity("Player");
    player.set<sgl::Transform>(MakeTransform({640.0f, 360.0f, 0.0f}));
    player.set<sgl::engine::SpriteRenderer>(
        sgl::engine::SpriteRenderer::fromImage(image, sgl::Color{255, 255, 255, 255}));
    player.set<PlayerController>(PlayerController{});
    player.add<sgl::engine::DynamicRender>();

    float frameDelta = 0.0f;

    scene.world.system<sgl::Transform, const PlayerController>("PlayerMovement")
        .kind(flecs::OnUpdate)
        .each([&scene, &frameDelta](flecs::entity, sgl::Transform& transform,
                                    const PlayerController& controller) {
            const auto& input = scene.world.get<sgl::engine::InputState>();
            if (glm::length(input.move) > 0.0f) {
                const vec2 movement =
                    glm::normalize(input.move) * controller.speed * frameDelta;
                transform.position += vec3(movement, 0.0f);
            }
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
            sgl::FormatRender2dStats(sgl::GetLastRender2dStats());

        if (scene.world.get<sgl::engine::InputState>().quit) {
            window->setCloseRequested(true);
        }

        window->swapBuffers();
    }

    sgl::DestroyMainWindow();
    sgl::Terminate();
    return 0;
}
