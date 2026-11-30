#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · Camera3dController
//
// Steuerung für Camera3d. Zwei Modi:
//   Orbit       – linke Maustaste + Ziehen dreht um ein Ziel, Mausrad zoomt
//   FirstPerson – Mausbewegung dreht, WASD bewegt, Space/Shift hoch/runter
//
// update() liest den globalen sgl-Eingabezustand (IsMouseButtonDown,
// GetMouseDelta, …) und schreibt die Kamera. Für Tests und eigene Eingabegeräte
// gibt es die reinen Funktionen orbit/adjustDistance/moveForward …
// ─────────────────────────────────────────────────────────────────────────────

#include <cmath>

#include "Camera3d.hpp"
#include "Input.hpp"
#include "Types.hpp"

namespace sgl {

enum class Camera3dMode : u8 {
    Orbit = 0,
    FirstPerson = 1,
};

struct Camera3dController {
    Camera3d camera;
    Camera3dMode mode{Camera3dMode::Orbit};
    bool enabled{true};

    // ── Empfindlichkeit ──────────────────────────────────────────────────────
    f32 orbitSpeed{0.25f}; // Grad pro Pixel Mausbewegung
    f32 pitchSpeed{0.25f};
    f32 zoomStep{0.8f};  // Faktor pro Mausrad-Klick
    f32 moveSpeed{6.0f}; // Einheiten pro Sekunde
    f32 fastMoveFactor{3.0f};
    f32 maxPitchDegrees{89.0f};
    bool invertPitch{false};

    // ── Orbit ────────────────────────────────────────────────────────────────
    vec3 target{0.0f, 0.0f, 0.0f};
    f32 yawDegrees{38.0f};
    f32 pitchDegrees{30.0f};
    f32 distance{8.0f};
    f32 minDistance{0.5f};
    f32 maxDistance{1000.0f};
    MouseButton orbitButton{MouseButton::Left};

    // ── FirstPerson ──────────────────────────────────────────────────────────
    Key forwardKey{Key::W};
    Key backKey{Key::S};
    Key leftKey{Key::A};
    Key rightKey{Key::D};
    Key upKey{Key::Space};
    Key downKey{Key::LeftControl};
    Key fastKey{Key::LeftShift};
    // Bei invalid (= -1) dreht die Kamera ohne Mausklick.
    MouseButton lookButton{MouseButton::Right};

    // Rein rechnerische Helfer (ohne Globaleingabe).
    void orbit(const vec2 deltaDegrees) noexcept {
        yawDegrees += deltaDegrees.x * orbitSpeed;
        pitchDegrees += deltaDegrees.y * pitchSpeed;
        clampPitch();
        applyOrbit();
    }

    void adjustDistance(const f32 factor) noexcept {
        distance = std::clamp(distance * std::max(factor, 1e-3f), minDistance, maxDistance);
        applyOrbit();
    }

    void setTarget(const vec3 newTarget) noexcept {
        target = newTarget;
        applyOrbit();
    }

    void moveForward(const f32 amount) noexcept {
        applyFirstPerson();
        camera.position += forwardVector() * amount;
        camera.target = camera.position + forwardVector();
    }

    void moveRight(const f32 amount) noexcept {
        applyFirstPerson();
        camera.position += rightVector() * amount;
        camera.target = camera.position + forwardVector();
    }

    void moveWorld(const vec3 amount) noexcept {
        applyFirstPerson();
        camera.position += amount;
        camera.target = camera.position + forwardVector();
    }

    // Orbit-/FP-Kamera aus den Feldern aktualisieren.
    void applyOrbit() noexcept {
        const f32 yawRadians = yawDegrees * (kPi / 180.0f);
        const f32 pitchRadians = pitchDegrees * (kPi / 180.0f);
        camera.target = target;
        camera.position =
            target + vec3(std::cos(pitchRadians) * std::sin(yawRadians), std::sin(pitchRadians),
                          std::cos(pitchRadians) * std::cos(yawRadians)) *
                         distance;
        camera.up = vec3(0.0f, 1.0f, 0.0f);
    }

    void applyFirstPerson() noexcept {
        camera.target = camera.position + forwardVector();
        camera.up = vec3(0.0f, 1.0f, 0.0f);
    }

    // Liest den globalen sgl-Eingabezustand und aktualisiert die Kamera.
    void update() noexcept {
        if (!enabled) {
            return;
        }

        if (mode == Camera3dMode::Orbit) {
            const vec2 delta = GetMouseDelta();
            if (IsMouseButtonDown(orbitButton)) {
                orbit(delta);
            }
            const f32 wheel = GetMouseWheelMove();
            if (wheel != 0.0f) {
                adjustDistance(std::pow(zoomStep, wheel));
            }
            return;
        }

        // FirstPerson: Mausbewegung dreht die Kamera, WASD bewegt.
        const vec2 delta = GetMouseDelta();
        const bool look =
            (lookButton == static_cast<MouseButton>(-1)) || IsMouseButtonDown(lookButton);
        if (look) {
            yawDegrees += delta.x * orbitSpeed;
            pitchDegrees += (invertPitch ? -1.0f : 1.0f) * delta.y * pitchSpeed;
            clampPitch();
        }

        f32 speed = moveSpeed;
        if (IsKeyDown(fastKey)) {
            speed *= fastMoveFactor;
        }

        applyFirstPerson();
        const vec3 forward = forwardVector();
        const vec3 right = rightVector();
        vec3 movement{0.0f, 0.0f, 0.0f};
        if (IsKeyDown(forwardKey))
            movement += forward;
        if (IsKeyDown(backKey))
            movement -= forward;
        if (IsKeyDown(rightKey))
            movement += right;
        if (IsKeyDown(leftKey))
            movement -= right;
        if (IsKeyDown(upKey))
            movement += vec3(0.0f, 1.0f, 0.0f);
        if (IsKeyDown(downKey))
            movement -= vec3(0.0f, 1.0f, 0.0f);

        camera.position += movement * speed;
        camera.target = camera.position + forward;
    }

    [[nodiscard]] vec3 forwardVector() const noexcept {
        const f32 yawRadians = yawDegrees * (kPi / 180.0f);
        const f32 pitchRadians = pitchDegrees * (kPi / 180.0f);
        return glm::normalize(vec3(std::sin(yawRadians) * std::cos(pitchRadians),
                                   -std::sin(pitchRadians),
                                   -std::cos(yawRadians) * std::cos(pitchRadians)));
    }

    [[nodiscard]] vec3 rightVector() const noexcept {
        const f32 yawRadians = yawDegrees * (kPi / 180.0f);
        return glm::normalize(vec3(std::cos(yawRadians), 0.0f, std::sin(yawRadians)));
    }

private:
    void clampPitch() noexcept {
        pitchDegrees = std::clamp(pitchDegrees, -maxPitchDegrees, maxPitchDegrees);
    }
};

} // namespace sgl
