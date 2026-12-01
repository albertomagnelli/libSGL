#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · EventBus
//
// Typisierte Events ohne String-Namen. Handler werden pro Typ registriert;
// emit() ruft sie sofort auf, post() stellt sie fuer dispatch() in die Queue.
// ─────────────────────────────────────────────────────────────────────────────

#include <functional>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <vector>

#include "sgl/scene/Entity.hpp"

namespace sgl {

namespace scene {
class Scene;
}

struct CollisionEnter {
    scene::Entity a{};
    scene::Entity b{};
};

struct CollisionExit {
    scene::Entity a{};
    scene::Entity b{};
};

struct TriggerEnter {
    scene::Entity a{};
    scene::Entity b{};
};

struct TriggerExit {
    scene::Entity a{};
    scene::Entity b{};
};

struct SceneLoaded {
    scene::Scene* scene{nullptr};
};

class EventBus {
public:
    template <class T>
    void on(std::function<void(const T&)> handler) {
        m_handlers[std::type_index(typeid(T))].push_back(
            [handler = std::move(handler)](const void* event) {
                handler(*static_cast<const T*>(event));
            });
    }

    template <class T>
    void emit(const T& event) {
        const auto found = m_handlers.find(std::type_index(typeid(T)));
        if (found == m_handlers.end()) return;
        for (const Handler& handler : found->second) handler(&event);
    }

    template <class T>
    void post(const T& event) {
        m_queue.emplace_back([this, event] { emit(event); });
    }

    void dispatch() {
        auto queue = std::move(m_queue);
        m_queue.clear();
        for (const auto& action : queue) action();
    }

    void clear() {
        m_handlers.clear();
        m_queue.clear();
    }

    [[nodiscard]] bool hasHandlers(std::type_index type) const {
        return m_handlers.contains(type);
    }

private:
    using Handler = std::function<void(const void*)>;
    std::unordered_map<std::type_index, std::vector<Handler>> m_handlers;
    std::vector<std::function<void()>> m_queue;
};

}  // namespace sgl
