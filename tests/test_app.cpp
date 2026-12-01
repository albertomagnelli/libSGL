#include <catch_amalgamated.hpp>

#include <chrono>
#include <thread>

#include <memory>

#include <sgl/App.hpp>
#include <sgl/scene/Scene.hpp>

using namespace sgl;

namespace {

class CountingState final : public AppState {
public:
    void onEnter(App&) override { ++entered; }
    void onInput(App&) override { ++inputs; }
    void onFixedUpdate(App&, f32) override { ++fixed; }
    void onUpdate(App&, f32 delta) override {
        ++updates;
        lastDelta = delta;
    }
    void onRender(App&) override {
        ++renders;
        if (renders >= kTargetRenders)
            appExited->requestExit();
    }
    void onExit(App&) override { ++exited; }

    u32 entered{0};
    u32 inputs{0};
    u32 fixed{0};
    u32 updates{0};
    u32 renders{0};
    u32 exited{0};
    f32 lastDelta{0.0f};
    App* appExited{nullptr};
    static constexpr u32 kTargetRenders = 4;
};

} // namespace

TEST_CASE("App führt AppState in einem Fixed-Timestep aus", "[app]") {
    App::Config config;
    config.window.width = 160;
    config.window.height = 120;
    config.window.title = "sgl app test";
    config.window.visible = false;
    config.window.contextVersionMajor = 4;
    config.window.contextVersionMinor = 6;
    config.window.contextProfile = ContextProfile::Core;
    config.swapInterval = 0;
    config.fixedDeltaSeconds = 1.0f / 60.0f;

    auto app = App::Create(config);
    if (!app) {
        SKIP("Kein Fenster vorhanden.");
    }

    CountingState state;
    state.appExited = app.value().get();
    app.value()->run(state);
    // App/Timing vor dem Freigeben erfassen.
    const FrameTiming timing = app.value()->getTiming();
    app->reset();
    Terminate();

    REQUIRE(state.entered == 1);
    REQUIRE(state.exited == 1);
    REQUIRE(state.renders >= CountingState::kTargetRenders);
    REQUIRE(state.inputs > 0);
    REQUIRE(state.updates > 0);
    // Fixed updates können bei sehr schnellen Frames aussetzen; das ist
    // korrektes Verhalten des Catch-up-Timesteps.
    REQUIRE(state.lastDelta >= 0.0f);
    // requestExit passiert in onRender; der Frame endet dort ohne swap, der
    // Zähler zählt nur vollständig beendete Frames.
    REQUIRE(timing.frameCount >= CountingState::kTargetRenders - 1);
    REQUIRE(timing.totalSeconds >= 0.0);
}

namespace {

struct SceneProbe {
    u32 updates{0};
    u32 fixed{0};
    u32 renders{0};
};

// Beendet die Schleife erst, wenn mindestens ein Fixed-Update lief. Bei sehr
// schnellen Frames kann das einige Durchlaeufe dauern.
class SceneRunState final : public AppState {
public:
    SceneProbe* probe{nullptr};
    App* app{nullptr};
    u32 renders{0};

    void onRender(App&) override {
        ++renders;
        // Einmal kurz warten, damit der Fixed-Akkumulator sicher einen Schritt
        // erreicht (die Schleife ist sonst auf sehr schnellen Rechnern < 1 Frame).
        if (renders == 1) std::this_thread::sleep_for(std::chrono::milliseconds(30));
        if ((probe != nullptr && probe->fixed > 0) || renders >= 600) {
            app->requestExit();
        }
    }
};

}  // namespace

