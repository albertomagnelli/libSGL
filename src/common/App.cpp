#include <sgl/App.hpp>

#include <algorithm>
#include <utility>

#include <sgl/Init.hpp>
#include <sgl/Log.hpp>
#include <sgl/engine/FrameGraph.hpp>
#include <sgl/engine/InputMap.hpp>
#include <sgl/engine/InputSystem.hpp>
#include <sgl/scene/Scene.hpp>

namespace sgl {

std::expected<std::unique_ptr<App>, Error> App::Create() {
    return App::Create(Config{});
}

std::expected<std::unique_ptr<App>, Error> App::Create(const Config& config) {
    if (auto initialized = Init(); !initialized) {
        return std::unexpected(std::move(initialized).error());
    }

    auto window = Window::Create(config.window);
    if (!window) {
        return std::unexpected(std::move(window).error());
    }

    return std::make_unique<App>(std::move(*window), config);
}

std::expected<std::unique_ptr<App>, Error> App::Create(const Config& config,
                                                       Callbacks callbacks) {
    auto app = Create(config);
    if (!app) return app;

    (*app)->onEnter = std::move(callbacks.onEnter);
    (*app)->onExit = std::move(callbacks.onExit);
    (*app)->onFixedUpdate = std::move(callbacks.onFixedUpdate);
    (*app)->onUpdate = std::move(callbacks.onUpdate);
    (*app)->onRender = std::move(callbacks.onRender);
    return app;
}

App::App(std::unique_ptr<Window> window) noexcept : App(std::move(window), Config{}) {}

App::App(std::unique_ptr<Window> window, const Config& config) noexcept
    : m_config(config), m_window(std::move(window)) {
    if (m_window == nullptr) {
        SLOGE << "App: Fenster ist ungueltig";
        m_exitRequested = true;
    }

    if (m_config.useScene) {
        try {
            m_scene = std::make_unique<scene::Scene>("Scene");
            m_frameGraph = std::make_unique<engine::FrameGraph>();
            m_inputSystem = std::make_unique<engine::InputSystem>();
        } catch (...) {
            SLOGE << "App: Scene konnte nicht angelegt werden";
            m_exitRequested = true;
        }
    }
}

App::~App() = default;

engine::InputMap* App::getInputMap() noexcept {
    return m_inputSystem ? &m_inputSystem->map() : nullptr;
}

const engine::InputMap* App::getInputMap() const noexcept {
    return m_inputSystem ? &m_inputSystem->map() : nullptr;
}

engine::InputSystem* App::getInputSystem() noexcept {
    return m_inputSystem.get();
}

const engine::InputSystem* App::getInputSystem() const noexcept {
    return m_inputSystem.get();
}

void App::requestExit() noexcept {
    m_exitRequested = true;
    if (m_window != nullptr) {
        m_window->setCloseRequested(true);
    }
}

void App::run(AppState& state) {
    if (m_exitRequested || (m_window == nullptr)) {
        state.onExit(*this);
        return;
    }

    m_window->makeContextCurrent();
    m_window->setSwapInterval(m_config.swapInterval);

    state.onEnter(*this);

    f64 lastTime = GetTime();
    f64 fixedAccumulator = 0.0;

    while (!m_exitRequested && !m_window->isCloseRequested()) {
        PollEvents();
        if (m_exitRequested || m_window->isCloseRequested())
            break;
        if (m_inputSystem != nullptr) {
            if (m_scene != nullptr) {
                m_inputSystem->update(m_window.get(), m_scene->world);
            } else {
                m_inputSystem->update(m_window.get());
            }
        }

        const f64 now = GetTime();
        f64 delta = now - lastTime;
        lastTime = now;
        delta = std::clamp(delta, 0.0, std::max(static_cast<f64>(m_config.maxDeltaSeconds), 0.0));

        m_timing.deltaSeconds = delta;
        m_timing.totalSeconds += delta;

        state.onInput(*this);
        if (m_exitRequested || m_window->isCloseRequested())
            break;

        m_timing.fixedSteps = 0;
        if (m_config.fixedDeltaSeconds > 0.0f) {
            fixedAccumulator += delta;
            const f64 fixedDelta = static_cast<f64>(m_config.fixedDeltaSeconds);

            while (fixedAccumulator >= fixedDelta &&
                   m_timing.fixedSteps < m_config.maxFixedStepsPerFrame) {
                state.onFixedUpdate(*this, m_config.fixedDeltaSeconds);
                if (m_scene) {
                    m_scene->world.run_pipeline(m_scene->fixedPipeline(),
                                                m_config.fixedDeltaSeconds);
                }
                fixedAccumulator -= fixedDelta;
                ++m_timing.fixedSteps;

                if (m_exitRequested || m_window->isCloseRequested())
                    break;
            }

            // Catch-up begrenzen, damit nach einem Hänger keine Lawine von
            // Fixed-Steps entsteht.
            if (m_timing.fixedSteps >= m_config.maxFixedStepsPerFrame) {
                fixedAccumulator = std::min(fixedAccumulator, fixedDelta);
            }
        }

        state.onUpdate(*this, delta);
        if (m_scene) {
            m_scene->world.progress(static_cast<f32>(delta));
        }
        if (m_exitRequested || m_window->isCloseRequested())
            break;

        const bool sceneFrame =
            m_config.useScene && m_config.autoRender && m_scene && m_frameGraph;
        if (sceneFrame) {
            const ivec2 framebuffer = m_window->getFramebufferSize();
            m_frameGraph->setViewport(vec2(static_cast<f32>(framebuffer.x),
                                           static_cast<f32>(framebuffer.y)));
            m_frameGraph->beginFrame(Render3dSettings{});
        }

        state.onRender(*this);

        if (sceneFrame) {
            m_scene->world.run_pipeline(m_scene->renderPipeline(), static_cast<f32>(delta));
            m_frameGraph->endFrame();
        }
        if (m_exitRequested || m_window->isCloseRequested())
            break;

        m_window->swapBuffers();
        ++m_timing.frameCount;
    }

    state.onExit(*this);
}

void App::run() {
    class LambdaState final : public AppState {
    public:
        void onEnter(App& app) override {
            if (app.onEnter) app.onEnter(app);
        }
        void onExit(App& app) override {
            if (app.onExit) app.onExit(app);
        }
        void onFixedUpdate(App& app, const f32 dt) override {
            if (app.onFixedUpdate && app.getScene() != nullptr) {
                app.onFixedUpdate(*app.getScene(), dt);
            }
        }
        void onUpdate(App& app, const f32 dt) override {
            if (app.onUpdate && app.getScene() != nullptr) {
                app.onUpdate(*app.getScene(), dt);
            }
        }
        void onRender(App& app) override {
            if (app.onRender && app.getScene() != nullptr && app.getFrameGraph() != nullptr) {
                app.onRender(*app.getScene(), *app.getFrameGraph());
            }
        }
    };

    LambdaState state;
    run(state);
}

} // namespace sgl
