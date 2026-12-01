// ─────────────────────────────────────────────────────────────────────────────
// game_template – Minimalvorlage für ein 2D-Spiel mit App/AppState
//
// Zeigt die empfohlene Struktur um die sgl-Basisebene aufzubauen:
//   * AppState als Lebenszyklus (onEnter/onInput/onFixedUpdate/onRender)
//   * App::Create + run() als Fixed-Timestep-Hauptschleife
//   * Camera2dController für Follow, Shake und Zoom
//   * Render2d mit zwei Durchgängen: Weltkamera und HUD
//
//   Steuerung (Fenster): WASD bewegen, Space shaken, Esc beenden
// ─────────────────────────────────────────────────────────────────────────────

#include <sgl/sgl.hpp>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace sgl;
using namespace gl;

namespace {

class GameTemplate final : public AppState {
public:
    void setAutoFrames(const u64 frames) noexcept { m_autoFrames = frames; }

    void onEnter(App& app) override {
        const ivec2 size = app.getWindow().getSize();
        const vec2 center(static_cast<f32>(size.x) * 0.5f,
                          static_cast<f32>(size.y) * 0.5f);

        m_controller.camera.position = center;
        m_controller.follow(center, 0.25f);
        m_controller.camera.zoom = 1.5f;
        m_controller.addShake(0.6f, 14.0f);
    }

    void onInput(App& app) override {
        if (IsKeyPressed(Key::Escape)) {
            app.requestExit();
        }
        if (IsKeyPressed(Key::Space)) {
            m_controller.addShake(0.3f, 10.0f);
        }
    }

    void onUpdate(App&, const f32 delta) override {
        // WASD bewegt das Follow-Ziel; die Kamera zieht weich nach.
        const f32 speed = 260.0f * delta;
        vec2 movement{0.0f, 0.0f};
        if (IsKeyDown(Key::W)) movement.y -= speed;
        if (IsKeyDown(Key::S)) movement.y += speed;
        if (IsKeyDown(Key::A)) movement.x -= speed;
        if (IsKeyDown(Key::D)) movement.x += speed;

        if (movement != vec2(0.0f, 0.0f)) {
            m_controller.followTarget += movement;
        }

        m_controller.update(delta);
    }

    void onRender(App& app) override {
        const ivec2 framebuffer = app.getWindow().getFramebufferSize();
        const vec2 viewportSize(static_cast<f32>(framebuffer.x),
                                static_cast<f32>(framebuffer.y));

        // Ohne Color-Clear bleibt der letzte Frame stehen (Text-Overlay).
        glViewport(0, 0, framebuffer.x, framebuffer.y);
        glClearColor(0.06f, 0.07f, 0.09f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        BuildWorld(framebuffer);
        BeginRender2d(&m_batch, m_controller.getRenderCamera().viewMatrix(viewportSize));
        EndRender2d();

        BuildHud(app);
        BeginRender2d(&m_batch, mat3(1.0f));
        EndRender2d();

        if (m_autoFrames > 0 && app.getTiming().frameCount + 1 >= m_autoFrames) {
            app.requestExit();
        }
    }

private:
    u64 m_autoFrames{0};
    void BuildWorld(const ivec2 framebuffer) {
        BeginBatch2d(&m_batch);

        // Bodenraster (Weltkoordinaten).
        constexpr f32 spacing = 80.0f;
        const f32 width  = static_cast<f32>(framebuffer.x);
        const f32 height = static_cast<f32>(framebuffer.y);

        for (f32 x = 0.0f; x <= width; x += spacing) {
            DrawLine(vec2(x, 0.0f), vec2(x, height), Color{70, 80, 96, 255}, 2.0f);
        }
        for (f32 y = 0.0f; y <= height; y += spacing) {
            DrawLine(vec2(0.0f, y), vec2(width, y), Color{70, 80, 96, 255}, 2.0f);
        }

        // "Spieler" im Follow-Ziel.
        DrawCircle(m_controller.followTarget, 24.0f, Color{70, 190, 255, 255});
        DrawCircle(m_controller.followTarget, 8.0f, Color{240, 250, 255, 255});

        EndBatch2d();
    }

    void BuildHud(App& app) {
        BeginBatch2d(&m_batch);

        const FrameTiming& timing = app.getTiming();
        std::array<char, 128> text{};
        std::snprintf(text.data(), text.size(),
                      "GameTemplate  |  Frame %llu  |  fixed %u  |  t %.2f s  |  WASD + Space",
                      static_cast<unsigned long long>(timing.frameCount), timing.fixedSteps,
                      timing.totalSeconds);

        DrawText(text.data(), vec2(18.0f, 18.0f), 20.0f, WHITE);
        DrawText("Esc beendet, Space shaken", vec2(18.0f, 44.0f), 16.0f, Color{190, 200, 220, 255});

        EndBatch2d();
    }

    Batch2d m_batch{};
    Camera2dController m_controller{};
};

}  // namespace

int main(const int argc, char** argv) {
    u64 autoFrames = 0;
    if (argc == 3 && std::strcmp(argv[1], "--frames") == 0) {
        autoFrames = std::strtoull(argv[2], nullptr, 10);
    }

    App::Config config;
    config.window.width = 1280;
    config.window.height = 720;
    config.window.title = "sgl · GameTemplate";
    config.fixedDeltaSeconds = 1.0f / 60.0f;
    config.maxFixedStepsPerFrame = 4;
    config.swapInterval = 1;

    auto app = App::Create(config);
    if (!app) {
        std::fprintf(stderr, "App: %s\n", app.error().message.c_str());
        Terminate();
        return 1;
    }

    GameTemplate state;
    state.setAutoFrames(autoFrames);
    (*app)->run(state);
    app->reset();
    Terminate();
    return 0;
}
