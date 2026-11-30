// ─────────────────────────────────────────────────────────────────────────────
// physics_playground – 2D-Physikbasis mit App/AppState
//
// Zeigt:
//   * Aabb2d-Kollisionen gegen statische Plattformen
//   * MoveAndSlide mit Schwerkraft, Sprung und Gleiten
//   * DebugDraw für Collider und Geschwindigkeit
//
// Steuerung:
//   A / D  – links / rechts
//   Space  – springen (wenn grounded)
//   R      – zurücksetzen
//   Esc    – beenden
// ─────────────────────────────────────────────────────────────────────────────

#include <sgl/sgl.hpp>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace sgl;
using namespace gl;

namespace {

class PhysicsPlayground final : public AppState {
public:
    void setAutoFrames(const u64 frames) noexcept { m_autoFrames = frames; }

    void onEnter(App&) override {
        m_camera.position = vec2(640.0f, 360.0f);
        m_camera.zoom = 1.0f;
        Reset();
    }

    void onInput(App& app) override {
        if (IsKeyPressed(Key::Escape)) {
            app.requestExit();
        }
        if (IsKeyPressed(Key::R)) {
            Reset();
        }
        if (IsKeyPressed(Key::Space)) {
            m_jumpRequested = true;
        }
    }

    void onFixedUpdate(App&, const f32 delta) override {
        const f32 direction = (IsKeyDown(Key::D) ? 1.0f : 0.0f) - (IsKeyDown(Key::A) ? 1.0f : 0.0f);
        m_motion.velocity.x = direction * kMoveSpeed;

        ApplyGravity(m_motion, kGravity, delta);

        if (m_jumpRequested && m_grounded) {
            m_motion.velocity.y = kJumpSpeed;
            m_grounded = false;
        }
        m_jumpRequested = false;

        const MoveResult2d result = MoveAndSlide(m_player, m_motion, delta, m_colliders);
        m_grounded = result.grounded;
        m_lastCollisions = result.collisions;
    }

    void onRender(App& app) override {
        const ivec2 framebuffer = app.getWindow().getFramebufferSize();
        if (framebuffer.x <= 0 || framebuffer.y <= 0) {
            return;
        }
        const vec2 viewportSize(static_cast<f32>(framebuffer.x), static_cast<f32>(framebuffer.y));

        glViewport(0, 0, framebuffer.x, framebuffer.y);
        glClearColor(0.05f, 0.06f, 0.08f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        BeginBatch2d(&m_batch);

        // Hintergrundraster
        for (f32 x = 0.0f; x <= 1280.0f; x += 80.0f) {
            DrawLine(vec2(x, 0.0f), vec2(x, 720.0f), Color{34, 40, 50, 255}, 1.0f);
        }
        for (f32 y = 0.0f; y <= 720.0f; y += 80.0f) {
            DrawLine(vec2(0.0f, y), vec2(1280.0f, y), Color{34, 40, 50, 255}, 1.0f);
        }

        for (const Aabb2d& collider : m_colliders) {
            DrawDebugAabb(collider, Color{95, 115, 145, 255}, 2.0f);
        }

        DrawDebugAabb(m_player, Color{70, 190, 255, 255}, 3.0f);
        DrawDebugLine(Segment2d{m_player.center(), m_player.center() + m_motion.velocity * 0.15f},
                      YELLOW, 2.0f);

        EndBatch2d();
        BeginRender2d(&m_batch, m_camera.viewMatrix(viewportSize));
        EndRender2d();

        // HUD ohne Shake/Kamera
        BeginBatch2d(&m_batch);
        std::array<char, 192> text{};
        std::snprintf(text.data(), text.size(),
                      "Physics2d  |  A/D bewegen, Space springen, R reset  |  "
                      "grounded %s  |  collisions %u",
                      m_grounded ? "ja" : "nein", m_lastCollisions);
        DrawText(text.data(), vec2(18.0f, 18.0f), 20.0f, WHITE);
        DrawText("Gelbe Linie: Geschwindigkeitsvektor (skaliert)", vec2(18.0f, 46.0f), 16.0f,
                 YELLOW);
        EndBatch2d();
        BeginRender2d(&m_batch, mat3(1.0f));
        EndRender2d();

        if (m_autoFrames > 0 && app.getTiming().frameCount + 1 >= m_autoFrames) {
            app.requestExit();
        }
    }

private:
    static constexpr vec2 kGravity{0.0f, 1800.0f};
    static constexpr f32 kMoveSpeed = 260.0f;
    static constexpr f32 kJumpSpeed = -700.0f;

    void Reset() {
        m_player = Aabb2d::FromCenter(vec2(200.0f, 100.0f), vec2(22.0f, 22.0f));
        m_motion = Motion2d{};
        m_grounded = false;
        m_jumpRequested = false;
        m_lastCollisions = 0;

        m_colliders = {
            // Boden und Seitenwaende
            Aabb2d::FromCenter(vec2(640.0f, 690.0f), vec2(620.0f, 30.0f)),
            Aabb2d::FromCenter(vec2(20.0f, 360.0f), vec2(20.0f, 360.0f)),
            Aabb2d::FromCenter(vec2(1260.0f, 360.0f), vec2(20.0f, 360.0f)),
            // Plattformen
            Aabb2d::FromCenter(vec2(300.0f, 560.0f), vec2(120.0f, 16.0f)),
            Aabb2d::FromCenter(vec2(760.0f, 500.0f), vec2(140.0f, 16.0f)),
            Aabb2d::FromCenter(vec2(520.0f, 420.0f), vec2(100.0f, 16.0f)),
            Aabb2d::FromCenter(vec2(980.0f, 330.0f), vec2(80.0f, 16.0f)),
        };
    }

    Batch2d m_batch{};
    Camera2d m_camera{};
    Aabb2d m_player{};
    Motion2d m_motion{};
    std::vector<Aabb2d> m_colliders{};
    bool m_grounded{false};
    bool m_jumpRequested{false};
    u32 m_lastCollisions{0};
    u64 m_autoFrames{0};
};

} // namespace

int main(int argc, char** argv) {
    u64 autoFrames = 0;
    for (i32 i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--frames") == 0) {
            autoFrames = std::strtoull(argv[++i], nullptr, 10);
        }
    }

    App::Config config;
    config.window.width = 1280;
    config.window.height = 720;
    config.window.title = "sgl · Physics2d Playground";
    config.fixedDeltaSeconds = 1.0f / 60.0f;
    config.maxFixedStepsPerFrame = 4;
    config.swapInterval = 1;

    auto app = App::Create(config);
    if (!app) {
        std::fprintf(stderr, "App: %s\n", app.error().message.c_str());
        Terminate();
        return 1;
    }

    PhysicsPlayground state;
    state.setAutoFrames(autoFrames);
    (*app)->run(state);
    app->reset();
    Terminate();
    return 0;
}
