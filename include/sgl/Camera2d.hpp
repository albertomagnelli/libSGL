#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · Camera2d
//
// 2D-Kamera für Render2d: Position, Rotation und Zoom in Weltkoordinaten.
// viewMatrix liefert die uTransform-Matrix für BeginRender2d/Render2d::begin;
// screenToWorld/worldToScreen konvertieren zwischen Bildpunkt und Welt.
//
//   Camera2d camera;
//   camera.position = vec2(400.0f, 300.0f);
//   camera.zoom     = 2.0f;
//   BeginRender2d(&batch, camera.viewMatrix(vec2(800.0f, 600.0f)));
//
//   const vec2 world = camera.screenToWorld(mousePosition, viewportSize);
//
// Camera2dController ergänzt Follow-Verhalten, Kameraschütteln und sanftes
// Nachziehen. Sie ist ein reiner Helfer ohne OpenGL-Bindung.
// ─────────────────────────────────────────────────────────────────────────────

#include <cmath>

#include "Types.hpp"

namespace sgl {

struct Camera2d {
    vec2 position{0.0f, 0.0f}; // Weltposition im Zentrum des Viewports
    f32 rotationDegrees{0.0f}; // Konvention wie Rotation2d (y zeigt nach unten)
    f32 zoom{1.0f};            // > 1 vergrößert, < 1 verkleinert

    [[nodiscard]] static vec2 ScreenCenter(const vec2 viewportSize) noexcept {
        return viewportSize * 0.5f;
    }

    // Weltkoordinaten -> Bildpixelkoordinaten. viewportSize = Renderauflösung.
    [[nodiscard]] mat3 viewMatrix(const vec2 viewportSize) const noexcept {
        const vec2 center = ScreenCenter(viewportSize);
        const f32 radians = rotationDegrees * (kPi / 180.0f);
        const f32 cosine = std::cos(radians);
        const f32 sine = std::sin(radians);
        const f32 scale = zoom > 1e-6f ? zoom : 1.0f;

        const f32 ax = scale * cosine;
        const f32 ay = -scale * sine;
        const f32 bx = scale * sine;
        const f32 by = scale * cosine;

        const vec2 rotated( // S * R * position
            (ax * position.x) + (bx * position.y), (ay * position.x) + (by * position.y));

        // Spaltenmajor wie Translation2d/Rotation2d.
        return mat3(ax, ay, 0.0f, bx, by, 0.0f, center.x - rotated.x, center.y - rotated.y, 1.0f);
    }

    [[nodiscard]] mat3 viewMatrix(const ivec2 viewportSize) const noexcept {
        return viewMatrix(vec2(static_cast<f32>(viewportSize.x), static_cast<f32>(viewportSize.y)));
    }

    [[nodiscard]] vec2 worldToScreen(const vec2 world, const vec2 viewportSize) const noexcept {
        const vec2 center = ScreenCenter(viewportSize);
        const f32 radians = rotationDegrees * (kPi / 180.0f);
        const f32 cosine = std::cos(radians);
        const f32 sine = std::sin(radians);
        const f32 scale = zoom > 1e-6f ? zoom : 1.0f;

        const vec2 delta = world - position;
        return center + scale * vec2((cosine * delta.x) + (sine * delta.y),
                                     (-sine * delta.x) + (cosine * delta.y));
    }

    [[nodiscard]] vec2 screenToWorld(const vec2 screen, const vec2 viewportSize) const noexcept {
        const vec2 center = ScreenCenter(viewportSize);
        const f32 radians = rotationDegrees * (kPi / 180.0f);
        const f32 cosine = std::cos(radians);
        const f32 sine = std::sin(radians);
        const f32 scale = zoom > 1e-6f ? zoom : 1.0f;

        const vec2 delta = screen - center;
        return position + vec2(((cosine * delta.x) - (sine * delta.y)) / scale,
                               ((sine * delta.x) + (cosine * delta.y)) / scale);
    }

