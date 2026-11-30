#pragma once

#include "sgl/Types.hpp"

namespace sgl::ecs {

struct Entity {
    u32 id{0};
    u32 gen{0};

    [[nodiscard]] bool isNull() const noexcept { return id == 0xFFFFFFFFu; }
    bool operator==(const Entity&) const = default;
};

inline constexpr Entity kNullEntity{0xFFFFFFFFu, 0};

}  // namespace sgl::ecs
