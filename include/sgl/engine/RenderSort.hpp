#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · Render-Sortierung
//
// Reine Sortierlogik, getrennt vom GL-Zeichnen und damit ohne Kontext testbar.
// ─────────────────────────────────────────────────────────────────────────────

#include <cstddef>
#include <span>
#include <vector>

#include "sgl/Types.hpp"

namespace sgl::engine {

struct SpriteSortKey {
    i32 sortingOrder{0};
    f32 y{0.0f};
};

struct MeshSortKey {
    bool transparent{false};
    f32  viewDepth{0.0f}; // View-Space-Z: kleiner/negativer = weiter weg
};

// 2D: sortingOrder aufsteigend, danach Y aufsteigend (Top-Down; y waechst nach
// unten). Stabil, damit gleiche Schluessel ihre Einfuegereihenfolge behalten.
[[nodiscard]] std::vector<std::size_t> SortSpriteIndices(std::span<const SpriteSortKey> keys);

// 3D: opak zuerst, front-to-back; danach transparent, back-to-front.
[[nodiscard]] std::vector<std::size_t> SortMeshIndices(std::span<const MeshSortKey> keys);

}  // namespace sgl::engine
