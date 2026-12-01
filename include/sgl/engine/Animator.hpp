#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · Animator
//
// Spielt ModelAnimation-Clips ab und schreibt die resultierende lokale Pose in
// Transform-Komponenten. Die Zuordnung ModelNode -> Entity erfolgt ueber ein
// Array von Entities (Index = Node-Index).
// ─────────────────────────────────────────────────────────────────────────────

#include <span>
#include <vector>

#include "sgl/Model.hpp"
#include "sgl/scene/Scene.hpp"
#include "sgl/Types.hpp"

namespace sgl::engine {

struct Animator {
    std::vector<ModelAnimation> clips;
    i32 current{-1};
    f32 time{0.0f};
    f32 speed{1.0f};
    bool loop{true};
    // Skinning-Palette; wird von apply() nicht gefuellt (Transform-Pfad).
    std::vector<mat4> palette;

    void play(i32 index);
    void update(f32 dt);

    // nodes[channel.node] liefert die Entity fuer den ModelNode.
    void apply(scene::Scene& scene, std::span<const scene::Entity> nodes) const;

    [[nodiscard]] const ModelAnimation* getCurrentClip() const;
    [[nodiscard]] bool isPlaying() const;
};

}  // namespace sgl::engine
