#pragma once

#include <unordered_set>

#include "sgl/ecs/Components.hpp"
#include "sgl/ecs/Registry.hpp"

namespace sgl::ecs {

// Berechnet die Weltmatrizen aller Transform-Komponenten. Die Hierarchie wird
// von den Wurzeln aus abgelaufen; Zyklen werden als EcsError gemeldet.
class TransformSystem {
public:
    static void update(Registry& registry) {
        std::unordered_set<u32> visited;

        // Wurzeln zuerst, damit Kinder genau eine Eltern-Weltmatrix erben.
        for (auto [entity, transform] : registry.view<Transform>()) {
            if (transform.parent != kNullEntity && registry.alive(transform.parent) &&
                registry.has<Transform>(transform.parent)) {
                continue;
            }
            std::unordered_set<u32> path;
            updateEntity(registry, entity, mat4(1.0f), path, visited);
        }

        // Nicht erreichbare Knoten sind Zyklen ohne Wurzel.
        for (auto [entity, transform] : registry.view<Transform>()) {
            (void)transform;
            if (visited.count(entity.id) != 0) continue;
            std::unordered_set<u32> path;
            updateEntity(registry, entity, mat4(1.0f), path, visited);
        }
    }

private:
    static void updateEntity(Registry& registry, const Entity entity, const mat4& parentWorld,
                             std::unordered_set<u32>& path, std::unordered_set<u32>& visited) {
        if (path.count(entity.id) != 0) throw EcsError("Transform-Zyklus");
        if (visited.count(entity.id) != 0) return;

        path.insert(entity.id);
        visited.insert(entity.id);

        Transform& transform = registry.get<Transform>(entity);
        transform.world = parentWorld * transform.localMatrix();
        transform.dirty = false;

        for (const Entity child : transform.children) {
            if (!registry.alive(child) || !registry.has<Transform>(child)) continue;
            updateEntity(registry, child, transform.world, path, visited);
        }

        path.erase(entity.id);
    }
};

}  // namespace sgl::ecs
