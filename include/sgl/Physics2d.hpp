#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · Physics2d
//
// Leichtgewichtige 2D-Kollisions- und Bewegungsbasis. Bewusst keine
// Rigid-Body-Engine: AABBs, Kreise, Raycasts, Swept-AABB und Move-and-Slide
// reichen für Plattformer, Top-down-Spiele und Prototypen.
//
// Koordinaten wie in Render2d: x nach rechts, y nach unten. Schwerkraft zeigt
// daher standardmäßig nach +Y.
// ─────────────────────────────────────────────────────────────────────────────

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <span>

#include "Types.hpp"

namespace sgl {

struct Aabb2d {
    vec2 min{0.0f};
    vec2 max{0.0f};

    [[nodiscard]] bool isValid() const noexcept { return (min.x <= max.x) && (min.y <= max.y); }

    [[nodiscard]] vec2 center() const noexcept { return (min + max) * 0.5f; }
    [[nodiscard]] vec2 extents() const noexcept { return (max - min) * 0.5f; }
    [[nodiscard]] vec2 size() const noexcept { return max - min; }

    [[nodiscard]] static Aabb2d FromCenter(const vec2 center, const vec2 halfExtents) noexcept {
        return {center - halfExtents, center + halfExtents};
    }

    void translate(const vec2 offset) noexcept {
        min += offset;
        max += offset;
    }

    [[nodiscard]] Aabb2d moved(const vec2 offset) const noexcept {
        return {min + offset, max + offset};
    }

    [[nodiscard]] Aabb2d expanded(const f32 amount) const noexcept {
        return {min - vec2(amount), max + vec2(amount)};
    }

