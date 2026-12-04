#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · LineStyle
//
// Stil dicker 2D-Linien: Breite, Linienenden, Eckenverbindungen und Strichmuster.
// Linien mit Breite <= 1 zeichnet der Renderer als GL_LINES. Ab Breite > 1 werden
// die Segmente als Maschen expandiert; dann wirken Cap und Join.
//
// Kantenglaettung kommt bei 2D aus MSAA (WindowHints::samples bzw.
// Render3dSettings::msaaSamples). Ein eigener Distanz-Shader fuer Linien ist
// bewusst nicht vorgesehen, solange die 2D-Geometrie ohne Distanzattribut
// auskommt.
// ─────────────────────────────────────────────────────────────────────────────

#include "sgl/Types.hpp"

namespace sgl {

// Ende einer offenen Polylinie.
enum class LineCap : u8 {
    Butt,   // gerader Schnitt senkrecht zur Richtung
    Square, // um die halbe Breite ueber den Endpunkt hinaus
    Round,  // Halbkreis um den Endpunkt
};

// Verbindung zweier Segmente an einem inneren Punkt.
enum class LineJoin : u8 {
    Miter, // Spitzwinkel; ueber miterLimit wird daraus ein Bevel
    Bevel, // gerader Schnitt zwischen den beiden Aussenseiten
    Round, // Kreisbogen zwischen den beiden Aussenseiten
};

struct LineStyle {
    // Linienbreite in 2D-Einheiten. Werte <= 1 zeichnen duenne GL_LINES.
    f32 width{1.0f};

    LineCap  cap{LineCap::Butt};
    LineJoin join{LineJoin::Miter};

    // Verhaeltnis von Spitzwinkel-Laenge zu halber Breite, ab dem ein Miter-
    // Join als Bevel gezeichnet wird. 1 erlaubt nur gerade Verlaeufe.
    f32 miterLimit{4.0f};

    // Strichmuster: dashLength gezeichnet, gapLength ausgespart.
    bool dashed{false};
    f32  dashLength{8.0f};
    f32  gapLength{4.0f};

    bool operator==(const LineStyle&) const noexcept = default;
};

}  // namespace sgl
