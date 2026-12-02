#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// Dokumentation mit Beispielen: docs/meshfont.md
//
// Extrudierte 3D-Glyphennetze aus TrueType/OpenType-Schriften. Die Konturen
// kommen von FreeType, die Kappen werden mit earcut trianguliert und die
// Wände extrudiert.
//
// Öffentliche Schnittstelle dieses Headers:
//
//   MeshFontError, MeshQuality, GlyphMesh3d, Font3d, FindSystemFont
//   getAscent, getDescent, getLineHeight, getUnitsPerEm, advance, kerning,
//   measure, LineCount, saveBinary
//
// Beispiel:
//
//   const Font3d font = Font3d::FromFile("DejaVuSans.ttf");
//   const GlyphMesh3d mesh = font.glyphMesh3d('A', 0.2f, MeshQuality::High);
// ─────────────────────────────────────────────────────────────────────────────

#include "Types.hpp"

#include <cstddef>
#include <filesystem>
#include <map>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace sgl {

namespace detail {
class FreeTypeFace;
struct BakedMeshFont;
}

class MeshFontError : public std::runtime_error {
public:
    explicit MeshFontError(const std::string& message) : std::runtime_error(message) {}
};

// Punktzahl entlang des Umrisses; wirkt nur auf gekrümmte Konturen.
enum class MeshQuality : u8 { Low = 10, Normal = 20, High = 150 };

// Extrudiertes Netz: Vorder- und Rückseite plus Wand, Normalen je Eckpunkt.
struct GlyphMesh3d {
    std::vector<vec3> positions;
    std::vector<vec3> normals;
    std::vector<u32> indices;

    [[nodiscard]] bool isEmpty() const noexcept { return indices.empty(); }
    [[nodiscard]] u32 getTriangleCount() const noexcept {
        return static_cast<u32>(indices.size() / 3);
    }
};

// ─── Basis für Mesh-Schriften ────────────────────────────────────────────────

class MeshFontBase {
public:
    MeshFontBase() = default;
    MeshFontBase(MeshFontBase&& other) noexcept;
    MeshFontBase& operator=(MeshFontBase&& other) noexcept;
    MeshFontBase(const MeshFontBase&) = delete;
    MeshFontBase& operator=(const MeshFontBase&) = delete;

    [[nodiscard]] bool isValid() const noexcept {
        return m_font != nullptr || m_baked != nullptr;
    }
    [[nodiscard]] u32 getGlyphCount() const noexcept;
    // Maße in EM-Einheiten
    [[nodiscard]] f32 getAscent() const noexcept;
    [[nodiscard]] f32 getDescent() const noexcept;
    [[nodiscard]] f32 getLineHeight() const noexcept;
    [[nodiscard]] u32 getUnitsPerEm() const noexcept;
    [[nodiscard]] const std::string& getFamilyName() const noexcept { return m_family; }

    [[nodiscard]] bool hasGlyph(u32 codepoint) const;

    // Vorschub in EM-Einheiten (0, wenn das Zeichen fehlt)
    [[nodiscard]] f32 advance(u32 codepoint) const;
    // Unterschneidung in EM-Einheiten (aus 'GPOS'/'kern')
    [[nodiscard]] f32 kerning(u32 left, u32 right) const;
    // Breite der breitesten Zeile in Pixeln
    [[nodiscard]] f32 measure(std::string_view text, f32 pixelSize) const;
    // Anzahl der Zeilen (Trennung an '\n')
    [[nodiscard]] static u32 LineCount(std::string_view text);

    void setGlyphCacheLimit(std::size_t limit) noexcept;
    [[nodiscard]] std::size_t getGlyphCacheLimit() const noexcept;

protected:
    ~MeshFontBase();

    void LoadFromFile(const std::filesystem::path& file);
    void LoadFromMemory(std::span<const u8> data);

    std::shared_ptr<detail::FreeTypeFace> m_font;
    std::shared_ptr<detail::BakedMeshFont> m_baked;
    std::string m_family;
    std::size_t m_meshCacheLimit{4096};
};

// ─── Font3d ─────────────────────────────────────────────────────────────────

class Font3d : public MeshFontBase {
public:
    Font3d() = default;
    ~Font3d() = default;

    Font3d(Font3d&& other) noexcept = default;
    Font3d& operator=(Font3d&& other) noexcept = default;
    Font3d(const Font3d&) = delete;
    Font3d& operator=(const Font3d&) = delete;

    [[nodiscard]] static Font3d FromFile(const std::filesystem::path& file);
    [[nodiscard]] static Font3d FromMemory(std::span<const u8> data);

    // Gebackene Glyphennetze als .sglfont schreiben. codepoints leer ->
    // Standard-Teilmenge (ASCII 32..126 und Latin-1 160..255). FromFile()
    // erkennt das Binärformat automatisch. quality/depth werden beim
    // Generieren festgeschrieben; spätere glyphMesh3d()-Aufrufe skalieren nur
    // noch die Z-Ausdehnung.
    void saveBinary(const std::filesystem::path& file, f32 depth,
                    MeshQuality quality = MeshQuality::Normal,
                    std::span<const u32> codepoints = {}) const;

    // depth ist die Gesamttiefe in EM-Einheiten, z läuft von -depth/2 bis +depth/2
    [[nodiscard]] GlyphMesh3d glyphMesh3d(u32 codepoint, f32 depth,
                                          MeshQuality quality = MeshQuality::Normal) const;

    // Gecachtes 3D-Glyphennetz.
    [[nodiscard]] const GlyphMesh3d& cachedGlyphMesh3d(
        u32 codepoint, f32 depth, MeshQuality quality = MeshQuality::Normal) const;

    void clearGlyphCache() const noexcept;
    [[nodiscard]] std::size_t getGlyphCacheSize() const noexcept;

private:
    struct CachedMesh3d {
        GlyphMesh3d mesh;
    };

    mutable std::map<std::tuple<u32, u8, f32>, CachedMesh3d> m_mesh3dCache;
};

// ─── Freie Helfer ───────────────────────────────────────────────────────────

std::filesystem::path FindSystemFont(const std::string& preferred = "DejaVuSans.ttf");

}  // namespace sgl