TEST_CASE("App treibt optionale Scene-Systeme", "[app][scene][system]") {
    App::Config config;
    config.window.width = 160;
    config.window.height = 120;
    config.window.title = "sgl app scene test";
    config.window.visible = false;
    config.window.contextVersionMajor = 4;
    config.window.contextVersionMinor = 6;
    config.window.contextProfile = ContextProfile::Core;
    config.swapInterval = 0;
    config.fixedDeltaSeconds = 1.0f / 60.0f;
    config.useScene = true;

    auto app = App::Create(config);
    if (!app) {
        SKIP("Kein Fenster vorhanden.");
    }

    REQUIRE(app.value()->getScene() != nullptr);

    auto& scene = *app.value()->getScene();
    auto probe = std::make_shared<SceneProbe>();
    scene.world.system("ProbeUpdate").kind(flecs::OnUpdate).run(
        [probe](flecs::iter&) { ++probe->updates; });
    scene.world.system("ProbeFixed").kind(scene.fixedPhase()).run(
        [probe](flecs::iter&) { ++probe->fixed; });
    scene.world.system("ProbeRender").kind(scene.renderPhase()).run(
        [probe](flecs::iter&) { ++probe->renders; });

    SceneRunState state;
    state.probe = probe.get();
    state.app = app.value().get();
    app.value()->run(state);
    const FrameTiming timing = app.value()->getTiming();
    // Die Probe haengt an der Scene und wird mit der App freigegeben.
    const u32 probeUpdates = probe->updates;
    const u32 probeFixed = probe->fixed;
    const u32 probeRenders = probe->renders;
    app->reset();
    Terminate();

    REQUIRE(timing.frameCount > 0);
    REQUIRE(state.renders > 0);
    REQUIRE(probeUpdates > 0);
    REQUIRE(probeFixed > 0);
    REQUIRE(probeRenders > 0);
}

TEST_CASE("App fuehrt Lambda-Callbacks ohne AppState aus", "[app][lambda]") {
    App::Config config;
    config.window.width = 160;
    config.window.height = 120;
    config.window.title = "sgl app lambda test";
    config.window.visible = false;
    config.window.contextVersionMajor = 4;
    config.window.contextVersionMinor = 6;
    config.window.contextProfile = ContextProfile::Core;
    config.swapInterval = 0;
    config.useScene = true;

    auto app = App::Create(config);
    if (!app) SKIP("Kein Fenster vorhanden.");

    App* appPtr = app.value().get();
    u32 entered = 0;
    u32 exited = 0;
    u32 updates = 0;
    u32 renders = 0;

    appPtr->onEnter = [&](App&) { ++entered; };
    appPtr->onExit = [&](App&) { ++exited; };
    appPtr->onUpdate = [&](scene::Scene&, f32) { ++updates; };
    appPtr->onRender = [&](scene::Scene&, engine::FrameGraph&) {
        ++renders;
        if (renders >= 3) appPtr->requestExit();
    };

    appPtr->run();
    app->reset();
    Terminate();

    REQUIRE(entered == 1);
    REQUIRE(exited == 1);
    REQUIRE(updates >= 3);
    REQUIRE(renders >= 3);
}

TEST_CASE("App stellt bei useScene einen InputMap bereit", "[app][inputmap]") {
    App::Config config;
    config.window.width = 160;
    config.window.height = 120;
    config.window.visible = false;
    config.useScene = true;

    auto app = App::Create(config);
    if (!app) SKIP("Kein Fenster vorhanden.");

    REQUIRE(app.value()->getInputMap() != nullptr);
    REQUIRE(app.value()->getFrameGraph() != nullptr);

    App::Config plain;
    plain.useScene = false;
    auto plainApp = App::Create(plain);
    if (plainApp) {
        REQUIRE(plainApp.value()->getInputMap() == nullptr);
        plainApp->reset();
    }
    app->reset();
    Terminate();
}

TEST_CASE("App::Create akzeptiert Callback-Buendel", "[app][lambda][callbacks]") {
    App::Config config;
    config.window.width = 160;
    config.window.height = 120;
    config.window.visible = false;
    config.useScene = true;

    u32 renders = 0;
    u32 updates = 0;
    App* appPtr = nullptr;

    App::Callbacks callbacks;
    callbacks.onUpdate = [&](scene::Scene&, f32) { ++updates; };
    callbacks.onRender = [&](scene::Scene&, engine::FrameGraph&) {
        ++renders;
        if (renders >= 2) appPtr->requestExit();
    };

    auto app = App::Create(config, std::move(callbacks));
    if (!app) SKIP("Kein Fenster vorhanden.");
    appPtr = app.value().get();

    appPtr->run();
    app->reset();
    Terminate();

    REQUIRE(renders >= 2);
    REQUIRE(updates >= 2);
}