    [[nodiscard]] Aabb2d expanded(const vec2 amount) const noexcept {
        return {min - amount, max + amount};
    }
};

struct Circle2d {
    vec2 center{0.0f};
    f32 radius{0.0f};
};

struct Segment2d {
    vec2 from{0.0f};
    vec2 to{0.0f};
};

struct Ray2d {
    vec2 origin{0.0f};
    vec2 direction{0.0f, 1.0f}; // wird intern normalisiert
};

struct RayHit2d {
    f32 distance{0.0f};
    vec2 point{0.0f};
    vec2 normal{0.0f};
};

struct Motion2d {
    vec2 velocity{0.0f};
    f32 restitution{0.0f}; // 0 = kein Abprall, 1 = voll elastisch
    f32 friction{0.0f};    // 0 = keine Reibung, 1 = tangential komplett stoppen
    f32 gravityScale{1.0f};
};

struct MoveResult2d {
    u32 collisions{0};
    bool grounded{false};
};

// ─── Abfragen ────────────────────────────────────────────────────────────────

[[nodiscard]] inline bool Contains(const Aabb2d& box, const vec2 point) noexcept {
    return point.x >= box.min.x && point.x <= box.max.x && point.y >= box.min.y &&
           point.y <= box.max.y;
}

[[nodiscard]] inline bool Contains(const Circle2d& circle, const vec2 point) noexcept {
    const vec2 delta = point - circle.center;
    return glm::dot(delta, delta) <= circle.radius * circle.radius;
}

[[nodiscard]] inline bool Overlaps(const Aabb2d& a, const Aabb2d& b) noexcept {
    return a.min.x < b.max.x && a.max.x > b.min.x && a.min.y < b.max.y && a.max.y > b.min.y;
}

[[nodiscard]] inline bool Overlaps(const Circle2d& a, const Circle2d& b) noexcept {
    const vec2 delta = a.center - b.center;
    const f32 radius = a.radius + b.radius;
    return glm::dot(delta, delta) <= radius * radius;
}

[[nodiscard]] inline bool Overlaps(const Aabb2d& box, const Circle2d& circle) noexcept {
    const vec2 closest = glm::clamp(circle.center, box.min, box.max);
    const vec2 delta = circle.center - closest;
    return glm::dot(delta, delta) <= circle.radius * circle.radius;
}

[[nodiscard]] inline bool Overlaps(const Circle2d& circle, const Aabb2d& box) noexcept {
    return Overlaps(box, circle);
}

// ─── Raycasts ────────────────────────────────────────────────────────────────

[[nodiscard]] inline std::optional<RayHit2d>
Raycast(const Ray2d& ray, const Aabb2d& box,
        const f32 maxDistance = std::numeric_limits<f32>::infinity()) noexcept {
    const f32 directionLength = glm::length(ray.direction);
    if (directionLength <= 1e-8f || !box.isValid()) {
        return std::nullopt;
    }
    const vec2 direction = ray.direction / directionLength;

    f32 entry = 0.0f;
    f32 exit = maxDistance;
    vec2 normal{0.0f};

    for (i32 axis = 0; axis < 2; ++axis) {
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
            normal = vec2(0.0f);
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

    return RayHit2d{entry, ray.origin + direction * entry, normal};
}

[[nodiscard]] inline std::optional<RayHit2d>
Raycast(const Ray2d& ray, const Circle2d& circle,
        const f32 maxDistance = std::numeric_limits<f32>::infinity()) noexcept {
    const f32 directionLength = glm::length(ray.direction);
    if (directionLength <= 1e-8f || circle.radius <= 0.0f) {
        return std::nullopt;
    }
    const vec2 direction = ray.direction / directionLength;
    const vec2 offset = ray.origin - circle.center;

    const f32 b = glm::dot(offset, direction);
    const f32 c = glm::dot(offset, offset) - circle.radius * circle.radius;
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

    const vec2 point = ray.origin + direction * distance;
    const vec2 normal = glm::length(point - circle.center) > 1e-6f
                            ? glm::normalize(point - circle.center)
                            : -direction;
    return RayHit2d{distance, point, normal};
}

// ─── Swept AABB / Bewegung ───────────────────────────────────────────────────

// Bewegtes AABB gegen ein statisches AABB. time ist im Bereich 0..1 relativ zu
// delta; normal zeigt vom Hindernis zum bewegten Körper.
[[nodiscard]] inline bool SweptAabb(const Aabb2d& moving, const vec2 delta, const Aabb2d& other,
                                    f32& time, vec2& normal) noexcept {
    const f32 deltaLength = glm::length(delta);
    if (deltaLength <= 1e-8f || !moving.isValid() || !other.isValid()) {
        return false;
    }

    const vec2 half = moving.extents();
    const vec2 minimum = other.min - half;
    const vec2 maximum = other.max + half;
    const vec2 origin = moving.center();

    f32 entry = -std::numeric_limits<f32>::infinity();
    f32 exit = std::numeric_limits<f32>::infinity();
    vec2 hitNormal{0.0f};

    for (i32 axis = 0; axis < 2; ++axis) {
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
            hitNormal = vec2(0.0f);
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

inline void ApplyGravity(Motion2d& motion, const vec2 gravity, const f32 deltaSeconds,
                         const f32 scale = 1.0f) noexcept {
    motion.velocity += gravity * (scale * motion.gravityScale * std::max(deltaSeconds, 0.0f));
}

// Bewegt das AABB, gleitet an Hindernissen entlang und aktualisiert die
// Geschwindigkeit (Restitution/Reibung). Maximal vier Iterationen verhindern
// Endlosschleifen in engen Ecken.
inline MoveResult2d MoveAndSlide(Aabb2d& box, Motion2d& motion, const f32 deltaSeconds,
                                 const std::span<const Aabb2d> staticColliders,
                                 const f32 skin = 1e-4f) noexcept {
    MoveResult2d result;
    vec2 remaining = motion.velocity * std::max(deltaSeconds, 0.0f);

    for (u32 iteration = 0; iteration < 4; ++iteration) {
        if (glm::dot(remaining, remaining) <= 1e-12f) {
            break;
        }

        f32 earliest = 1.0f;
        vec2 hitNormal{0.0f};
        bool hitAny = false;

        for (const Aabb2d& collider : staticColliders) {
            f32 time = 0.0f;
            vec2 normal{0.0f};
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

            const vec2 tangent = motion.velocity - hitNormal * glm::dot(motion.velocity, hitNormal);
            motion.velocity -= tangent * std::clamp(motion.friction, 0.0f, 1.0f);
        }

        if (hitNormal.y < -0.5f) {
            result.grounded = true;
        }
        ++result.collisions;
    }

    return result;
}

} // namespace sgl
