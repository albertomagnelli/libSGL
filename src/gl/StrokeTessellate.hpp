#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · StrokeTessellate (intern)
//
// Dicke 2D-Linien werden als Dreiecke expandiert: Segmente als Streifen, Joins
// an inneren Punkten, Caps an offenen Enden, Strichmuster nach Bogenlaenge.
// Dieselbe Tessellation bedient den dynamischen 2D-Pfad (Batch2d) und den
// statischen Pfad (ShapeMeshes und damit der Geometrie-Pool).
// ─────────────────────────────────────────────────────────────────────────────

#include <span>
#include <vector>

#include "sgl/LineStyle.hpp"
#include "sgl/Types.hpp"

namespace sgl::detail {

// Dreiecke eines Linienzugs: Positionen in der 2D-Ebene und Indizes darauf.
struct StrokeGeometry {
    std::vector<vec2> positions;
    std::vector<u32>  indices;

    void clear() noexcept {
        positions.clear();
        indices.clear();
    }

    [[nodiscard]] bool empty() const noexcept { return indices.empty(); }
};

// True, wenn die Linie duenn gezeichnet wird (GL_LINES) und Cap, Join und
// Strichmuster keine Wirkung haben.
[[nodiscard]] bool IsThinStroke(const LineStyle& style) noexcept;

// Stil mit anderer Breite, alle anderen Eigenschaften bleiben erhalten.
[[nodiscard]] LineStyle WithWidth(const LineStyle& style, f32 width);

// Expandiert einen Linienzug. closed verbindet den letzten mit dem ersten Punkt;
// offene Zuege bekommen Caps, geschlossene nicht. Entartete Eingaben ergeben
// leere Geometrie. Die Dreiecke werden an `out` angehaengt.
void TessellateStroke(std::span<const vec2> points, bool closed, const LineStyle& style,
                      StrokeGeometry& out);

}  // namespace sgl::detail