    [[nodiscard]] vec2 worldToScreen(const vec2 world, const ivec2 viewportSize) const noexcept {
        return worldToScreen(
            world, vec2(static_cast<f32>(viewportSize.x), static_cast<f32>(viewportSize.y)));
    }

    [[nodiscard]] vec2 screenToWorld(const vec2 screen, const ivec2 viewportSize) const noexcept {
        return screenToWorld(
            screen, vec2(static_cast<f32>(viewportSize.x), static_cast<f32>(viewportSize.y)));
    }
};

// ─── Controller: Follow und Shake ────────────────────────────────────────────
//
// followTarget/followSmoothing: 0 = sofort, > 0 = exponentielles Nachziehen
// (Zeitkonstante in Sekunden). Shake ist deterministisch und abklingend.

struct Camera2dController {
    Camera2d camera;

    vec2 followTarget{0.0f, 0.0f};
    bool followEnabled{false};
    f32 followSmoothing{0.0f}; // Sekunden; 0 = instant

    f32 shakeDuration{0.0f};
    f32 shakeRemaining{0.0f};
    f32 shakeIntensity{0.0f};
    f32 shakeFrequency{18.0f};
    vec2 shakeOffset{0.0f, 0.0f};

    void follow(const vec2 target, const f32 smoothingSeconds = 0.0f) noexcept {
        followTarget = target;
        followEnabled = true;
        followSmoothing = smoothingSeconds;
    }

    void stopFollow() noexcept {
        followEnabled = false;
        followSmoothing = 0.0f;
    }

    void addShake(const f32 durationSeconds, const f32 intensity) noexcept {
        shakeDuration = std::max(durationSeconds, 0.0f);
        shakeRemaining = shakeDuration;
        shakeIntensity = std::max(intensity, 0.0f);
        shakeOffset = vec2(0.0f, 0.0f);
    }

    void stopShake() noexcept {
        shakeDuration = 0.0f;
        shakeRemaining = 0.0f;
        shakeIntensity = 0.0f;
        shakeOffset = vec2(0.0f, 0.0f);
    }

    void update(const f32 deltaSeconds) noexcept {
        if (followEnabled) {
            if (followSmoothing > 0.0f) {
                const f32 factor = 1.0f - std::exp(-std::max(deltaSeconds, 0.0f) / followSmoothing);
                camera.position += (followTarget - camera.position) * factor;
            } else {
                camera.position = followTarget;
            }
        }

        if (shakeRemaining <= 0.0f) {
            shakeOffset = vec2(0.0f, 0.0f);
            return;
        }

        shakeRemaining = std::max(shakeRemaining - std::max(deltaSeconds, 0.0f), 0.0f);
        const f32 progress = shakeDuration > 0.0f ? shakeRemaining / shakeDuration : 0.0f;
        const f32 phase = (shakeDuration - shakeRemaining) * shakeFrequency;
        const f32 envelope = progress * progress;

        shakeOffset = vec2(std::sin(phase * kPi) * envelope,
                           std::sin(phase * kPi * 0.73f + 1.3f) * envelope) *
                      shakeIntensity;

        if (shakeRemaining <= 0.0f) {
            shakeIntensity = 0.0f;
        }
    }

    [[nodiscard]] vec2 getRenderCenter(const vec2 viewportSize) const noexcept {
        (void)viewportSize;
        return camera.position + shakeOffset;
    }

    // Kamera mit Shake-Offset, für die Weltansicht (HUD ohne Shake direkt
    // über Camera2d::viewMatrix).
    [[nodiscard]] Camera2d getRenderCamera() const noexcept {
        Camera2d result = camera;
        result.position += shakeOffset;
        return result;
    }

    [[nodiscard]] mat3 viewMatrix(const vec2 viewportSize) const noexcept {
        return getRenderCamera().viewMatrix(viewportSize);
    }
};

} // namespace sgl
