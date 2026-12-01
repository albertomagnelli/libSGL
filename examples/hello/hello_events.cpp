// EventBus: eigenes Event, Kollision und verzögertes dispatch().
#include <sgl/engine.hpp>

#include <cstdio>
#include <memory>

struct ScoreEvent {
    int points{0};
};

int main() {
    sgl::App::Config config;
    config.window.clientApi=sgl::ClientApi::OpenGL;
    config.window.contextApi=sgl::ContextApi::Native;
    config.window.width = 800;
    config.window.height = 600;
    config.window.title = "Hello Events";
    config.useScene = true;

    auto app = sgl::App::Create(config);
    if (!app) return 1;
    auto& scene = *app.value()->getScene();

    scene.events.on<ScoreEvent>(
        [](const ScoreEvent& event) { std::printf("Score +%d\n", event.points); });
    scene.events.on<sgl::CollisionEnter>(
        [&](const sgl::CollisionEnter&) { scene.events.post(ScoreEvent{10}); });

    const flecs::entity floor = scene.world.entity("Floor");
    floor.set<sgl::Transform>(sgl::Transform{});
    floor.set<sgl::engine::Collider2d>(sgl::engine::Collider2d{});
    floor.get_mut<sgl::Transform>().position = glm::vec3(0.0f, 100.0f, 0.0f);
    floor.get_mut<sgl::engine::Collider2d>().shape =
        sgl::Aabb2d{.min = glm::vec2(-100.0f, 0.0f), .max = glm::vec2(100.0f, 10.0f)};

    const flecs::entity ball = scene.world.entity("Ball");
    ball.set<sgl::Transform>(sgl::Transform{});
    ball.set<sgl::engine::Collider2d>(sgl::engine::Collider2d{});
    ball.set<sgl::engine::Rigidbody2d>(sgl::engine::Rigidbody2d{});
    ball.get_mut<sgl::engine::Collider2d>().shape =
        sgl::Aabb2d{.min = glm::vec2(-10.0f), .max = glm::vec2(10.0f)};

    (void)sgl::engine::RegisterPhysicsSystem(scene.world, scene);

    auto batch = std::make_shared<sgl::Batch2d>();
    f32 elapsed = 0.0f;
    app.value()->onUpdate = [&](sgl::Scene& s, const f32 dt) {
        elapsed += dt;
        s.events.dispatch(); // ScoreEvent aus dem Fixed-Update zustellen
        if (elapsed > 3.0f) app.value()->requestExit();
    };
    app.value()->onRender = [batch, &scene, ball](sgl::Scene&,
                                                  sgl::engine::FrameGraph& graph) {
        const glm::vec3 position = ball.get<sgl::Transform>().position;
        sgl::BeginBatch2d(batch.get());
        sgl::DrawRectangle(sgl::Rectangle{-100.0f, 100.0f, 200.0f, 10.0f},
                           sgl::Color{80, 120, 180, 255});
        sgl::DrawRectangle(
            sgl::Rectangle{position.x - 10.0f, position.y - 10.0f, 20.0f, 20.0f},
            sgl::Color{230, 80, 60, 255});
        sgl::EndBatch2d();
        graph.submit2d(*batch);
    };

    app.value()->run();
    app->reset();
    sgl::Terminate();
    return 0;
}
