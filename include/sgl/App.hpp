#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · App
//
// Kleiner Spiel-Runner um Window/PollEvents/SwapBuffers: ein AppState mit
// onEnter/onInput/onFixedUpdate/onUpdate/onRender/onExit und einem
// Fixed-Timestep. Batches, Renderer und Input bleiben dabei die gleiche API –
// App orchestriert nur die Schleife.
//
//   class MyState final : public sgl::AppState {
//       void onRender(sgl::App& app) override {
//           BeginRender2d(&m_batch, m_camera.viewMatrix(GetScreenSize()));
//           EndRender2d();
//       }
//   };
//
//   if (auto app = sgl::App::Create()) { app.value()->run(state); }
//   sgl::Terminate();
//
// Fixed-Timestep: onFixedUpdate läuft konfigurierbar oft pro Frame,
// onUpdate/onRender mit variablem Delta. requestExit() beendet die Schleife.
// ─────────────────────────────────────────────────────────────────────────────

#include <expected>
#include <functional>
#include <memory>

#include "Error.hpp"
#include "Events.hpp"
#include "Time.hpp"
#include "Types.hpp"
#include "Window.hpp"

namespace sgl {

namespace scene {
class Scene;
}

namespace engine {
class FrameGraph;
class InputMap;
class SystemScheduler;
}

// Zeitinformationen des aktuellen Frames.
struct FrameTiming {
    f64 totalSeconds{0.0};       // Summe der Frame-Deltas, startet bei 0
    f64 deltaSeconds{0.0};       // variables Delta des Frames (geclampt)
    f32 fixedDeltaSeconds{0.0f}; // konfiguriertes fixed delta
    u32 fixedSteps{0};           // ausgeführte fixed updates im Frame
    u64 frameCount{0};
};

class App;

class AppState {
public:
    virtual ~AppState() = default;

    // Einmalig beim Start von App::run().
    virtual void onEnter(App&) {}
    // Einmalig nach Beendigung der Hauptschleife.
    virtual void onExit(App&) {}
    // Nach PollEvents, vor fixed/update; Input hier lesen.
    virtual void onInput(App&) {}
    // Konstantes Delta; maxFixedStepsPerFrame begrenzt die Anzahl pro Frame.
    virtual void onFixedUpdate(App&, f32) {}
    // Variables Delta für nicht-simulierende Logik.
    virtual void onUpdate(App&, f32) {}
    // Rendern: hier Batches füllen und Renderpasses ausführen.
    virtual void onRender(App&) = 0;
};

class App final {
public:
    struct Config {
        WindowHints window;
        f32 fixedDeltaSeconds{1.0f / 60.0f}; // 0 deaktiviert fixed updates
        u32 maxFixedStepsPerFrame{5};        // Catch-up-Grenze
        f32 maxDeltaSeconds{0.1f};           // Frame-Delta-Limit
        i32 swapInterval{1};                 // 0 = aus, 1 = vsync, -1 = adaptiv

        // Opt-in: App legt eine Scene + SystemScheduler an und ruft die Systeme
        // im Fixed-/Variable-/Render-Schritt auf. Bestehende AppState-Nutzer
        // bleiben unberuehrt.
        bool useScene{false};
        // false: der Nutzer rendert selbst (z. B. eigenes Begin/EndFrame im
        // onRender-Callback); true: App treibt FrameGraph + Scheduler.
        bool autoRender{true};
    };

    struct Callbacks {
        std::function<void(App&)> onEnter;
        std::function<void(App&)> onExit;
        std::function<void(scene::Scene&, f32)> onFixedUpdate;
        std::function<void(scene::Scene&, f32)> onUpdate;
        std::function<void(scene::Scene&, engine::FrameGraph&)> onRender;
    };

    // Erstellt App + Fenster (InitWindow ist in App::Create enthalten).
    [[nodiscard]] static std::expected<std::unique_ptr<App>, Error> Create();
    [[nodiscard]] static std::expected<std::unique_ptr<App>, Error> Create(const Config& config);
    [[nodiscard]] static std::expected<std::unique_ptr<App>, Error>
    Create(const Config& config, Callbacks callbacks);

    explicit App(std::unique_ptr<Window> window) noexcept;
    App(std::unique_ptr<Window> window, const Config& config) noexcept;
    ~App();

    App(const App&) = delete;
    App& operator=(const App&) = delete;
    App(App&&) = delete;
    App& operator=(App&&) = delete;

    [[nodiscard]] Window& getWindow() noexcept { return *m_window; }
    [[nodiscard]] const Window& getWindow() const noexcept { return *m_window; }
    [[nodiscard]] const Config& getConfig() const noexcept { return m_config; }
    [[nodiscard]] const FrameTiming& getTiming() const noexcept { return m_timing; }
    [[nodiscard]] f64 getTimeSeconds() const noexcept { return m_timing.totalSeconds; }

    // Nur gesetzt, wenn Config::useScene aktiv ist.
    [[nodiscard]] scene::Scene* getScene() noexcept { return m_scene.get(); }
    [[nodiscard]] const scene::Scene* getScene() const noexcept { return m_scene.get(); }
    [[nodiscard]] engine::SystemScheduler* getScheduler() noexcept { return m_scheduler.get(); }
    [[nodiscard]] const engine::SystemScheduler* getScheduler() const noexcept {
        return m_scheduler.get();
    }
    [[nodiscard]] engine::FrameGraph* getFrameGraph() noexcept { return m_frameGraph.get(); }
    [[nodiscard]] const engine::FrameGraph* getFrameGraph() const noexcept {
        return m_frameGraph.get();
    }
    [[nodiscard]] engine::InputMap* getInputMap() noexcept { return m_inputMap.get(); }
    [[nodiscard]] const engine::InputMap* getInputMap() const noexcept {
        return m_inputMap.get();
    }

    // Beendet die Schleife nach dem aktuellen Schritt. Setzt zusätzlich das
    // Close-Flag des Fensters.
    void requestExit() noexcept;
    [[nodiscard]] bool isExitRequested() const noexcept { return m_exitRequested; }

    // Läuft, bis requestExit()/isCloseRequested() auslösen. Ruft onEnter und
    // onExit immer auf, auch bei sofortigem Abbruch durch das Fenster.
    void run(AppState& state);

    // Lambda-Variante ohne AppState-Unterklasse. Benoetigt useScene=true.
    void run();

    // Callback-Mitglieder fuer run(). Werden nur gesetzt, wenn benoetigt.
    std::function<void(App&)> onEnter;
    std::function<void(App&)> onExit;
    std::function<void(scene::Scene&, f32)> onFixedUpdate;
    std::function<void(scene::Scene&, f32)> onUpdate;
    std::function<void(scene::Scene&, engine::FrameGraph&)> onRender;

private:
    Config m_config;
    std::unique_ptr<Window> m_window;
    std::unique_ptr<scene::Scene> m_scene;
    std::unique_ptr<engine::SystemScheduler> m_scheduler;
    std::unique_ptr<engine::FrameGraph> m_frameGraph;
    std::unique_ptr<engine::InputMap> m_inputMap;
    FrameTiming m_timing{};
    bool m_exitRequested{false};
};

} // namespace sgl
