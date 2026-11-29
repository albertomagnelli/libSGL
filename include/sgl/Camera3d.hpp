#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · Camera3d
//
// 3D-Kamera, achsenparallele Bounding-Box und Frustum für Culling und
// Shadow-Mapping. Alles header-only und ohne OpenGL-Bindung.
//
//   Camera3d camera;
//   camera.position = {0, 2, 5};
//   camera.target   = {0, 0, 0};
//   const mat4 view = camera.viewMatrix();
//   const mat4 proj = camera.projectionMatrix(16.0f / 9.0f);
//
//   const Frustum frustum = Frustum::FromViewProjection(proj * view);
//   if (frustum.intersects(bounds)) { /* sichtbar */ }
// ─────────────────────────────────────────────────────────────────────────────

#include <array>
#include <cmath>
#include <span>

#include <glm/gtc/matrix_transform.hpp>

#include "Types.hpp"

namespace sgl {

// ─── Achsenparallele Bounding-Box ───────────────────────────────────────────

struct Aabb {
    vec3 min{0.0f};
    vec3 max{0.0f};

    [[nodiscard]] bool isValid() const noexcept {
        return (min.x <= max.x) && (min.y <= max.y) && (min.z <= max.z);
    }

    [[nodiscard]] vec3 center() const noexcept { return (min + max) * 0.5f; }
    [[nodiscard]] vec3 extents() const noexcept { return (max - min) * 0.5f; }
    [[nodiscard]] vec3 size() const noexcept { return max - min; }

    [[nodiscard]] std::array<vec3, 8> corners() const noexcept {
        return {
            vec3(min.x, min.y, min.z), vec3(max.x, min.y, min.z),
            vec3(max.x, max.y, min.z), vec3(min.x, max.y, min.z),
            vec3(min.x, min.y, max.z), vec3(max.x, min.y, max.z),
            vec3(max.x, max.y, max.z), vec3(min.x, max.y, max.z),
        };
    }

    [[nodiscard]] static Aabb FromPoints(std::span<const vec3> points) noexcept {
        if (points.empty()) return {};

        Aabb result{points.front(), points.front()};
        for (const vec3& point : points) {
            result.min = glm::min(result.min, point);
            result.max = glm::max(result.max, point);
        }
        return result;
    }

    [[nodiscard]] static Aabb Merge(const Aabb& a, const Aabb& b) noexcept {
        return {glm::min(a.min, b.min), glm::max(a.max, b.max)};
    }

    // Welt-AABB einer lokalen Box unter einer Model-Matrix.
    [[nodiscard]] static Aabb Transform(const Aabb& local, const mat4& transform) noexcept {
        const std::array<vec3, 8> corners = local.corners();

        Aabb result{};
        result.min = vec3(transform * vec4(corners[0], 1.0f));
        result.max = result.min;

        for (const vec3& corner : corners) {
            const vec3 world(transform * vec4(corner, 1.0f));
            result.min = glm::min(result.min, world);
            result.max = glm::max(result.max, world);
        }
        return result;
    }
};

// ─── Frustum ────────────────────────────────────────────────────────────────

struct Frustum {
    // xyz = normierte Normale, w = Abstand
    std::array<vec4, 6> planes{};

    [[nodiscard]] static Frustum FromViewProjection(const mat4& viewProjection) noexcept {
        const vec4 row0(viewProjection[0][0], viewProjection[1][0], viewProjection[2][0],
                        viewProjection[3][0]);
        const vec4 row1(viewProjection[0][1], viewProjection[1][1], viewProjection[2][1],
                        viewProjection[3][1]);
        const vec4 row2(viewProjection[0][2], viewProjection[1][2], viewProjection[2][2],
                        viewProjection[3][2]);
        const vec4 row3(viewProjection[0][3], viewProjection[1][3], viewProjection[2][3],
                        viewProjection[3][3]);

        Frustum result;
        result.planes[0] = row3 + row0;  // links
        result.planes[1] = row3 - row0;  // rechts
        result.planes[2] = row3 + row1;  // unten
        result.planes[3] = row3 - row1;  // oben
        result.planes[4] = row3 + row2;  // nahe
        result.planes[5] = row3 - row2;  // fern

        for (vec4& plane : result.planes) {
            const f32 length = glm::length(vec3(plane));
            if (length > 1e-6f) plane /= length;
        }
        return result;
    }

    [[nodiscard]] bool intersects(const Aabb& bounds) const noexcept {
        if (!bounds.isValid()) return false;

        const vec3 center = bounds.center();
        const vec3 extents = bounds.extents();

        for (const vec4& plane : planes) {
            const vec3 normal(plane);
            const f32 radius = glm::dot(glm::abs(normal), extents);
            const f32 distance = glm::dot(normal, center) + plane.w;
            if (distance + radius < 0.0f) return false;
        }
        return true;
    }
};

// ─── Kamera ─────────────────────────────────────────────────────────────────

struct Camera3d {
    vec3 position{0.0f, 0.0f, 5.0f};
    vec3 target{0.0f, 0.0f, 0.0f};
    vec3 up{0.0f, 1.0f, 0.0f};
    f32  fovYDegrees{60.0f};
    f32  nearPlane{0.1f};
    f32  farPlane{1000.0f};
    f32  aspect{0.0f};  // 0 = aus dem Viewport

    [[nodiscard]] mat4 viewMatrix() const {
        return glm::lookAt(position, target, up);
    }

    // aspectOverride wird nur verwendet, wenn aspect <= 0 ist.
    [[nodiscard]] mat4 projectionMatrix(const f32 aspectOverride) const {
        const f32 usedAspect = aspect > 0.0f ? aspect : aspectOverride;
        return glm::perspective(glm::radians(fovYDegrees),
                                usedAspect > 0.0f ? usedAspect : 1.0f,
                                nearPlane, farPlane);
    }
};

[[nodiscard]] inline mat4 MakeViewMatrix(const Camera3d& camera) {
    return camera.viewMatrix();
}

[[nodiscard]] inline mat4 MakeProjectionMatrix(const Camera3d& camera, const f32 aspect) {
    return camera.projectionMatrix(aspect);
}

}  // namespace sgl
