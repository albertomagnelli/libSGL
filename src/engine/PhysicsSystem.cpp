#include <sgl/engine/PhysicsSystem.hpp>

#include <cmath>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

namespace sgl::engine {
namespace {

Aabb2d WorldAabb2d(const Collider2d& collider, const ecs::Transform& transform) {
    const vec2 position(transform.world[3].x, transform.world[3].y);
    const vec2 scale(std::abs(transform.scale.x), std::abs(transform.scale.y));
    return Aabb2d{position + collider.shape.min * scale, position + collider.shape.max * scale};
}

Aabb3d WorldAabb3d(const Collider3d& collider, const ecs::Transform& transform) {
    const vec3 position(transform.world[3]);
    const vec3 scale(std::abs(transform.scale.x), std::abs(transform.scale.y),
                     std::abs(transform.scale.z));
    return Aabb3d{position + collider.shape.min * scale, position + collider.shape.max * scale};
}

}  // namespace

void PhysicsSystem::update2d(scene::Scene& scene, const f32 dt) {
    std::vector<std::pair<ecs::Entity, Aabb2d>> colliders;
    for (auto [entity, collider, transform] :
         scene.registry.view<Collider2d, ecs::Transform>()) {
        if (collider.isTrigger) continue;
        colliders.emplace_back(entity, WorldAabb2d(collider, transform));
    }

    std::vector<Aabb2d> staticColliders;
    staticColliders.reserve(colliders.size());

    for (auto [entity, body, collider, transform] :
         scene.registry.view<Rigidbody2d, Collider2d, ecs::Transform>()) {
        if (body.isKinematic || collider.isTrigger) continue;

        ApplyGravity(body.motion, gravity2d, dt);

        Aabb2d box = WorldAabb2d(collider, transform);
        const vec2 before = box.center();

        staticColliders.clear();
        for (const auto& [otherEntity, otherBox] : colliders) {
            if (otherEntity != entity) staticColliders.push_back(otherBox);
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
}

void PhysicsSystem::update3d(scene::Scene& scene, const f32 dt) {
    std::vector<std::pair<ecs::Entity, Aabb3d>> colliders;
    for (auto [entity, collider, transform] :
         scene.registry.view<Collider3d, ecs::Transform>()) {
        if (collider.isTrigger) continue;
        colliders.emplace_back(entity, WorldAabb3d(collider, transform));
    }

    std::vector<Aabb3d> staticColliders;
    staticColliders.reserve(colliders.size());

    for (auto [entity, body, collider, transform] :
         scene.registry.view<Rigidbody3d, Collider3d, ecs::Transform>()) {
        if (body.isKinematic || collider.isTrigger) continue;

        ApplyGravity(body.motion, gravity3d, dt);

        Aabb3d box = WorldAabb3d(collider, transform);
        const vec3 before = box.center();

        staticColliders.clear();
        for (const auto& [otherEntity, otherBox] : colliders) {
            if (otherEntity != entity) staticColliders.push_back(otherBox);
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
}

void PhysicsSystem::onFixedUpdate(scene::Scene& scene, const f32 dt) {
    if (!enabled) return;

    ecs::TransformSystem::update(scene.registry);
    update2d(scene, dt);

    ecs::TransformSystem::update(scene.registry);
    update3d(scene, dt);
}

}  // namespace sgl::engine
