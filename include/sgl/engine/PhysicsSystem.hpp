#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · PhysicsSystem
//
// Leichtgewichtige Bewegung ueber MoveAndSlide. Collider sind lokale AABBs um
// den Transform-Ursprung; Rotationen werden im MVP als achsenparallele Huelle
// behandelt. Kein Solver, keine Joints.
// ─────────────────────────────────────────────────────────────────────────────

#include "sgl/Physics2d.hpp"
#include "sgl/Physics3d.hpp"
#include "sgl/engine/System.hpp"
#include "sgl/scene/Scene.hpp"

namespace sgl::engine {

struct Rigidbody2d {
    Motion2d motion{};
    bool     isKinematic{false};
    bool     grounded{false};
    u32      collisions{0};
};

struct Collider2d {
    Aabb2d shape{{-0.5f, -0.5f}, {0.5f, 0.5f}};
    bool   isTrigger{false};
};

struct Rigidbody3d {
    Motion3d motion{};
    bool     isKinematic{false};
    bool     grounded{false};
    u32      collisions{0};
};

struct Collider3d {
    Aabb3d shape{{-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}};
    bool   isTrigger{false};
};

class PhysicsSystem final : public System {
public:
    void onFixedUpdate(scene::Scene& scene, f32 dt) override;

    vec2 gravity2d{0.0f, 980.0f};
    vec3 gravity3d{0.0f, -9.81f, 0.0f};
    bool enabled{true};

private:
    void update2d(scene::Scene& scene, f32 dt);
    void update3d(scene::Scene& scene, f32 dt);
};

}  // namespace sgl::engine
