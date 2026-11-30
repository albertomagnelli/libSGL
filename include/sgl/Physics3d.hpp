#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · Physics3d
//
// Leichtgewichtige 3D-Kollisions- und Bewegungsbasis: AABB, Sphere, Capsule,
// Raycasts, Swept-AABB und Move-and-Slide. Kein vollständiger Rigid-Body-
// Solver, aber eine solide Grundlage für Charaktere, Trigger und Prototypen.
//
// Koordinaten wie in Render3d: x nach rechts, y nach oben, z nach hinten.
// Schwerkraft zeigt daher üblicherweise nach -Y.
// ─────────────────────────────────────────────────────────────────────────────

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <span>

#include "Types.hpp"

namespace sgl {

struct Aabb3d {
    vec3 min{0.0f};
    vec3 max{0.0f};

    [[nodiscard]] bool isValid() const noexcept {
        return (min.x <= max.x) && (min.y <= max.y) && (min.z <= max.z);
    }

    [[nodiscard]] vec3 center() const noexcept { return (min + max) * 0.5f; }
    [[nodiscard]] vec3 extents() const noexcept { return (max - min) * 0.5f; }
    [[nodiscard]] vec3 size() const noexcept { return max - min; }

    [[nodiscard]] static Aabb3d FromCenter(const vec3 center, const vec3 halfExtents) noexcept {
        return {center - halfExtents, center + halfExtents};
    }

    void translate(const vec3 offset) noexcept {
        min += offset;
        max += offset;
    }

    [[nodiscard]] Aabb3d moved(const vec3 offset) const noexcept {
        return {min + offset, max + offset};
    }

    [[nodiscard]] Aabb3d expanded(const f32 amount) const noexcept {
        return {min - vec3(amount), max + vec3(amount)};
    }

