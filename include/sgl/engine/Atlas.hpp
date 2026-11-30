#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · Atlas / Nine-Patch
//
// Liest Frame-Regionen aus einem JSON-Atlas (Objekt- oder TexturePacker-Array-
// Format) und berechnet Nine-Patch-Slices. Die Textur bleibt beim Aufrufer.
// ─────────────────────────────────────────────────────────────────────────────

#include <array>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "sgl/Color.hpp"
#include "sgl/Geometry.hpp"
#include "sgl/Types.hpp"

namespace sgl {

class Texture2d;

}  // namespace sgl

namespace sgl::engine {

struct AtlasFrame {
    Rectangle region{};
    vec2      sourceSize{};
    vec2      pivot{0.5f, 0.5f};
    bool      trimmed{false};
};

class Atlas {
public:
    [[nodiscard]] static std::expected<Atlas, std::string>
    LoadFromFile(const std::filesystem::path& path);
    [[nodiscard]] static std::expected<Atlas, std::string>
    LoadFromMemory(std::string_view text);

    [[nodiscard]] bool contains(std::string_view name) const;
    [[nodiscard]] const AtlasFrame* tryGetFrame(std::string_view name) const;
    [[nodiscard]] Rectangle getRegion(std::string_view name) const;
    [[nodiscard]] std::vector<std::string> frameNames() const;
    [[nodiscard]] std::size_t size() const noexcept { return m_frames.size(); }

private:
    std::unordered_map<std::string, AtlasFrame> m_frames;
};

struct NinePatchMargins {
    f32 left{0.0f};
    f32 right{0.0f};
    f32 top{0.0f};
    f32 bottom{0.0f};
};

struct NinePatchSlice {
    Rectangle source{};
    Rectangle destination{};
};

// Reihenfolge: oben-links, oben-mitte, oben-rechts, mitte-links, mitte,
// mitte-rechts, unten-links, unten-mitte, unten-rechts.
[[nodiscard]] std::array<NinePatchSlice, 9>
ComputeNinePatch(const AtlasFrame& frame, Rectangle destination, NinePatchMargins margins);

void DrawNinePatch(const Texture2d& texture, const AtlasFrame& frame, Rectangle destination,
                   NinePatchMargins margins, Color tint = WHITE);

}  // namespace sgl::engine
