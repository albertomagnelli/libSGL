#include <sgl/engine/PhysicsSystem.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

namespace sgl::engine {
namespace {

Aabb2d WorldAabb2d(const Collider2d& collider, const scene::Transform& transform) {
    const vec2 position(transform.world[3].x, transform.world[3].y);
    const vec2 scale(std::abs(transform.scale.x), std::abs(transform.scale.y));
    return Aabb2d{position + collider.shape.min * scale, position + collider.shape.max * scale};
}

Aabb3d WorldAabb3d(const Collider3d& collider, const scene::Transform& transform) {
    const vec3 position(transform.world[3]);
    const vec3 scale(std::abs(transform.scale.x), std::abs(transform.scale.y),
                     std::abs(transform.scale.z));
    return Aabb3d{position + collider.shape.min * scale, position + collider.shape.max * scale};
}

std::pair<std::uint64_t, std::uint64_t> PairKey(const scene::Entity a, const scene::Entity b) {
    const std::uint64_t left = a.id();
    const std::uint64_t right = b.id();
    return left < right ? std::make_pair(left, right) : std::make_pair(right, left);
}

}  // namespace

void PhysicsSystem::emitEvents(scene::Scene& scene, OverlapMap& previous,
                               const OverlapMap& current) {
    for (const auto& [key, old] : previous) {
        if (current.contains(key)) continue;
        if (old.trigger) {
            scene.events.emit(TriggerExit{old.a, old.b});
        } else {
            scene.events.emit(CollisionExit{old.a, old.b});
        }
    }
    for (const auto& [key, now] : current) {
        if (previous.contains(key)) continue;
        if (now.trigger) {
            scene.events.emit(TriggerEnter{now.a, now.b});
        } else {
            scene.events.emit(CollisionEnter{now.a, now.b});
        }
    }
    previous = current;
}

void PhysicsSystem::update2d(scene::Scene& scene, const f32 dt) {
    struct ColliderEntry {
        scene::Entity entity{};
        Aabb2d box{};
        bool trigger{false};
    };

    std::vector<ColliderEntry> colliders;
    scene.world.each(
        [&](flecs::entity entity, Collider2d& collider, scene::Transform& transform) {
            colliders.push_back(
                ColliderEntry{entity, WorldAabb2d(collider, transform), collider.isTrigger});
        });

    std::vector<Aabb2d> staticColliders;
    staticColliders.reserve(colliders.size());
    OverlapMap current;

    scene.world.each(
        [&](flecs::entity entity, Rigidbody2d& body, Collider2d& collider,
            scene::Transform& transform) {
            Aabb2d box = WorldAabb2d(collider, transform);

            if (!body.isKinematic && !collider.isTrigger) {
                ApplyGravity(body.motion, gravity2d, dt);

                const vec2 before = box.center();
                staticColliders.clear();
                for (const ColliderEntry& other : colliders) {
                    if (other.entity != entity && !other.trigger) {
                        staticColliders.push_back(other.box);
                    }
                }

                const MoveResult2d result = MoveAndSlide(box, body.motion, dt, staticColliders);
                const vec2 delta = box.center() - before;

                transform.position.x += delta.x;
                transform.position.y += delta.y;
                transform.world[3][0] += delta.x;
                transform.world[3][1] += delta.y;
                transform.dirty = true;

                body.grounded = result.grounded;
                body.collisions += result.collisions;
            }

            for (const ColliderEntry& other : colliders) {
                if (other.entity == entity) continue;
                if (!Overlaps(box.expanded(0.01f), other.box)) continue;

                const bool trigger = collider.isTrigger || other.trigger;
                current.emplace(PairKey(entity, other.entity),
                                Overlap{entity, other.entity, trigger});
            }
        });

    emitEvents(scene, m_previous2d, current);
}

void PhysicsSystem::update3d(scene::Scene& scene, const f32 dt) {
    struct ColliderEntry {
        scene::Entity entity{};
        Aabb3d box{};
        bool trigger{false};
    };

    std::vector<ColliderEntry> colliders;
    scene.world.each(
        [&](flecs::entity entity, Collider3d& collider, scene::Transform& transform) {
            colliders.push_back(
                ColliderEntry{entity, WorldAabb3d(collider, transform), collider.isTrigger});
        });

    std::vector<Aabb3d> staticColliders;
    staticColliders.reserve(colliders.size());
    OverlapMap current;

    scene.world.each(
        [&](flecs::entity entity, Rigidbody3d& body, Collider3d& collider,
            scene::Transform& transform) {
            Aabb3d box = WorldAabb3d(collider, transform);

            if (!body.isKinematic && !collider.isTrigger) {
                ApplyGravity(body.motion, gravity3d, dt);

                const vec3 before = box.center();
                staticColliders.clear();
                for (const ColliderEntry& other : colliders) {
                    if (other.entity != entity && !other.trigger) {
                        staticColliders.push_back(other.box);
                    }
                }

                const MoveResult3d result = MoveAndSlide(box, body.motion, dt, staticColliders);
                const vec3 delta = box.center() - before;

                transform.position += delta;
                transform.world[3][0] += delta.x;
                transform.world[3][1] += delta.y;
                transform.world[3][2] += delta.z;
                transform.dirty = true;

                body.grounded = result.grounded;
                body.collisions += result.collisions;
            }

            for (const ColliderEntry& other : colliders) {
                if (other.entity == entity) continue;
                if (!Overlaps(box.expanded(0.01f), other.box)) continue;

                const bool trigger = collider.isTrigger || other.trigger;
                current.emplace(PairKey(entity, other.entity),
                                Overlap{entity, other.entity, trigger});
            }
        });

    emitEvents(scene, m_previous3d, current);
}

void PhysicsSystem::onFixedUpdate(scene::Scene& scene, const f32 dt) {
    if (!enabled) return;

    scene.updateTransforms();
    update2d(scene, dt);

    scene.updateTransforms();
    update3d(scene, dt);
}

std::shared_ptr<PhysicsSystem> RegisterPhysicsSystem(flecs::world& world, scene::Scene& scene,
                                                     std::shared_ptr<PhysicsSystem> system) {
    if (!system) system = std::make_shared<PhysicsSystem>();
    world.system("PhysicsSystem")
        .kind(scene.fixedPhase())
        .run([system, &scene](flecs::iter& it) {
            system->onFixedUpdate(scene, static_cast<f32>(it.delta_time()));
        });
    return system;
}

}  // namespace sgl::engine
