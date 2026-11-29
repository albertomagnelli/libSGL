#pragma once

// Interne Erzeugung der prozeduralen Einheitsprimitive für Render3d.

#include <cstddef>
#include <memory>
#include <unordered_map>

#include "sgl/Model.hpp"
#include "sgl/Types.hpp"

namespace sgl::detail {

enum class PrimitiveType : u8 {
    Plane,
    Cube,
    Tetrahedron,
    Sphere,
    Cone,
    Cylinder,
    Pyramid,
    Torus,
    Knot,
};

struct PrimitiveKey {
    PrimitiveType type{PrimitiveType::Cube};
    u32           a{0};
    u32           b{0};
    u32           c{0};
    u32           d{0};

    bool operator==(const PrimitiveKey&) const = default;
};

struct PrimitiveKeyHash {
    std::size_t operator()(const PrimitiveKey& key) const noexcept;
};

// Liefert ein stabiles Mesh-Objekt für den Schlüssel. Die Meshes leben bis
// Programmende und dürfen von Render3d als Cache-Schlüssel verwendet werden.
[[nodiscard]] const Mesh& GetPrimitiveMesh(const PrimitiveKey& key);

}  // namespace sgl::detail
