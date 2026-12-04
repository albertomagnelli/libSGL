#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · RenderContent
//
// Inhalt einer Draw-Gruppe: woher die Geometrie der Instanzen stammt. Der
// Hinweis kommt aus der Extraktion, der Renderer gibt ihn in den Draw-Bereichen
// zurueck. Er enthaelt keine GL-Handles.
// ─────────────────────────────────────────────────────────────────────────────

#include "sgl/Types.hpp"

namespace sgl {

enum class RenderContentKind : u32 {
    Unknown = 0u,   // direkt eingereichte Instanz ohne Hinweis
    Primitive = 1u, // Einheitsprimitive aus dem Primitive-Cache
    Shape = 2u,     // Form-, Linien- und Spline-Meshes
    MeshAsset = 3u, // geladene Model- und Mesh-Assets
    Text = 4u,      // Text-Meshes aus der Font
    Textured = 5u,  // texturierte Flaeche, zum Beispiel eine Kachelebene
    Line = 6u,      // Linienzug: wird mit GL_LINES gezeichnet statt als Dreiecksband
};

}  // namespace sgl
