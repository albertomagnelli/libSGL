#include <sgl/App.hpp>

#include <algorithm>
#include <utility>

#include <sgl/Init.hpp>
#include <sgl/Log.hpp>
#include <sgl/engine/FrameGraph.hpp>
#include <sgl/engine/System.hpp>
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
            m_scheduler = std::make_unique<engine::SystemScheduler>();
            m_frameGraph = std::make_unique<engine::FrameGraph>();
        } catch (...) {
            SLOGE << "App: Scene/Scheduler konnte nicht angelegt werden";
            m_exitRequested = true;
        }
    }
}

App::~App() = default;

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
                if (m_scheduler && m_scene) {
                    m_scheduler->fixedUpdate(*m_scene, m_config.fixedDeltaSeconds);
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
        if (m_scheduler && m_scene) {
            m_scheduler->update(*m_scene, static_cast<f32>(delta));
        }
        if (m_exitRequested || m_window->isCloseRequested())
            break;

        state.onRender(*this);
        if (m_exitRequested || m_window->isCloseRequested())
            break;

        if (m_scheduler && m_scene && m_frameGraph) {
            m_frameGraph->beginFrame(Render3dSettings{});
            m_scheduler->render(*m_scene, *m_frameGraph);
            m_frameGraph->endFrame();
        }

        m_window->swapBuffers();
        ++m_timing.frameCount;
    }

    state.onExit(*this);
}

} // namespace sgl
