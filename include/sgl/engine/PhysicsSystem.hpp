#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · PhysicsSystem
//
// Leichtgewichtige Bewegung ueber MoveAndSlide. Collider sind lokale AABBs um
// den Transform-Ursprung; Rotationen werden im MVP als achsenparallele Huelle
// behandelt. Kein Solver, keine Joints.
//
// Registrierung: engine::RegisterPhysicsSystem(world, scene) haengt das System
// in die Fixed-Pipeline.
// ─────────────────────────────────────────────────────────────────────────────

#include <cstdint>
#include <map>
#include <memory>
#include <utility>

#include <flecs.h>

#include "sgl/Physics2d.hpp"
#include "sgl/Physics3d.hpp"
#include "sgl/scene/Scene.hpp"

namespace sgl::engine {

inline constexpr vec2 kGravityScreen{0.0f, 980.0f};
inline constexpr vec3 kGravityWorld{0.0f, -9.81f, 0.0f};

struct Rigidbody2d {
    Motion2d motion{};
    bool     isKinematic{false};
    bool     grounded{false};
    u32      collisions{0};

    void setVelocity(vec2 velocity) noexcept { motion.velocity = velocity; }
    [[nodiscard]] vec2 getVelocity() const noexcept { return motion.velocity; }
    void applyImpulse(vec2 impulse) noexcept { motion.velocity += impulse; }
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

    void setVelocity(vec3 velocity) noexcept { motion.velocity = velocity; }
    [[nodiscard]] vec3 getVelocity() const noexcept { return motion.velocity; }
    void applyImpulse(vec3 impulse) noexcept { motion.velocity += impulse; }
};

struct Collider3d {
    Aabb3d shape{{-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}};
    bool   isTrigger{false};
};

class PhysicsSystem {
public:
    void onFixedUpdate(scene::Scene& scene, f32 dt);

    vec2 gravity2d{kGravityScreen};
    vec3 gravity3d{kGravityWorld};
    bool enabled{true};

private:
    struct Overlap {
        scene::Entity a{};
        scene::Entity b{};
        bool trigger{false};
    };

    using Pair = std::pair<std::uint64_t, std::uint64_t>;
    using OverlapMap = std::map<Pair, Overlap>;

    void update2d(scene::Scene& scene, f32 dt);
    void update3d(scene::Scene& scene, f32 dt);
    static void emitEvents(scene::Scene& scene, OverlapMap& previous,
                           const OverlapMap& current);

    OverlapMap m_previous2d;
    OverlapMap m_previous3d;
};

// Registriert das System in der Fixed-Pipeline. Liefert die Instanz zum
// Konfigurieren (Gravity, enabled, ...).
[[nodiscard]] std::shared_ptr<PhysicsSystem> RegisterPhysicsSystem(
    flecs::world& world, scene::Scene& scene, std::shared_ptr<PhysicsSystem> system = {});

}  // namespace sgl::engine
