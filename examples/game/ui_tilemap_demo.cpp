// ─────────────────────────────────────────────────────────────────────────────
// ui_tilemap_demo – Tilemap + TextLayout + Ui2d
//
// Lädt eine kleine TMJ-Karte, rendert sie über Render2d und zeigt ein HUD mit
// sofort nutzbaren Ui2d-Widgets.
//
// Steuerung:
//   A / D / W / S – Kamera bewegen
//   Maus           – UI (Checkbox, Slider, Button)
//   Esc            – beenden
// ─────────────────────────────────────────────────────────────────────────────

#include <sgl/sgl.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>

using namespace sgl;
using namespace gl;

#ifndef SGL_GAME_RESOURCES
#define SGL_GAME_RESOURCES "resources"
#endif

namespace {

class UiTilemapDemo final : public AppState {
public:
    void setAutoFrames(const u64 frames) noexcept { m_autoFrames = frames; }
    void setShowStats(const bool show) noexcept { m_showStats = show; }

    void onEnter(App& app) override {
        (void)app;
        const std::filesystem::path mapPath =
            std::filesystem::path(SGL_GAME_RESOURCES) / "ui_tilemap.tmj";

        auto loaded = Tilemap::LoadFromFile(mapPath);
        if (!loaded) {
            m_error = loaded.error().what();
            return;
        }
        m_map = std::move(*loaded);
        m_loaded = true;
        CenterCamera();
        m_ui.setFont(GetDefaultFont2d());
    }

    void onInput(App& app) override {
        if (IsKeyPressed(Key::Escape)) {
            app.requestExit();
        }
        if (IsKeyPressed(Key::F3)) {
            m_showStats = !m_showStats;
        }
    }

    void onUpdate(App&, const f32 delta) override {
        m_frameMs = m_frameMs <= 0.0f ? delta * 1000.0f
                                     : m_frameMs + (delta * 1000.0f - m_frameMs) * 0.1f;
        if (!m_loaded) {
            return;
        }
        const f32 speed = 180.0f * delta;
        vec2 movement{0.0f};
        if (IsKeyDown(Key::A))
            movement.x -= speed;
        if (IsKeyDown(Key::D))
            movement.x += speed;
        if (IsKeyDown(Key::W))
            movement.y -= speed;
        if (IsKeyDown(Key::S))
            movement.y += speed;
        m_camera.position += movement;
    }

