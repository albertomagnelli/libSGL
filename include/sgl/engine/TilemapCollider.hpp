#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · Tilemap-Collider
//
// Uebersetzt Tile-Layer in AABBs. Ein Tile ist solide, wenn seine Custom
// Property "collider" auf true/1 steht. Rechteck-Objekte aus Objekt-Layern
// werden direkt uebernommen.
// ─────────────────────────────────────────────────────────────────────────────

#include <string_view>
#include <vector>

#include "sgl/Physics2d.hpp"
#include "sgl/Tilemap.hpp"

namespace sgl::engine {

// Leerer layerName = alle Tile- und Objekt-Layer.
[[nodiscard]] std::vector<Aabb2d> BuildColliders(const Tilemap& map,
                                                 std::string_view layerName = {});

}  // namespace sgl::engine
