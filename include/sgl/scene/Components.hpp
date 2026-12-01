#pragma once

// sgl · Scene-Komponenten
//
// Reine Datenkomponenten für die flecs-Welt. Die Hierarchie liegt nicht mehr
// in Transform, sondern in der flecs-Beziehung ChildOf.

#include <string>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include "sgl/Types.hpp"

namespace sgl::scene {

struct Tag {
    std::string value;
};

// Marker + stabile Erstellungsreihenfolge für Serialisierung/Fenster.
struct SceneEntity {
    u32 order{0};
};

struct Transform {
    vec3 position{0.0f};
    quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    vec3 scale{1.0f};

    mat4 world{1.0f};
    bool dirty{true};

    [[nodiscard]] mat4 localMatrix() const {
        return glm::translate(mat4(1.0f), position) * glm::mat4_cast(rotation) *
               glm::scale(mat4(1.0f), scale);
    }
};

}  // namespace sgl::scene
