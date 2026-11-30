#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · System / SystemScheduler
//
// Systeme kapseln Verhalten (Update, Fixed-Update, Render) und werden in
// Anlagereihenfolge ausgefuehrt. Der Scheduler besitzt die Systeme; die Scene
// bleibt reine Daten.
// ─────────────────────────────────────────────────────────────────────────────

#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

#include "sgl/engine/FrameGraph.hpp"
#include "sgl/scene/Scene.hpp"
#include "sgl/Types.hpp"

namespace sgl::engine {

class System {
public:
    virtual ~System() = default;

    virtual void onUpdate(scene::Scene& scene, f32 dt) {
        (void)scene;
        (void)dt;
    }
    virtual void onFixedUpdate(scene::Scene& scene, f32 dt) {
        (void)scene;
        (void)dt;
    }
    virtual void onRender(scene::Scene& scene, FrameGraph& graph) {
        (void)scene;
        (void)graph;
    }
};

class SystemScheduler {
public:
    SystemScheduler() = default;

    SystemScheduler(const SystemScheduler&) = delete;
    SystemScheduler& operator=(const SystemScheduler&) = delete;
    SystemScheduler(SystemScheduler&&) = default;
    SystemScheduler& operator=(SystemScheduler&&) = default;

    void add(std::unique_ptr<System> system);

    template <class T, class... Args>
    T& add(Args&&... args) {
        auto system = std::make_unique<T>(std::forward<Args>(args)...);
        T& reference = *system;
        m_systems.push_back(std::move(system));
        return reference;
    }

    void update(scene::Scene& scene, f32 dt);
    void fixedUpdate(scene::Scene& scene, f32 dt);
    void render(scene::Scene& scene, FrameGraph& graph);

    [[nodiscard]] std::size_t size() const noexcept { return m_systems.size(); }
    [[nodiscard]] bool isEmpty() const noexcept { return m_systems.empty(); }
    void clear() noexcept { m_systems.clear(); }

private:
    std::vector<std::unique_ptr<System>> m_systems;
};

}  // namespace sgl::engine
