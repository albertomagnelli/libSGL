// ─────────────────────────────────────────────────────────────────────────────
// shader_background_demo – animierter Vollbild-Hintergrund aus einem frei
// definierten Fragment-Shader.
//
// Der Shader liegt unter resources/shaders/aurora.frag und kann im Editor
// bearbeitet werden. R lädt ihn zur Laufzeit neu, ohne den Prozess zu beenden;
// bei einem Fehler bleibt die bisherige Fassung aktiv.
//
// Steuerung:
//   R      Shader neu laden
//   Space  Animation pausieren/fortsetzen
//   H      HUD ein-/ausblenden
//   Esc    beenden
// ─────────────────────────────────────────────────────────────────────────────

#include <sgl/sgl.hpp>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>

using namespace sgl;
using namespace gl;

namespace {

class ShaderBackgroundDemo final : public AppState {
public:
    void setAutoFrames(const u64 frames) noexcept { m_autoFrames = frames; }

    void onEnter(App&) override {
        const std::filesystem::path shaderPath =
            std::filesystem::path(SGL_GAME_RESOURCES) / "shaders" / "aurora.frag";

        ShaderSourceOptions options;
        options.includePaths = {shaderPath.parent_path()};

        m_background.setHdrOutput(false); // direkte Ausgabe ins Fenster
        if (m_background.createFromFile(shaderPath, options)) {
            m_status = "Bereit - R laedt den Shader neu";
        } else {
            m_status = "Shader konnte nicht geladen werden - siehe Log";
        }

        UiTheme theme = m_ui.getTheme();
        theme.panel = Color{12, 14, 24, 112};
        theme.surface = Color{30, 34, 54, 230};
        theme.accent = Color{118, 218, 255, 255};
        theme.text = Color{240, 246, 255, 255};
        theme.muted = Color{158, 176, 208, 255};
        theme.rounding = 0.22f;
        m_ui.setTheme(theme);
    }

    void onInput(App& app) override {
        if (IsKeyPressed(Key::Escape)) {
            app.requestExit();
        }
        if (IsKeyPressed(Key::R)) {
            if (m_background.reload()) {
                m_status = "Shader neu geladen";
            } else {
                m_status = "Neuladen fehlgeschlagen - alte Fassung bleibt aktiv";
            }
            m_statusTimer = 4.0f;
        }
        if (IsKeyPressed(Key::Space)) {
            m_paused = !m_paused;
            m_status = m_paused ? "Animation pausiert" : "Animation laeuft";
            m_statusTimer = 2.0f;
        }
        if (IsKeyPressed(Key::H)) {
            m_showHud = !m_showHud;
        }
    }

    void onUpdate(App&, const f32 delta) override {
        const f32 frameMilliseconds = delta * 1000.0f;
        m_frameMs = m_frameMs <= 0.0f
                        ? frameMilliseconds
                        : m_frameMs + (frameMilliseconds - m_frameMs) * 0.1f;

        if (!m_paused) {
            m_time += delta;
            ++m_animationFrame;
        }

        if (m_statusTimer > 0.0f) {
            m_statusTimer = std::max(m_statusTimer - delta, 0.0f);
        }
    }

    void onRender(App& app) override {
        const ivec2 framebuffer = app.getWindow().getFramebufferSize();
        if (framebuffer.x <= 0 || framebuffer.y <= 0) {
            return;
        }

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        GetGLState().setViewport(0, 0, framebuffer.x, framebuffer.y);

        if (m_background.isValid()) {
            // Explizite Zeit und Framezaehler: so friert Space nicht nur die
            // Shader-Zeit, sondern auch das Filmkorn ein.
            m_background.draw(framebuffer.x, framebuffer.y, m_time, m_animationFrame);
        } else {
            glClearColor(0.015f, 0.020f, 0.045f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        }

        if (m_showHud) {
            buildHud(framebuffer);
            BeginRender2d(&m_batch, mat3(1.0f));
            EndRender2d();
        }

        if (m_autoFrames > 0 && app.getTiming().frameCount + 1 >= m_autoFrames) {
            app.requestExit();
        }
    }

private:
    void buildHud(const ivec2& size) {
        BeginBatch2d(&m_batch);

        const f32 width = static_cast<f32>(size.x);
        const f32 height = static_cast<f32>(size.y);
        const f32 panelWidth = std::min(width - 48.0f, 640.0f);

        m_ui.panel(Rectangle{24.0f, 24.0f, panelWidth, 150.0f});
        m_ui.label(Rectangle{40.0f, 34.0f, panelWidth - 32.0f, 28.0f},
                   "Aurora · Fragment-Shader-Hintergrund", TextAlign::Left);
        m_ui.label(Rectangle{40.0f, 66.0f, panelWidth - 32.0f, 22.0f},
                   "Ein frei definierter GLSL-Shader, der den ganzen Frame fuellt.",
                   TextAlign::Left);

        std::array<char, 192> line{};
        const f32 fps = m_frameMs > 0.0f ? 1000.0f / m_frameMs : 0.0f;
        std::snprintf(line.data(), line.size(),
                      "Aufloesung %d x %d   |   %.1f FPS   |   t = %.1f s", size.x, size.y,
                      fps, m_time);
        m_ui.label(Rectangle{40.0f, 92.0f, panelWidth - 32.0f, 22.0f}, line.data(),
                   TextAlign::Left);

        const bool highlighted = m_statusTimer > 0.0f;
        m_ui.label(Rectangle{40.0f, 118.0f, panelWidth - 32.0f, 22.0f}, m_status,
                   TextAlign::Left,
                   highlighted ? m_ui.getTheme().accent : m_ui.getTheme().muted);

        const f32 controlsWidth = std::min(width - 48.0f, 560.0f);
        const f32 controlsY = height - 66.0f;
        m_ui.panel(Rectangle{24.0f, controlsY, controlsWidth, 42.0f});
        m_ui.label(Rectangle{40.0f, controlsY + 6.0f, controlsWidth - 32.0f, 22.0f},
                   "R: Shader neu laden   Space: Pause   H: HUD   Esc: beenden",
                   TextAlign::Left);

        EndBatch2d();
    }

    ShaderBackground m_background{};
    Batch2d m_batch{};
    Ui2d m_ui{};
    std::string m_status{};
    f32 m_statusTimer{0.0f};
    f32 m_frameMs{0.0f};
    f32 m_time{0.0f};
    u32 m_animationFrame{0};
    u64 m_autoFrames{0};
    bool m_paused{false};
    bool m_showHud{true};
};

}  // namespace

int main(const int argc, char** argv) {
    u64 autoFrames = 0;
    for (i32 i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            autoFrames = std::strtoull(argv[++i], nullptr, 10);
        }
    }

    App::Config config;
    config.window.width = 1280;
    config.window.height = 720;
    config.window.title = "sgl · ShaderBackground";
    config.fixedDeltaSeconds = 1.0f / 60.0f;
    config.maxFixedStepsPerFrame = 4;
    config.swapInterval = 1;

    auto app = App::Create(config);
    if (!app) {
        std::fprintf(stderr, "App: %s\n", app.error().message.c_str());
        Terminate();
        return 1;
    }

    ShaderBackgroundDemo state;
    state.setAutoFrames(autoFrames);
    (*app)->run(state);
    app->reset();
    Terminate();
    return 0;
}
