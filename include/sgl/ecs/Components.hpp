#pragma once

#include <string>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include "sgl/Types.hpp"
#include "sgl/ecs/Entity.hpp"

namespace sgl::ecs {

struct Name {
    std::string value;
};

struct Tag {
    std::string value;
};

struct Transform {
    vec3 position{0.0f};
    quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    vec3 scale{1.0f};

    Entity parent{kNullEntity};
    std::vector<Entity> children;

    mat4 world{1.0f};
    bool dirty{true};

    [[nodiscard]] mat4 localMatrix() const {
        return glm::translate(mat4(1.0f), position) * glm::mat4_cast(rotation) *
               glm::scale(mat4(1.0f), scale);
    }
};

}  // namespace sgl::ecs