    [[nodiscard]] Aabb3d expanded(const vec3 amount) const noexcept {
        return {min - amount, max + amount};
    }
};

struct Sphere3d {
    vec3 center{0.0f};
    f32 radius{0.0f};
};

struct Capsule3d {
    vec3 a{0.0f};
    vec3 b{0.0f};
    f32 radius{0.0f};
};

struct Ray3d {
    vec3 origin{0.0f};
    vec3 direction{0.0f, 0.0f, -1.0f}; // wird intern normalisiert
};

struct RayHit3d {
    f32 distance{0.0f};
    vec3 point{0.0f};
    vec3 normal{0.0f};
};

struct Plane3d {
    vec3 normal{0.0f, 1.0f, 0.0f};
    f32 distance{0.0f}; // Ebenengleichung: dot(normal, p) = distance
};

struct Motion3d {
    vec3 velocity{0.0f};
    f32 restitution{0.0f};
    f32 friction{0.0f};
    f32 gravityScale{1.0f};
};

struct MoveResult3d {
    u32 collisions{0};
    bool grounded{false};
};

// ─── Hilfsfunktionen ─────────────────────────────────────────────────────────

[[nodiscard]] inline vec3 ClosestPointOnSegment(const vec3 point, const vec3 a,
                                                const vec3 b) noexcept {
    const vec3 segment = b - a;
    const f32 lengthSquared = glm::dot(segment, segment);
    if (lengthSquared <= 1e-12f) {
        return a;
    }
    const f32 t = std::clamp(glm::dot(point - a, segment) / lengthSquared, 0.0f, 1.0f);
    return a + segment * t;
}

[[nodiscard]] inline vec3 ClosestPointOnAabb(const vec3 point, const Aabb3d& box) noexcept {
    return glm::clamp(point, box.min, box.max);
}

[[nodiscard]] inline f32 SegmentSegmentDistanceSquared(const vec3 p1, const vec3 q1, const vec3 p2,
                                                       const vec3 q2) noexcept {
    constexpr f32 epsilon = 1e-8f;
    const vec3 d1 = q1 - p1;
    const vec3 d2 = q2 - p2;
    const vec3 r = p1 - p2;

    const f32 a = glm::dot(d1, d1);
    const f32 e = glm::dot(d2, d2);
    const f32 f = glm::dot(d2, r);

    f32 s = 0.0f;
    f32 t = 0.0f;

    if (a <= epsilon && e <= epsilon) {
        return glm::dot(r, r);
    }

    if (a <= epsilon) {
        s = 0.0f;
        t = std::clamp(f / e, 0.0f, 1.0f);
    } else {
        const f32 c = glm::dot(d1, r);
        if (e <= epsilon) {
            t = 0.0f;
            s = std::clamp(-c / a, 0.0f, 1.0f);
        } else {
            const f32 b = glm::dot(d1, d2);
            const f32 denominator = a * e - b * b;
            s = denominator > epsilon ? std::clamp((b * f - c * e) / denominator, 0.0f, 1.0f)
                                      : 0.0f;
            t = (b * s + f) / e;
            if (t < 0.0f) {
                t = 0.0f;
                s = std::clamp(-c / a, 0.0f, 1.0f);
            } else if (t > 1.0f) {
                t = 1.0f;
                s = std::clamp((b - c) / a, 0.0f, 1.0f);
            }
        }
    }

    const vec3 c1 = p1 + d1 * s;
    const vec3 c2 = p2 + d2 * t;
    return glm::dot(c1 - c2, c1 - c2);
}

// ─── Abfragen ────────────────────────────────────────────────────────────────

[[nodiscard]] inline bool Contains(const Aabb3d& box, const vec3 point) noexcept {
    return point.x >= box.min.x && point.x <= box.max.x && point.y >= box.min.y &&
           point.y <= box.max.y && point.z >= box.min.z && point.z <= box.max.z;
}

[[nodiscard]] inline bool Contains(const Sphere3d& sphere, const vec3 point) noexcept {
    const vec3 delta = point - sphere.center;
    return glm::dot(delta, delta) <= sphere.radius * sphere.radius;
}

[[nodiscard]] inline bool Contains(const Capsule3d& capsule, const vec3 point) noexcept {
    const vec3 closest = ClosestPointOnSegment(point, capsule.a, capsule.b);
    const vec3 delta = point - closest;
    return glm::dot(delta, delta) <= capsule.radius * capsule.radius;
}

[[nodiscard]] inline bool Overlaps(const Aabb3d& a, const Aabb3d& b) noexcept {
    return a.min.x < b.max.x && a.max.x > b.min.x && a.min.y < b.max.y && a.max.y > b.min.y &&
           a.min.z < b.max.z && a.max.z > b.min.z;
}

[[nodiscard]] inline bool Overlaps(const Sphere3d& a, const Sphere3d& b) noexcept {
    const vec3 delta = a.center - b.center;
    const f32 radius = a.radius + b.radius;
    return glm::dot(delta, delta) <= radius * radius;
}

[[nodiscard]] inline bool Overlaps(const Aabb3d& box, const Sphere3d& sphere) noexcept {
    const vec3 closest = ClosestPointOnAabb(sphere.center, box);
    const vec3 delta = sphere.center - closest;
    return glm::dot(delta, delta) <= sphere.radius * sphere.radius;
}

[[nodiscard]] inline bool Overlaps(const Sphere3d& sphere, const Aabb3d& box) noexcept {
    return Overlaps(box, sphere);
}

[[nodiscard]] inline bool Overlaps(const Capsule3d& capsule, const Sphere3d& sphere) noexcept {
    const vec3 closest = ClosestPointOnSegment(sphere.center, capsule.a, capsule.b);
    const vec3 delta = sphere.center - closest;
    const f32 radius = capsule.radius + sphere.radius;
    return glm::dot(delta, delta) <= radius * radius;
}

[[nodiscard]] inline bool Overlaps(const Sphere3d& sphere, const Capsule3d& capsule) noexcept {
    return Overlaps(capsule, sphere);
}

[[nodiscard]] inline bool Overlaps(const Capsule3d& a, const Capsule3d& b) noexcept {
    const f32 radius = a.radius + b.radius;
    return SegmentSegmentDistanceSquared(a.a, a.b, b.a, b.b) <= radius * radius;
}

// ─── Raycasts ────────────────────────────────────────────────────────────────

[[nodiscard]] inline std::optional<RayHit3d>
Raycast(const Ray3d& ray, const Aabb3d& box,
        const f32 maxDistance = std::numeric_limits<f32>::infinity()) noexcept {
    const f32 directionLength = glm::length(ray.direction);
    if (directionLength <= 1e-8f || !box.isValid()) {
        return std::nullopt;
    }
    const vec3 direction = ray.direction / directionLength;

    f32 entry = 0.0f;
    f32 exit = maxDistance;
    vec3 normal{0.0f};

    for (i32 axis = 0; axis < 3; ++axis) {
        if (std::abs(direction[axis]) <= 1e-8f) {
            if (ray.origin[axis] < box.min[axis] || ray.origin[axis] > box.max[axis]) {
                return std::nullopt;
            }
            continue;
        }

        const f32 inverse = 1.0f / direction[axis];
        f32 near = (box.min[axis] - ray.origin[axis]) * inverse;
        f32 far = (box.max[axis] - ray.origin[axis]) * inverse;
        f32 sign = -1.0f;
        if (near > far) {
            std::swap(near, far);
            sign = 1.0f;
        }

        if (near > entry) {
            entry = near;
            normal = vec3(0.0f);
            normal[axis] = sign;
        }
        exit = std::min(exit, far);

        if (entry > exit) {
            return std::nullopt;
        }
    }

    if (entry < 0.0f || entry > maxDistance) {
        return std::nullopt;
    }

    return RayHit3d{entry, ray.origin + direction * entry, normal};
}

[[nodiscard]] inline std::optional<RayHit3d>
Raycast(const Ray3d& ray, const Sphere3d& sphere,
        const f32 maxDistance = std::numeric_limits<f32>::infinity()) noexcept {
    const f32 directionLength = glm::length(ray.direction);
    if (directionLength <= 1e-8f || sphere.radius <= 0.0f) {
        return std::nullopt;
    }
    const vec3 direction = ray.direction / directionLength;
    const vec3 offset = ray.origin - sphere.center;

    const f32 b = glm::dot(offset, direction);
    const f32 c = glm::dot(offset, offset) - sphere.radius * sphere.radius;
    const f32 discriminant = b * b - c;
    if (discriminant < 0.0f) {
        return std::nullopt;
    }

    const f32 root = std::sqrt(discriminant);
    f32 distance = -b - root;
    if (distance < 0.0f) {
        distance = -b + root;
    }
    if (distance < 0.0f || distance > maxDistance) {
        return std::nullopt;
    }

    const vec3 point = ray.origin + direction * distance;
    const vec3 normal = glm::length(point - sphere.center) > 1e-6f
                            ? glm::normalize(point - sphere.center)
                            : -direction;
    return RayHit3d{distance, point, normal};
}

[[nodiscard]] inline std::optional<RayHit3d>
Raycast(const Ray3d& ray, const Plane3d& plane,
        const f32 maxDistance = std::numeric_limits<f32>::infinity()) noexcept {
    const f32 directionLength = glm::length(ray.direction);
    const f32 normalLength = glm::length(plane.normal);
    if (directionLength <= 1e-8f || normalLength <= 1e-8f) {
        return std::nullopt;
    }

    const vec3 direction = ray.direction / directionLength;
    const vec3 normal = plane.normal / normalLength;
    const f32 denominator = glm::dot(normal, direction);
    if (std::abs(denominator) <= 1e-8f) {
        return std::nullopt;
    }

    const f32 distance = (plane.distance - glm::dot(normal, ray.origin)) / denominator;
    if (distance < 0.0f || distance > maxDistance) {
        return std::nullopt;
    }

    return RayHit3d{distance, ray.origin + direction * distance,
                    denominator < 0.0f ? normal : -normal};
}

[[nodiscard]] inline std::optional<RayHit3d>
Raycast(const Ray3d& ray, const Capsule3d& capsule,
        const f32 maxDistance = std::numeric_limits<f32>::infinity()) noexcept {
    const f32 directionLength = glm::length(ray.direction);
    if (directionLength <= 1e-8f || capsule.radius <= 0.0f) {
        return std::nullopt;
    }

    const vec3 direction = ray.direction / directionLength;
    const vec3 axis = capsule.b - capsule.a;
    const f32 axisLengthSquared = glm::dot(axis, axis);
    if (axisLengthSquared <= 1e-12f) {
        return Raycast(ray, Sphere3d{capsule.a, capsule.radius}, maxDistance);
    }

    const f32 axisLength = std::sqrt(axisLengthSquared);
    const vec3 axisDirection = axis / axisLength;

    const vec3 offset = ray.origin - capsule.a;
    const vec3 originPerpendicular = offset - axisDirection * glm::dot(offset, axisDirection);
    const vec3 directionPerpendicular =
        direction - axisDirection * glm::dot(direction, axisDirection);

    f32 bestDistance = std::numeric_limits<f32>::infinity();
    vec3 bestNormal{0.0f};
    bool found = false;

    // Mantel des Zylinders
    const f32 a = glm::dot(directionPerpendicular, directionPerpendicular);
    const f32 b = 2.0f * glm::dot(originPerpendicular, directionPerpendicular);
    const f32 c =
        glm::dot(originPerpendicular, originPerpendicular) - capsule.radius * capsule.radius;

    if (a > 1e-10f) {
        const f32 discriminant = b * b - 4.0f * a * c;
        if (discriminant >= 0.0f) {
            const f32 root = std::sqrt(discriminant);
            f32 distance = (-b - root) / (2.0f * a);
            if (distance < 0.0f) {
                distance = (-b + root) / (2.0f * a);
            }
            if (distance >= 0.0f && distance <= maxDistance) {
                const vec3 hit = ray.origin + direction * distance;
                const f32 along = glm::dot(hit - capsule.a, axisDirection);
                if (along >= 0.0f && along <= axisLength) {
                    bestDistance = distance;
                    const vec3 axisPoint = capsule.a + axisDirection * along;
                    bestNormal = glm::length(hit - axisPoint) > 1e-6f
                                     ? glm::normalize(hit - axisPoint)
                                     : -direction;
                    found = true;
                }
            }
        }
    }

    // Kugelkappen
    const auto startHit =
        Raycast(Ray3d{ray.origin, direction}, Sphere3d{capsule.a, capsule.radius}, maxDistance);
    if (startHit.has_value() && startHit->distance < bestDistance) {
        bestDistance = startHit->distance;
        bestNormal = startHit->normal;
        found = true;
    }

    const auto endHit =
        Raycast(Ray3d{ray.origin, direction}, Sphere3d{capsule.b, capsule.radius}, maxDistance);
    if (endHit.has_value() && endHit->distance < bestDistance) {
        bestDistance = endHit->distance;
        bestNormal = endHit->normal;
        found = true;
    }

    if (!found) {
        return std::nullopt;
    }
    return RayHit3d{bestDistance, ray.origin + direction * bestDistance, bestNormal};
}

// ─── Swept AABB / Bewegung ───────────────────────────────────────────────────

[[nodiscard]] inline bool SweptAabb(const Aabb3d& moving, const vec3 delta, const Aabb3d& other,
                                    f32& time, vec3& normal) noexcept {
    const f32 deltaLength = glm::length(delta);
    if (deltaLength <= 1e-8f || !moving.isValid() || !other.isValid()) {
        return false;
    }

    const vec3 half = moving.extents();
    const vec3 minimum = other.min - half;
    const vec3 maximum = other.max + half;
    const vec3 origin = moving.center();

    f32 entry = -std::numeric_limits<f32>::infinity();
    f32 exit = std::numeric_limits<f32>::infinity();
    vec3 hitNormal{0.0f};

    for (i32 axis = 0; axis < 3; ++axis) {
        if (std::abs(delta[axis]) <= 1e-8f) {
            if (origin[axis] < minimum[axis] || origin[axis] > maximum[axis]) {
                return false;
            }
            continue;
        }

        const f32 inverse = 1.0f / delta[axis];
        f32 near = (minimum[axis] - origin[axis]) * inverse;
        f32 far = (maximum[axis] - origin[axis]) * inverse;
        f32 sign = -1.0f;
        if (near > far) {
            std::swap(near, far);
            sign = 1.0f;
        }

        if (near > entry) {
            entry = near;
            hitNormal = vec3(0.0f);
            hitNormal[axis] = sign;
        }
        exit = std::min(exit, far);
        if (entry > exit) {
            return false;
        }
    }

    if (exit < 0.0f || entry < 0.0f || entry > 1.0f) {
        return false;
    }

    time = std::clamp(entry, 0.0f, 1.0f);
    normal = hitNormal;
    return true;
}

inline void ApplyGravity(Motion3d& motion, const vec3 gravity, const f32 deltaSeconds,
                         const f32 scale = 1.0f) noexcept {
    motion.velocity += gravity * (scale * motion.gravityScale * std::max(deltaSeconds, 0.0f));
}

inline MoveResult3d MoveAndSlide(Aabb3d& box, Motion3d& motion, const f32 deltaSeconds,
                                 const std::span<const Aabb3d> staticColliders,
                                 const f32 skin = 1e-4f) noexcept {
    MoveResult3d result;
    vec3 remaining = motion.velocity * std::max(deltaSeconds, 0.0f);

    for (u32 iteration = 0; iteration < 4; ++iteration) {
        if (glm::dot(remaining, remaining) <= 1e-12f) {
            break;
        }

        f32 earliest = 1.0f;
        vec3 hitNormal{0.0f};
        bool hitAny = false;

        for (const Aabb3d& collider : staticColliders) {
            f32 time = 0.0f;
            vec3 normal{0.0f};
            if (SweptAabb(box, remaining, collider, time, normal) && time < earliest) {
                earliest = time;
                hitNormal = normal;
                hitAny = true;
            }
        }

        if (!hitAny) {
            box.translate(remaining);
            break;
        }

        const f32 remainingLength = glm::length(remaining);
        const f32 safeTime = std::max(earliest - skin / std::max(remainingLength, 1e-6f), 0.0f);
        box.translate(remaining * safeTime);
        remaining *= (1.0f - earliest);

        const f32 remainingNormal = glm::dot(remaining, hitNormal);
        if (remainingNormal < 0.0f) {
            remaining -= hitNormal * remainingNormal;
        }

        const f32 velocityNormal = glm::dot(motion.velocity, hitNormal);
        if (velocityNormal < 0.0f) {
            const f32 restitution = std::clamp(motion.restitution, 0.0f, 1.0f);
            motion.velocity -= hitNormal * ((1.0f + restitution) * velocityNormal);

            const vec3 tangent = motion.velocity - hitNormal * glm::dot(motion.velocity, hitNormal);
            motion.velocity -= tangent * std::clamp(motion.friction, 0.0f, 1.0f);
        }

        if (hitNormal.y > 0.5f) {
            result.grounded = true;
        }
        ++result.collisions;
    }

    return result;
}

} // namespace sgl
