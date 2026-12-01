#pragma once

// sgl · Entity
//
// Entities sind flecs-Handles. Der Alias hält den Spielcode kurz, ohne eine
// zweite Entity-Repräsentation einzuführen.

#include <flecs.h>

namespace sgl::scene {

using Entity = flecs::entity;

// Null-Entity (ungültiges Handle). flecs reserviert die ID 0.
inline const Entity kNullEntity{};

[[nodiscard]] inline bool IsNull(const Entity entity) noexcept {
    return !entity.is_valid();
}

}  // namespace sgl::scene
