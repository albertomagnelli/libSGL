// ─────────────────────────────────────────────────────────────────────────────
// post_process_demo – Render3d + PostProcess-Pipeline
//
// Zeigt Tonemapping, Bloom, Vignette und CRT auf einer kleinen 3D-Szene.
//
// Steuerung:
//   P            Post-Processing an/aus
//   B / V / C    Bloom / Vignette / CRT umschalten
//   T            Tonemapping: None -> Reinhard -> ACES
//   +/-          Exposure
//   F            Forward/Deferred
//   F3           Stats-Overlay
//   Esc          beenden
// ─────────────────────────────────────────────────────────────────────────────

#include <sgl/sgl.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <glm/gtc/matrix_transform.hpp>

using namespace sgl;
using namespace gl;

namespace {

class PostProcessDemo final : public AppState {
public:
    void setAutoFrames(const u64 frames) noexcept { m_autoFrames = frames; }
    void setShowStats(const bool show) noexcept { m_showStats = show; }

    void onEnter(App& app) override {
        (void)app;
        m_ui.setFont(GetDefaultFont2d());
        m_settings.camera.position = vec3(0.0f, 3.2f, 7.0f);
        m_settings.camera.target = vec3(0.0f, 0.6f, 0.0f);
        m_settings.path = RenderPath::Forward;
        m_settings.shading = ShadingModel::Phong;
        m_settings.shadows.mode = ShadowMode::Simple;
        m_settings.shadowLight.intensity = 3.0f;
        m_settings.clearColor = Color{10, 12, 20, 255};
        m_settings.usePostProcess = m_postEnabled;
        m_settings.postProcess = m_post;
        m_settings.lights[0].type = LightType::Point;
        m_settings.lights[0].position = vec3(3.5f, 4.0f, 2.0f);
        m_settings.lights[0].color = vec3(0.35f, 0.55f, 1.0f);
        m_settings.lights[0].intensity = 6.0f;
        m_settings.lights[0].range = 14.0f;
        m_settings.lightCount = 1;
    }

    void onInput(App& app) override {
        if (IsKeyPressed(Key::Escape)) {
            app.requestExit();
        }
        if (IsKeyPressed(Key::F3)) {
            m_showStats = !m_showStats;
        }
        if (IsKeyPressed(Key::P)) {
            m_postEnabled = !m_postEnabled;
        }
        if (IsKeyPressed(Key::B)) {
            m_post.bloom.enabled = !m_post.bloom.enabled;
        }
        if (IsKeyPressed(Key::V)) {
            m_post.vignette.intensity = m_post.vignette.intensity > 0.0f ? 0.0f : 0.4f;
        }
        if (IsKeyPressed(Key::C)) {
            m_post.crt.scanlines = m_post.crt.scanlines > 0.0f ? 0.0f : 0.2f;
        }
        if (IsKeyPressed(Key::T)) {
            m_post.toneMap = m_post.toneMap == ToneMapMode::None       ? ToneMapMode::Reinhard
                             : m_post.toneMap == ToneMapMode::Reinhard ? ToneMapMode::Aces
                                                                       : ToneMapMode::None;
        }
        if (IsKeyPressed(Key::F)) {
            m_settings.path =
                m_settings.path == RenderPath::Forward ? RenderPath::Deferred : RenderPath::Forward;
        }
        if (IsKeyDown(Key::Equal) || IsKeyDown(Key::KPAdd)) {
            m_post.exposure = std::min(m_post.exposure + 0.02f, 4.0f);
        }
        if (IsKeyDown(Key::Minus) || IsKeyDown(Key::KPSubtract)) {
            m_post.exposure = std::max(m_post.exposure - 0.02f, 0.1f);
        }
    }

    void onUpdate(App&, const f32 delta) override {
        m_frameMs =
            m_frameMs <= 0.0f ? delta * 1000.0f : m_frameMs + (delta * 1000.0f - m_frameMs) * 0.1f;
    }

