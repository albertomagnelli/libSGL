#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · Prefab
//
// Eine Prefab ist ein isolierter Entity-Teilbaum. instantiate() klont ihn in
// eine Ziel-Scene; bekannte ECS-/Render-/Physik-/Audio-Komponenten werden
// mitkopiert (Handles teilen die Ressourcen).
// ─────────────────────────────────────────────────────────────────────────────

#include <expected>
#include <string>

#include "sgl/ecs/Registry.hpp"
#include "sgl/scene/Scene.hpp"

namespace sgl::engine {

class Prefab {
public:
    Prefab() = default;

    // Kopiert den Teilbaum ab root in eine eigenstaendige Registry.
    [[nodiscard]] static std::expected<Prefab, std::string>
    FromScene(const scene::Scene& source, ecs::Entity root);

    // Klont die Prefab in target. placement wird als Eltern-Transform auf die
    // Wurzel angewendet (Identity erhaelt die Prefab-Transform).
    [[nodiscard]] ecs::Entity instantiate(scene::Scene& target,
                                          const ecs::Transform& placement = {}) const;

    [[nodiscard]] bool isValid() const noexcept {
        return m_root != ecs::kNullEntity && m_registry.alive(m_root);
    }
    [[nodiscard]] ecs::Entity getRoot() const noexcept { return m_root; }
    [[nodiscard]] const ecs::Registry& getRegistry() const noexcept { return m_registry; }

private:
    ecs::Registry m_registry;
    ecs::Entity   m_root{ecs::kNullEntity};
};

}  // namespace sgl::engine
