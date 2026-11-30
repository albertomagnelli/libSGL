#include <sgl/engine/Prefab.hpp>

#include <vector>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <sgl/engine/Animator.hpp>
#include <sgl/engine/AudioSystem.hpp>
#include <sgl/engine/PhysicsSystem.hpp>
#include <sgl/engine/RenderComponents.hpp>
#include <sgl/engine/UiSystem.hpp>

namespace sgl::engine {
namespace {

using ecs::Entity;
using ecs::Registry;
using ecs::Transform;
using ecs::kNullEntity;

template <class T>
void CopyComponent(const Registry& source, const Entity from, Registry& target,
                   const Entity to) {
    if (const T* component = source.tryGet<T>(from)) {
        target.emplace<T>(to, *component);
    }
}

void CopyComponents(const Registry& source, const Entity from, Registry& target,
                    const Entity to) {
    CopyComponent<ecs::Name>(source, from, target, to);
    CopyComponent<ecs::Tag>(source, from, target, to);
    CopyComponent<Camera>(source, from, target, to);
    CopyComponent<Light>(source, from, target, to);
    CopyComponent<SpriteRenderer>(source, from, target, to);
    CopyComponent<MeshRenderer>(source, from, target, to);
    CopyComponent<Text2d>(source, from, target, to);
    CopyComponent<UiElement>(source, from, target, to);
    CopyComponent<Rigidbody2d>(source, from, target, to);
    CopyComponent<Collider2d>(source, from, target, to);
    CopyComponent<Rigidbody3d>(source, from, target, to);
    CopyComponent<Collider3d>(source, from, target, to);
    CopyComponent<AudioSource>(source, from, target, to);
    CopyComponent<AudioListenerComponent>(source, from, target, to);
    CopyComponent<Animator>(source, from, target, to);
}

void Decompose(const mat4& matrix, vec3& position, quat& rotation, vec3& scale) {
    position = vec3(matrix[3]);

    vec3 x(matrix[0]);
    vec3 y(matrix[1]);
    vec3 z(matrix[2]);
    scale = vec3(glm::length(x), glm::length(y), glm::length(z));

    x = scale.x > 1e-8f ? x / scale.x : vec3(1.0f, 0.0f, 0.0f);
    y = scale.y > 1e-8f ? y / scale.y : vec3(0.0f, 1.0f, 0.0f);
    z = scale.z > 1e-8f ? z / scale.z : vec3(0.0f, 0.0f, 1.0f);

    rotation = glm::normalize(glm::quat_cast(mat3(x, y, z)));
}

Entity CloneSubtree(const Registry& source, const Entity sourceEntity, Registry& target,
                    const Transform* placement, const bool isRoot) {
    if (!source.alive(sourceEntity)) return kNullEntity;

    const Entity copy = target.create();
    CopyComponents(source, sourceEntity, target, copy);

    const Transform* sourceTransform = source.tryGet<Transform>(sourceEntity);
    if (sourceTransform != nullptr) {
        Transform transform = *sourceTransform;
        transform.parent = kNullEntity;
        transform.children.clear();

        if (isRoot && placement != nullptr) {
            const mat4 local = placement->localMatrix() * transform.localMatrix();
            Decompose(local, transform.position, transform.rotation, transform.scale);
        }

        transform.world = transform.localMatrix();
        transform.dirty = true;
        target.emplace<Transform>(copy, transform);

        const std::vector<Entity> children = sourceTransform->children;
        for (const Entity child : children) {
            const Entity childCopy = CloneSubtree(source, child, target, nullptr, false);
            if (childCopy == kNullEntity) continue;

            if (Transform* childTransform = target.tryGet<Transform>(childCopy)) {
                childTransform->parent = copy;
            }
            if (Transform* copyTransform = target.tryGet<Transform>(copy)) {
                copyTransform->children.push_back(childCopy);
            }
        }
    }

    return copy;
}

}  // namespace

std::expected<Prefab, std::string> Prefab::FromScene(const scene::Scene& source,
                                                     const ecs::Entity root) {
    if (!source.registry.alive(root)) {
        return std::unexpected("Prefab: Wurzel-Entity ist nicht alive");
    }

    Prefab prefab;
    prefab.m_root = CloneSubtree(source.registry, root, prefab.m_registry, nullptr, false);
    if (prefab.m_root == ecs::kNullEntity) {
        return std::unexpected("Prefab: Teilbaum konnte nicht kopiert werden");
    }
    return prefab;
}

ecs::Entity Prefab::instantiate(scene::Scene& target, const ecs::Transform& placement) const {
    if (!isValid()) return ecs::kNullEntity;
    return CloneSubtree(m_registry, m_root, target.registry, &placement, true);
}

}  // namespace sgl::engine
