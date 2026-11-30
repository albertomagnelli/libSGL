#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · DebugDraw
//
// Zeichnet Kollisionsformen und Hilfsachsen in den aktuellen Batch:
//   * 2D über Batch2d/Render2d
//   * 3D über Batch3d/Render3d (dünne Boxen als Linien)
//
// Die Funktionen setzen voraus, dass ein Batch aktiv ist:
//
//   BeginBatch2d(&batch);
//   DrawDebugAabb(collider, RED);
//   EndBatch2d();
//
// 3D-Debuglinien laufen über DrawCube und werden daher von der normalen
// Szenenbeleuchtung beeinflusst.
// ─────────────────────────────────────────────────────────────────────────────

#include <array>
#include <cmath>
#include <span>

#include <glm/gtc/matrix_transform.hpp>

#include "Color.hpp"
#include "Physics2d.hpp"
#include "Physics3d.hpp"
#include "Render2d.hpp"
#include "Render3d.hpp"
#include "Types.hpp"

namespace sgl {

// ─── 2D ──────────────────────────────────────────────────────────────────────

inline void DrawDebugLine(const Segment2d& segment, const Color color, const f32 thickness = 1.0f) {
    DrawLine(segment.from, segment.to, color, thickness);
}

inline void DrawDebugAabb(const Aabb2d& box, const Color color, const f32 thickness = 1.0f) {
    const vec2 size = box.size();
    DrawRectangleLines(Rectangle{box.min.x, box.min.y, size.x, size.y}, color, thickness);
}

inline void DrawDebugCircle(const Circle2d& circle, const Color color, const f32 thickness = 1.0f) {
    DrawCircleLines(circle.center, circle.radius, color, thickness);
}

inline void DrawDebugRay(const Ray2d& ray, const f32 length, const Color color,
                         const f32 thickness = 1.0f) {
    const f32 directionLength = glm::length(ray.direction);
    if (directionLength <= 1e-8f || length <= 0.0f) {
        return;
    }
    DrawLine(ray.origin, ray.origin + (ray.direction / directionLength) * length, color, thickness);
}

inline void DrawDebugPath(const std::span<const vec2> points, const bool closed, const Color color,
                          const f32 thickness = 1.0f) {
    if (points.size() < 2) {
        return;
    }
    const std::size_t segmentCount = closed ? points.size() : points.size() - 1;
    for (std::size_t i = 0; i < segmentCount; ++i) {
        DrawLine(points[i], points[(i + 1) % points.size()], color, thickness);
    }
}

inline void DrawDebugAxes(const vec2 origin, const f32 length, const Color xColor = RED,
                          const Color yColor = GREEN, const f32 thickness = 1.0f) {
    DrawLine(origin, origin + vec2(length, 0.0f), xColor, thickness);
    DrawLine(origin, origin + vec2(0.0f, length), yColor, thickness);
}

// ─── 3D ──────────────────────────────────────────────────────────────────────

namespace detail {

inline void DrawDebugLine3d(const vec3 from, const vec3 to, const Color color,
                            const f32 thickness) {
    const vec3 delta = to - from;
    const f32 length = glm::length(delta);
    if (length <= 1e-6f || thickness <= 0.0f) {
        return;
    }

    const vec3 axisY = delta / length;
    const vec3 helper = std::abs(axisY.y) < 0.99f ? vec3(0.0f, 1.0f, 0.0f) : vec3(1.0f, 0.0f, 0.0f);
    const vec3 axisX = glm::normalize(glm::cross(helper, axisY));
    const vec3 axisZ = glm::cross(axisY, axisX);

    const mat4 rotation(axisX.x, axisX.y, axisX.z, 0.0f, axisY.x, axisY.y, axisY.z, 0.0f, axisZ.x,
                        axisZ.y, axisZ.z, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f);
    const mat4 transform = glm::translate(mat4(1.0f), (from + to) * 0.5f) * rotation *
                           glm::scale(mat4(1.0f), vec3(thickness, length, thickness));
    DrawCube(transform, color);
}

inline std::array<vec3, 3> OrthonormalBasis(const vec3 axis) {
    const vec3 y = glm::length(axis) > 1e-8f ? glm::normalize(axis) : vec3(0.0f, 1.0f, 0.0f);
    const vec3 helper = std::abs(y.y) < 0.99f ? vec3(0.0f, 1.0f, 0.0f) : vec3(1.0f, 0.0f, 0.0f);
    const vec3 x = glm::normalize(glm::cross(helper, y));
    const vec3 z = glm::cross(y, x);
    return {x, y, z};
}

} // namespace detail

inline void DrawDebugLine(const vec3 from, const vec3 to, const Color color,
                          const f32 thickness = 0.02f) {
    detail::DrawDebugLine3d(from, to, color, thickness);
}

inline void DrawDebugAabb(const Aabb3d& box, const Color color, const f32 thickness = 0.02f) {
    const std::array<vec3, 8> corners = {
        vec3(box.min.x, box.min.y, box.min.z), vec3(box.max.x, box.min.y, box.min.z),
        vec3(box.max.x, box.max.y, box.min.z), vec3(box.min.x, box.max.y, box.min.z),
        vec3(box.min.x, box.min.y, box.max.z), vec3(box.max.x, box.min.y, box.max.z),
        vec3(box.max.x, box.max.y, box.max.z), vec3(box.min.x, box.max.y, box.max.z),
    };
    constexpr std::array<std::array<u32, 2>, 12> edges = {
        std::array<u32, 2>{0, 1}, std::array<u32, 2>{1, 2}, std::array<u32, 2>{2, 3},
        std::array<u32, 2>{3, 0}, std::array<u32, 2>{4, 5}, std::array<u32, 2>{5, 6},
        std::array<u32, 2>{6, 7}, std::array<u32, 2>{7, 4}, std::array<u32, 2>{0, 4},
        std::array<u32, 2>{1, 5}, std::array<u32, 2>{2, 6}, std::array<u32, 2>{3, 7},
    };
    for (const std::array<u32, 2>& edge : edges) {
        detail::DrawDebugLine3d(corners[edge[0]], corners[edge[1]], color, thickness);
    }
}

inline void DrawDebugSphere(const Sphere3d& sphere, const Color color, const i32 segments = 16,
                            const f32 thickness = 0.02f) {
    if (sphere.radius <= 0.0f || segments < 3) {
        return;
    }
    for (i32 plane = 0; plane < 3; ++plane) {
        for (i32 i = 0; i < segments; ++i) {
            const f32 a0 = (2.0f * kPi * static_cast<f32>(i)) / static_cast<f32>(segments);
            const f32 a1 = (2.0f * kPi * static_cast<f32>(i + 1)) / static_cast<f32>(segments);

            const auto point = [&sphere, plane](const f32 angle) {
                const f32 c = std::cos(angle) * sphere.radius;
                const f32 s = std::sin(angle) * sphere.radius;
                if (plane == 0)
                    return sphere.center + vec3(c, s, 0.0f);
                if (plane == 1)
                    return sphere.center + vec3(c, 0.0f, s);
                return sphere.center + vec3(0.0f, c, s);
            };
            detail::DrawDebugLine3d(point(a0), point(a1), color, thickness);
        }
    }
}

inline void DrawDebugCapsule(const Capsule3d& capsule, const Color color, const i32 segments = 16,
                             const f32 thickness = 0.02f) {
    if (capsule.radius <= 0.0f || segments < 3) {
        return;
    }

    const vec3 axis = capsule.b - capsule.a;
    if (glm::dot(axis, axis) <= 1e-12f) {
        DrawDebugSphere(Sphere3d{capsule.a, capsule.radius}, color, segments, thickness);
        return;
    }

    const auto basis = detail::OrthonormalBasis(axis);
    const vec3 x = basis[0];
    const vec3 y = basis[1]; // Achse
    const vec3 z = basis[2];
    (void)y;

    const auto ringPoint = [&capsule, &x, &z, segments](const vec3 center, const i32 i) {
        const f32 angle = (2.0f * kPi * static_cast<f32>(i)) / static_cast<f32>(segments);
        return center + (x * std::cos(angle) + z * std::sin(angle)) * capsule.radius;
    };

    for (i32 i = 0; i < segments; ++i) {
        detail::DrawDebugLine3d(ringPoint(capsule.a, i), ringPoint(capsule.a, i + 1), color,
                                thickness);
        detail::DrawDebugLine3d(ringPoint(capsule.b, i), ringPoint(capsule.b, i + 1), color,
                                thickness);
    }

    for (const vec3 offset : {x, -x, z, -z}) {
        detail::DrawDebugLine3d(capsule.a + offset * capsule.radius,
                                capsule.b + offset * capsule.radius, color, thickness);
    }
}

inline void DrawDebugRay(const Ray3d& ray, const f32 length, const Color color,
                         const f32 thickness = 0.02f) {
    const f32 directionLength = glm::length(ray.direction);
    if (directionLength <= 1e-8f || length <= 0.0f) {
        return;
    }
    detail::DrawDebugLine3d(ray.origin, ray.origin + (ray.direction / directionLength) * length,
                            color, thickness);
}

inline void DrawDebugPath(const std::span<const vec3> points, const bool closed, const Color color,
                          const f32 thickness = 0.02f) {
    if (points.size() < 2) {
        return;
    }
    const std::size_t segmentCount = closed ? points.size() : points.size() - 1;
    for (std::size_t i = 0; i < segmentCount; ++i) {
        detail::DrawDebugLine3d(points[i], points[(i + 1) % points.size()], color, thickness);
    }
}

inline void DrawDebugFrustum(const mat4& viewProjection, const Color color,
                             const f32 thickness = 0.02f) {
    const mat4 inverse = glm::inverse(viewProjection);
    const auto unproject = [&inverse](const f32 x, const f32 y, const f32 z) {
        const vec4 point = inverse * vec4(x, y, z, 1.0f);
        return vec3(point) / point.w;
    };

    const std::array<vec2, 4> ndc = {vec2(-1.0f, -1.0f), vec2(1.0f, -1.0f), vec2(1.0f, 1.0f),
                                     vec2(-1.0f, 1.0f)};
    std::array<vec3, 4> nearCorners{};
    std::array<vec3, 4> farCorners{};
    for (std::size_t i = 0; i < ndc.size(); ++i) {
        nearCorners[i] = unproject(ndc[i].x, ndc[i].y, -1.0f);
        farCorners[i] = unproject(ndc[i].x, ndc[i].y, 1.0f);
    }

    for (std::size_t i = 0; i < 4; ++i) {
        detail::DrawDebugLine3d(nearCorners[i], nearCorners[(i + 1) % 4], color, thickness);
        detail::DrawDebugLine3d(farCorners[i], farCorners[(i + 1) % 4], color, thickness);
        detail::DrawDebugLine3d(nearCorners[i], farCorners[i], color, thickness);
    }
}

inline void DrawDebugAxes(const vec3 origin, const f32 length, const Color xColor = RED,
                          const Color yColor = GREEN, const Color zColor = BLUE,
                          const f32 thickness = 0.02f) {
    detail::DrawDebugLine3d(origin, origin + vec3(length, 0.0f, 0.0f), xColor, thickness);
    detail::DrawDebugLine3d(origin, origin + vec3(0.0f, length, 0.0f), yColor, thickness);
    detail::DrawDebugLine3d(origin, origin + vec3(0.0f, 0.0f, length), zColor, thickness);
}

} // namespace sgl