    void onRender(App& app) override {
        const ivec2 framebuffer = app.getWindow().getFramebufferSize();
        if (framebuffer.x <= 0 || framebuffer.y <= 0) {
            return;
        }
        const vec2 viewportSize(static_cast<f32>(framebuffer.x), static_cast<f32>(framebuffer.y));
        const f32 time = static_cast<f32>(sgl::GetTime());

        glViewport(0, 0, framebuffer.x, framebuffer.y);
        glClearColor(0.05f, 0.06f, 0.08f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // ── Welt ─────────────────────────────────────────────────────────────
        BeginBatch2d(&m_batch);
        if (m_loaded) {
            m_map.draw(m_animationEnabled ? time : 0.0f, WHITE);
            for (const TileObject& object : m_map.getObjects()) {
                DrawRectangleLines(
                    Rectangle{object.position.x, object.position.y, object.size.x, object.size.y},
                    Color{255, 210, 90, 255}, 1.5f);
            }
        }
        EndBatch2d();
        BeginRender2d(&m_batch, m_camera.viewMatrix(viewportSize));
        EndRender2d();
        m_worldStats = GetLastRender2dStats();

        // ── HUD ──────────────────────────────────────────────────────────────
        BeginBatch2d(&m_batch);
        m_ui.panel(Rectangle{20.0f, 20.0f, 340.0f, 250.0f});

        std::array<char, 256> info{};
        std::snprintf(info.data(), info.size(),
                      "Tilemap %dx%d  |  %d Layer  |  %d Objekte  |  Zoom %.1fx", m_map.getWidth(),
                      m_map.getHeight(), static_cast<i32>(m_map.getLayers().size()),
                      static_cast<i32>(m_map.getObjects().size()), m_zoom);
        m_ui.label(Rectangle{36.0f, 32.0f, 308.0f, 34.0f}, info.data(), TextAlign::Left);

        (void)m_ui.checkbox("animation", Rectangle{36.0f, 76.0f, 308.0f, 30.0f}, "Tile-Animationen",
                            m_animationEnabled);

        if (m_ui.slider("zoom", Rectangle{36.0f, 114.0f, 308.0f, 30.0f}, m_zoom, 1.0f, 5.0f)) {
            m_camera.zoom = m_zoom;
        }

        if (m_ui.button("center", Rectangle{36.0f, 154.0f, 308.0f, 38.0f}, "Kamera zentrieren")) {
            CenterCamera();
        }

        const f32 animationPhase = m_animationEnabled ? std::fmod(time, 0.7f) / 0.7f : 0.0f;
        m_ui.progressBar(Rectangle{36.0f, 204.0f, 308.0f, 12.0f}, animationPhase);
        m_ui.label(Rectangle{36.0f, 218.0f, 308.0f, 24.0f},
                   "A/D/W/S: Kamera  |  Maus: UI  |  F3: Stats  |  Esc: Ende",
                   TextAlign::Left);

        if (!m_error.empty()) {
            m_ui.label(Rectangle{36.0f, 280.0f, 500.0f, 60.0f}, m_error, TextAlign::Left,
                       Color{255, 120, 120, 255});
        }

        if (m_showStats) {
            DrawStatsOverlay(viewportSize);
        }

        EndBatch2d();
        BeginRender2d(&m_batch, mat3(1.0f));
        EndRender2d();

        if (m_autoFrames > 0 && app.getTiming().frameCount + 1 >= m_autoFrames) {
            app.requestExit();
        }
    }

private:
    void DrawStatsOverlay(const vec2 viewportSize) {
        const f32 panelWidth = 336.0f;
        const f32 x = std::max(viewportSize.x - panelWidth - 20.0f, 380.0f);
        const f32 y = 20.0f;
        m_ui.panel(Rectangle{x, y, panelWidth, 196.0f});

        const GLStateStats& gl = GetGLState().getStats();
        const Render3dStats& stats3d = GetLastRender3dStats();
        const f32 fps = m_frameMs > 0.0f ? 1000.0f / m_frameMs : 0.0f;
        std::array<char, 192> line{};

        const auto row = [&](const f32 offset, const char* format, auto... values) {
            std::snprintf(line.data(), line.size(), format, values...);
            m_ui.label(Rectangle{x + 14.0f, y + offset, panelWidth - 28.0f, 22.0f}, line.data(),
                       TextAlign::Left);
        };

        row(12.0f, "Frame %.2f ms  (%.0f FPS)", m_frameMs, fps);
        row(38.0f, "2D  %u Draws  %u Batches  %u Cmds", m_worldStats.drawCalls,
            m_worldStats.batches, m_worldStats.commands);
        row(62.0f, "Verts %llu   Tris %llu",
            static_cast<unsigned long long>(m_worldStats.vertices),
            static_cast<unsigned long long>(m_worldStats.triangles));
        row(86.0f, "Tex %u   State %u   GPU %.2f ms", m_worldStats.textureSwitches,
            m_worldStats.stateChanges, m_worldStats.gpuTimeMs);
        row(110.0f, "GLState  %u redundant", gl.redundantCalls);
        row(134.0f, "Prog %u   VAO %u   Tex %u", gl.programSwitches, gl.vertexArraySwitches,
            gl.textureBinds);
        row(158.0f, "3D  %llu Draws  %llu Tris  %.2f ms",
            static_cast<unsigned long long>(stats3d.drawCalls),
            static_cast<unsigned long long>(stats3d.triangles), stats3d.gpuTimeMs);
    }

    void CenterCamera() {
        m_camera.position =
            vec2(static_cast<f32>(m_map.getWidth() * m_map.getTileWidth()) * 0.5f,
                 static_cast<f32>(m_map.getHeight() * m_map.getTileHeight()) * 0.5f);
        m_camera.zoom = m_zoom;
    }

    Tilemap m_map{};
    Camera2d m_camera{};
    Batch2d m_batch{};
    Ui2d m_ui{};
    bool m_loaded{false};
    bool m_animationEnabled{true};
    bool m_showStats{false};
    f32 m_zoom{2.5f};
    f32 m_frameMs{0.0f};
    Render2dStats m_worldStats{};
    std::string m_error;
    u64 m_autoFrames{0};
};

} // namespace

int main(int argc, char** argv) {
    u64 autoFrames = 0;
    bool showStats = false;
    for (i32 i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            autoFrames = std::strtoull(argv[++i], nullptr, 10);
        } else if (std::strcmp(argv[i], "--stats") == 0) {
            showStats = true;
        }
    }

    App::Config config;
    config.window.width = 1280;
    config.window.height = 720;
    config.window.title = "sgl · Ui2d + Tilemap";
    config.fixedDeltaSeconds = 1.0f / 60.0f;
    config.swapInterval = 1;

    auto app = App::Create(config);
    if (!app) {
        std::fprintf(stderr, "App: %s\n", app.error().message.c_str());
        Terminate();
        return 1;
    }

    UiTilemapDemo state;
    state.setAutoFrames(autoFrames);
    state.setShowStats(showStats);
    (*app)->run(state);
    app->reset();
    Terminate();
    return 0;
}
