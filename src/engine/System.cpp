#include <sgl/engine/System.hpp>

namespace sgl::engine {

void SystemScheduler::add(std::unique_ptr<System> system) {
    if (system == nullptr) return;
    m_systems.push_back(std::move(system));
}

void SystemScheduler::update(scene::Scene& scene, const f32 dt) {
    for (const auto& system : m_systems) {
        if (system != nullptr) system->onUpdate(scene, dt);
    }
}

void SystemScheduler::fixedUpdate(scene::Scene& scene, const f32 dt) {
    for (const auto& system : m_systems) {
        if (system != nullptr) system->onFixedUpdate(scene, dt);
    }
}

void SystemScheduler::render(scene::Scene& scene, FrameGraph& graph) {
    for (const auto& system : m_systems) {
        if (system != nullptr) system->onRender(scene, graph);
    }
}

}  // namespace sgl::engine
