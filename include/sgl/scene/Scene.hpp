#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · Scene
//
// Eine Scene besitzt eine flecs::world und bietet die szenennahen Operationen
// (erzeugen, duplizieren, suchen, zerstoeren) sowie den JSON-Roundtrip.
//
// Hierarchie: flecs::ChildOf
// Namen:      flecs-Builtin-Namen (entity.set_name / world.lookup)
// Update:     Fixed-/Variable-/Render-Pipeline (flecs)
// ─────────────────────────────────────────────────────────────────────────────

#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include <flecs.h>

#include "sgl/EventBus.hpp"
#include "sgl/scene/Components.hpp"
#include "sgl/scene/Entity.hpp"

namespace sgl::scene {

class Scene {
public:
    explicit Scene(std::string sceneName = "Scene");
    ~Scene();

    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;
    Scene(Scene&&) = delete;
    Scene& operator=(Scene&&) = delete;

    flecs::world world;
    std::string name;
    EventBus    events;

    // Legt eine Entity an; Name/Tag werden nur gesetzt, wenn nicht leer.
    Entity createEntity(const std::string& entityName = {}, std::string tag = {});

    // Kopiert die Entity inklusive aller Komponenten und ihres Teilbaums.
    Entity duplicate(Entity entity);

    // Zerstoert die Entity und alle Kinder (ChildOf: OnDeleteTarget=Delete).
    static void destroyEntity(Entity entity);

    // Entfernt alle Scene-Entities; Pipelines/Systeme bleiben erhalten.
    void clear();

    [[nodiscard]] std::size_t aliveCount() const;

    [[nodiscard]] Entity findByName(std::string_view entityName) const;
    [[nodiscard]] std::vector<Entity> findByTag(std::string_view tag) const;

    // Berechnet alle Weltmatrizen aus ChildOf + lokalen Transforms.
    void updateTransforms() const;

    [[nodiscard]] flecs::entity variablePipeline() const noexcept { return m_variablePipeline; }
    [[nodiscard]] flecs::entity fixedPipeline() const noexcept { return m_fixedPipeline; }
    [[nodiscard]] flecs::entity renderPipeline() const noexcept { return m_renderPipeline; }
    [[nodiscard]] flecs::entity fixedPhase() const noexcept { return m_fixedPhase; }
    [[nodiscard]] flecs::entity renderPhase() const noexcept { return m_renderPhase; }

    // JSON-Format bleibt kompatibel zum Leveleditor.
    std::expected<void, std::string> loadFromJson(const std::filesystem::path& path);
    std::expected<void, std::string> saveToJson(const std::filesystem::path& path) const;

private:
    flecs::entity m_fixedPhase{};
    flecs::entity m_renderPhase{};
    flecs::entity m_variablePipeline{};
    flecs::entity m_fixedPipeline{};
    flecs::entity m_renderPipeline{};
    flecs::query<Transform, const Transform*> m_transformQuery{};
    u32 m_nextOrder{0};
};

}  // namespace sgl::scene
