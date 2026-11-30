#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · Scene
//
// Eine Scene buendelt eine ECS-Registry mit einem Namen und bietet die
// haeufigsten Entity-Operationen (erzeugen, duplizieren, suchen, zerstoeren)
// sowie einen JSON-Roundtrip fuer Transform/Name/Tag.
// ─────────────────────────────────────────────────────────────────────────────

#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "sgl/ecs/Components.hpp"
#include "sgl/ecs/Registry.hpp"
#include "sgl/ecs/TransformSystem.hpp"

namespace sgl::scene {

using ecs::Entity;
using ecs::Name;
using ecs::Registry;
using ecs::Tag;
using ecs::Transform;
using ecs::kNullEntity;

class Scene {
public:
    Scene() = default;
    explicit Scene(std::string sceneName) : name(std::move(sceneName)) {}

    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;
    Scene(Scene&&) = delete;
    Scene& operator=(Scene&&) = delete;

    Registry    registry;
    std::string name;

    // Legt eine Entity an; Name/Tag werden nur gesetzt, wenn nicht leer.
    Entity createEntity(std::string entityName = {}, std::string tag = {});

    // Kopiert die Entity inklusive bekannter Komponenten und ihrer Kinder.
    // Liefert kNullEntity, wenn die Quelle nicht existiert.
    Entity duplicate(Entity entity);

    // Zerstoert die Entity und alle Kinder.
    void destroyEntity(Entity entity);

    // Entfernt alle Entities; der Scene-Name bleibt erhalten.
    void clear();

    [[nodiscard]] Entity findByName(std::string_view entityName) const;
    [[nodiscard]] std::vector<Entity> findByTag(std::string_view tag) const;

    // JSON-Format:
    // { "name": "...", "entities": [
    //     { "id": 0, "name": "...", "tag": "...", "parent": 0,
    //       "components": { "Transform": { "position": [x,y,z],
    //                                      "rotation": [w,x,y,z],
    //                                      "scale": [x,y,z] } } } ] }
    std::expected<void, std::string> loadFromJson(const std::filesystem::path& path);
    std::expected<void, std::string> saveToJson(const std::filesystem::path& path) const;

private:
    void copyKnownComponents(Entity source, Entity target);
};

}  // namespace sgl::scene