    void onRender(App& app) override {
        const ivec2 framebuffer = app.getWindow().getFramebufferSize();
        if (framebuffer.x <= 0 || framebuffer.y <= 0) {
            return;
        }
        const f32 time = static_cast<f32>(sgl::GetTime());
        const f32 viewportWidth = static_cast<f32>(framebuffer.x);

        m_settings.usePostProcess = m_postEnabled;
        m_settings.postProcess = m_post;

        const f32 angle = time * 0.35f;
        m_settings.camera.position = vec3(
            std::sin(angle) * 6.5f, 3.2f + std::sin(time * 0.6f) * 0.3f, std::cos(angle) * 6.5f);
        m_settings.camera.target = vec3(0.0f, 0.7f, 0.0f);

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        GetGLState().setViewport(0, 0, framebuffer.x, framebuffer.y);

        // ── 3D-Szene ─────────────────────────────────────────────────────────
        BeginBatch3d(&m_batch);
        DrawPlane(vec3(0.0f, 0.0f, 0.0f), vec2(12.0f, 12.0f), Color{48, 54, 72, 255});
        for (i32 i = 0; i < 5; ++i) {
            const f32 phase = time * 0.9f + static_cast<f32>(i) * (2.0f * kPi / 5.0f);
            const vec3 position(std::sin(phase) * 2.6f, 0.45f + std::sin(time * 1.7f + i) * 0.35f,
                                std::cos(phase) * 2.6f);
            const vec3 size(0.7f, 0.7f, 0.7f);
            const mat4 model = glm::translate(mat4(1.0f), position) *
                               glm::rotate(mat4(1.0f), time * 0.7f + i, vec3(0.0f, 1.0f, 0.0f)) *
                               glm::scale(mat4(1.0f), size);
            const Color color = i % 2 == 0 ? Color{235, 240, 255, 255} : Color{255, 175, 90, 255};
            DrawCube(model, color);
        }
        DrawSphere(glm::translate(mat4(1.0f), vec3(0.0f, 1.6f, 0.0f)) *
                       glm::scale(mat4(1.0f), vec3(1.1f)),
                   Color{255, 90, 120, 255}, 24, 16);
        EndBatch3d();

        BeginRender3d(&m_batch, m_settings);
        EndRender3d();

        // ── HUD ──────────────────────────────────────────────────────────────
        BeginBatch2d(&m_batch2d);
        m_ui.panel(Rectangle{20.0f, 20.0f, 360.0f, 196.0f});
        m_ui.label(Rectangle{36.0f, 30.0f, 328.0f, 28.0f}, "Post-Processing-Demo", TextAlign::Left);

        std::array<char, 192> line{};
        std::snprintf(line.data(), line.size(), "Pipeline: %s   Tonemap: %s",
                      m_postEnabled ? "an" : "aus", ToString(m_post.toneMap));
        m_ui.label(Rectangle{36.0f, 60.0f, 328.0f, 24.0f}, line.data(), TextAlign::Left);

        std::snprintf(line.data(), line.size(), "Bloom: %s   Vignette: %.2f   CRT: %.2f",
                      m_post.bloom.enabled ? "an" : "aus", m_post.vignette.intensity,
                      m_post.crt.scanlines);
        m_ui.label(Rectangle{36.0f, 86.0f, 328.0f, 24.0f}, line.data(), TextAlign::Left);

        std::snprintf(line.data(), line.size(), "Exposure: %.2f   Pfad: %s   Frame: %.2f ms",
                      m_post.exposure,
                      m_settings.path == RenderPath::Forward ? "Forward" : "Deferred", m_frameMs);
        m_ui.label(Rectangle{36.0f, 112.0f, 328.0f, 24.0f}, line.data(), TextAlign::Left);

        m_ui.label(Rectangle{36.0f, 142.0f, 328.0f, 60.0f},
                   "P: Pipeline  B/V/C: Effekte  T: Tonemap  F: Pfad  +/-: Exposure  F3: Stats",
                   TextAlign::Left);

        if (m_showStats) {
            DrawStatsOverlay(viewportWidth);
        }

        EndBatch2d();
        BeginRender2d(&m_batch2d, mat3(1.0f));
        EndRender2d();

        if (m_autoFrames > 0 && app.getTiming().frameCount + 1 >= m_autoFrames) {
            app.requestExit();
        }
    }

private:
    void DrawStatsOverlay(const f32 width) {
        const f32 panelWidth = 336.0f;
        const f32 x = std::max(width - panelWidth - 20.0f, 400.0f);
        const f32 y = 20.0f;
        m_ui.panel(Rectangle{x, y, panelWidth, 150.0f});

        const Render3dStats& stats = GetLastRender3dStats();
        std::array<char, 192> line{};
        const auto row = [&](const f32 offset, const char* format, auto... values) {
            std::snprintf(line.data(), line.size(), format, values...);
            m_ui.label(Rectangle{x + 14.0f, y + offset, panelWidth - 28.0f, 22.0f}, line.data(),
                       TextAlign::Left);
        };

        row(12.0f, "3D %llu Draws  %llu Instanzen",
            static_cast<unsigned long long>(stats.drawCalls),
            static_cast<unsigned long long>(stats.instances));
        row(38.0f, "Verts %llu  Tris %llu", static_cast<unsigned long long>(stats.vertices),
            static_cast<unsigned long long>(stats.triangles));
        row(64.0f, "Sichtbar %llu  Gecullt %llu", static_cast<unsigned long long>(stats.visible),
            static_cast<unsigned long long>(stats.culled));
        row(90.0f, "GPU %.2f ms   State %u", stats.gpuTimeMs, stats.stateChanges);
        row(116.0f, "GLState %u redundant", GetGLState().getStats().redundantCalls);
    }

    Render3dSettings m_settings{};
    PostProcessSettings m_post{};
    Batch3d m_batch{};
    Batch2d m_batch2d{};
    Ui2d m_ui{};
    bool m_postEnabled{true};
    bool m_showStats{true};
    f32 m_frameMs{0.0f};
    u64 m_autoFrames{0};
};

} // namespace

int main(int argc, char** argv) {
    u64 autoFrames = 0;
    bool showStats = true;
    for (i32 i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            autoFrames = std::strtoull(argv[++i], nullptr, 10);
        } else if (std::strcmp(argv[i], "--no-stats") == 0) {
            showStats = false;
        }
    }

    App::Config config;
    config.window.width = 1280;
    config.window.height = 720;
    config.window.title = "sgl · Post-Processing";
    config.fixedDeltaSeconds = 1.0f / 60.0f;
    config.swapInterval = 1;

    auto app = App::Create(config);
    if (!app) {
        std::fprintf(stderr, "App: %s\n", app.error().message.c_str());
        Terminate();
        return 1;
    }

    PostProcessDemo state;
    state.setAutoFrames(autoFrames);
    state.setShowStats(showStats);
    (*app)->run(state);
    app->reset();
    Terminate();
    return 0;
}
