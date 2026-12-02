#include <sgl/MeshFont.hpp>

#include <sgl/Font.hpp>
#include <sgl/Log.hpp>

#include "FreeTypeFace.hpp"

#include <glm/geometric.hpp>
#include <mapbox/earcut.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <utility>
#include <vector>

#include <ft2build.h>
#include FT_OUTLINE_H

namespace sgl {
namespace {

constexpr f64 kGeometryEpsilon = 1e-9;

vec2 ToEm(const FT_Vector& point, const f32 scale) {
    return vec2(static_cast<f32>(point.x) * scale,
                static_cast<f32>(point.y) * scale);
}

f64 SignedArea(const std::vector<vec2>& points) {
    f64 area = 0.0;
    const std::size_t count = points.size();
    for (std::size_t index = 0; index < count; ++index) {
        const vec2& a = points[index];
        const vec2& b = points[(index + 1) % count];
        area += static_cast<f64>(a.x) * static_cast<f64>(b.y) -
                static_cast<f64>(b.x) * static_cast<f64>(a.y);
    }
    return area * 0.5;
}

struct Ring {
    std::vector<vec2> points;
    f64 area{0.0};
};

struct OutlineCollector {
    std::vector<std::vector<vec2>> contours;
    std::vector<vec2> current;
    vec2 start{0.0f};
    vec2 last{0.0f};
    f32 scale{1.0f};
    i32 segments{20};

    void Flush() {
        if (current.size() >= 3) {
            if (glm::distance(current.front(), current.back()) < 1e-6f) {
                current.pop_back();
            }
            if (current.size() >= 3) {
                contours.push_back(std::move(current));
            }
        }
        current.clear();
    }

    void MoveTo(const FT_Vector* to) {
        Flush();
        last = start = ToEm(*to, scale);
        current.push_back(last);
    }

    void LineTo(const FT_Vector* to) {
        const vec2 point = ToEm(*to, scale);
        if (glm::distance(point, last) > 1e-6f) {
            current.push_back(point);
        }
        last = point;
    }

    void ConicTo(const FT_Vector* control, const FT_Vector* to) {
        const vec2 c = ToEm(*control, scale);
        const vec2 end = ToEm(*to, scale);
        for (i32 index = 1; index <= segments; ++index) {
            const f32 t = static_cast<f32>(index) / static_cast<f32>(segments);
            const f32 it = 1.0f - t;
            const vec2 point = it * it * last + 2.0f * it * t * c + t * t * end;
            current.push_back(point);
        }
        last = end;
    }

    void CubicTo(const FT_Vector* control1, const FT_Vector* control2,
                 const FT_Vector* to) {
        const vec2 c1 = ToEm(*control1, scale);
        const vec2 c2 = ToEm(*control2, scale);
        const vec2 end = ToEm(*to, scale);
        for (i32 index = 1; index <= segments; ++index) {
            const f32 t = static_cast<f32>(index) / static_cast<f32>(segments);
            const f32 it = 1.0f - t;
            const vec2 point = it * it * it * last +
                               3.0f * it * it * t * c1 +
                               3.0f * it * t * t * c2 + t * t * t * end;
            current.push_back(point);
        }
        last = end;
    }
};

int MoveToCallback(const FT_Vector* to, void* user) {
    static_cast<OutlineCollector*>(user)->MoveTo(to);
    return 0;
}

int LineToCallback(const FT_Vector* to, void* user) {
    static_cast<OutlineCollector*>(user)->LineTo(to);
    return 0;
}

int ConicToCallback(const FT_Vector* control, const FT_Vector* to, void* user) {
    static_cast<OutlineCollector*>(user)->ConicTo(control, to);
    return 0;
}

int CubicToCallback(const FT_Vector* control1, const FT_Vector* control2,
                    const FT_Vector* to, void* user) {
    static_cast<OutlineCollector*>(user)->CubicTo(control1, control2, to);
    return 0;
}

std::vector<Ring> ExtractRings(const detail::FreeTypeFace& typeface,
                               const u32 codepoint, const MeshQuality quality) {
    std::vector<Ring> rings;
    if (!typeface.isValid() || typeface.unitsPerEm() == 0) {
        return rings;
    }

    FT_Face face = typeface.face();
    const FT_UInt glyphIndex = typeface.glyphIndex(codepoint);
    if (glyphIndex == 0) {
        return rings;
    }

    if (FT_Load_Glyph(face, glyphIndex,
                      FT_LOAD_NO_SCALE | FT_LOAD_NO_HINTING |
                          FT_LOAD_NO_BITMAP) != 0 ||
        face->glyph->format != FT_GLYPH_FORMAT_OUTLINE) {
        return rings;
    }

    OutlineCollector collector;
    collector.scale = 1.0f / static_cast<f32>(typeface.unitsPerEm());
    collector.segments = std::max<i32>(2, static_cast<i32>(quality));

    FT_Outline_Funcs functions{};
    functions.move_to = &MoveToCallback;
    functions.line_to = &LineToCallback;
    functions.conic_to = &ConicToCallback;
    functions.cubic_to = &CubicToCallback;
    functions.shift = 0;
    functions.delta = 0;

    if (FT_Outline_Decompose(&face->glyph->outline, &functions, &collector) != 0) {
        return rings;
    }
    collector.Flush();

    rings.reserve(collector.contours.size());
    for (std::vector<vec2>& points : collector.contours) {
        if (points.size() < 3) {
            continue;
        }
        Ring ring;
        ring.points = std::move(points);
        ring.area = SignedArea(ring.points);
        if (std::abs(ring.area) > kGeometryEpsilon) {
            rings.push_back(std::move(ring));
        }
    }
    return rings;
}

bool PointInRing(const vec2 point, const std::vector<vec2>& ring) {
    bool inside = false;
    const std::size_t count = ring.size();
    for (std::size_t i = 0, j = count - 1; i < count; j = i++) {
        const vec2& a = ring[i];
        const vec2& b = ring[j];
        const bool crosses = ((a.y > point.y) != (b.y > point.y)) &&
                             (point.x < (b.x - a.x) * (point.y - a.y) /
                                                (b.y - a.y + 1e-30f) +
                                            a.x);
        if (crosses) {
            inside = !inside;
        }
    }
    return inside;
}

struct Island {
    std::size_t outer{0};
    std::vector<std::size_t> holes;
};

std::vector<Island> GroupRings(const std::vector<Ring>& rings) {
    std::vector<Island> islands;
    if (rings.empty()) {
        return islands;
    }

    f64 largest = 0.0;
    f64 outerSign = 1.0;
    for (const Ring& ring : rings) {
        if (std::abs(ring.area) > largest) {
            largest = std::abs(ring.area);
            outerSign = ring.area >= 0.0 ? 1.0 : -1.0;
        }
    }

    std::vector<std::size_t> outers;
    std::vector<std::size_t> holes;
    for (std::size_t index = 0; index < rings.size(); ++index) {
        if ((rings[index].area >= 0.0 ? 1.0 : -1.0) == outerSign) {
            outers.push_back(index);
        } else {
            holes.push_back(index);
        }
    }

    islands.reserve(outers.size());
    for (const std::size_t outer : outers) {
        islands.push_back(Island{outer, {}});
    }

    for (const std::size_t hole : holes) {
        const vec2 probe = rings[hole].points.front();
        std::size_t best = islands.size();
        f64 bestArea = 1e300;
        for (std::size_t index = 0; index < islands.size(); ++index) {
            const Ring& outer = rings[islands[index].outer];
            if (!PointInRing(probe, outer.points)) {
                continue;
            }
            const f64 area = std::abs(outer.area);
            if (area < bestArea) {
                bestArea = area;
                best = index;
            }
        }
        if (best < islands.size()) {
            islands[best].holes.push_back(hole);
        }
    }

    return islands;
}

void AddCap(GlyphMesh3d& mesh, const std::vector<Ring>& rings,
            const Island& island, const f32 halfDepth, const bool front) {
    std::vector<std::vector<std::array<f64, 2>>> polygon;
    std::vector<vec2> combined;

    auto append = [&](const std::vector<vec2>& ring) {
        std::vector<std::array<f64, 2>> points;
        points.reserve(ring.size());
        for (const vec2& point : ring) {
            points.push_back({static_cast<f64>(point.x),
                              static_cast<f64>(point.y)});
            combined.push_back(point);
        }
        polygon.push_back(std::move(points));
    };

    append(rings[island.outer].points);
    for (const std::size_t hole : island.holes) {
        append(rings[hole].points);
    }

    const std::vector<u32> triangles = mapbox::earcut<u32>(polygon);
    const f32 z = front ? halfDepth : -halfDepth;
    const vec3 normal = front ? vec3(0.0f, 0.0f, 1.0f) : vec3(0.0f, 0.0f, -1.0f);

    for (std::size_t index = 0; index + 2 < triangles.size(); index += 3) {
        u32 i0 = triangles[index + 0];
        u32 i1 = triangles[index + 1];
        u32 i2 = triangles[index + 2];

        const vec2& a = combined[i0];
        const vec2& b = combined[i1];
        const vec2& c = combined[i2];
        const f32 cross = (b.x - a.x) * (c.y - a.y) -
                          (b.y - a.y) * (c.x - a.x);
        if ((front && cross < 0.0f) || (!front && cross > 0.0f)) {
            std::swap(i1, i2);
        }

        const u32 base = static_cast<u32>(mesh.positions.size());
        mesh.positions.emplace_back(combined[i0].x, combined[i0].y, z);
        mesh.positions.emplace_back(combined[i1].x, combined[i1].y, z);
        mesh.positions.emplace_back(combined[i2].x, combined[i2].y, z);
        mesh.normals.push_back(normal);
        mesh.normals.push_back(normal);
        mesh.normals.push_back(normal);
        mesh.indices.push_back(base + 0);
        mesh.indices.push_back(base + 1);
        mesh.indices.push_back(base + 2);
    }
}

void AddWalls(GlyphMesh3d& mesh, const std::vector<Ring>& rings,
              const f32 halfDepth) {
    for (const Ring& ring : rings) {
        const bool ccw = ring.area >= 0.0;
        const std::size_t count = ring.points.size();
        for (std::size_t index = 0; index < count; ++index) {
            const vec2& a = ring.points[index];
            const vec2& b = ring.points[(index + 1) % count];
            const vec2 direction = b - a;
            const f32 length = glm::length(direction);
            if (length < 1e-6f) {
                continue;
            }

            vec2 normal2d;
            if (ccw) {
                normal2d = vec2(direction.y, -direction.x) / length;
            } else {
                normal2d = vec2(-direction.y, direction.x) / length;
            }
            const vec3 normal(normal2d.x, normal2d.y, 0.0f);

            const u32 base = static_cast<u32>(mesh.positions.size());
            mesh.positions.emplace_back(a.x, a.y, halfDepth);
            mesh.positions.emplace_back(b.x, b.y, halfDepth);
            mesh.positions.emplace_back(b.x, b.y, -halfDepth);
            mesh.positions.emplace_back(a.x, a.y, -halfDepth);
            mesh.normals.push_back(normal);
            mesh.normals.push_back(normal);
            mesh.normals.push_back(normal);
            mesh.normals.push_back(normal);

            if (ccw) {
                mesh.indices.push_back(base + 0);
                mesh.indices.push_back(base + 2);
                mesh.indices.push_back(base + 1);
                mesh.indices.push_back(base + 0);
                mesh.indices.push_back(base + 3);
                mesh.indices.push_back(base + 2);
            } else {
                mesh.indices.push_back(base + 0);
                mesh.indices.push_back(base + 1);
                mesh.indices.push_back(base + 2);
                mesh.indices.push_back(base + 0);
                mesh.indices.push_back(base + 2);
                mesh.indices.push_back(base + 3);
            }
        }
    }
}

GlyphMesh3d BuildGlyphMesh3d(const detail::FreeTypeFace& typeface,
                             const u32 codepoint, const f32 depth,
                             const MeshQuality quality) {
    GlyphMesh3d mesh;
    const std::vector<Ring> rings = ExtractRings(typeface, codepoint, quality);
    if (rings.empty()) {
        return mesh;
    }

    const f32 halfDepth = depth * 0.5f;
    const std::vector<Island> islands = GroupRings(rings);
    for (const Island& island : islands) {
        AddCap(mesh, rings, island, halfDepth, true);
        AddCap(mesh, rings, island, halfDepth, false);
    }
    AddWalls(mesh, rings, halfDepth);
    return mesh;
}

f32 UnitsScale(const detail::FreeTypeFace& typeface) {
    return typeface.unitsPerEm() > 0
               ? 1.0f / static_cast<f32>(typeface.unitsPerEm())
               : 0.0f;
}

}  // namespace

// ─── MeshFontBase ───────────────────────────────────────────────────────────

MeshFontBase::MeshFontBase(MeshFontBase&& other) noexcept = default;
MeshFontBase& MeshFontBase::operator=(MeshFontBase&& other) noexcept = default;
MeshFontBase::~MeshFontBase() = default;

void MeshFontBase::LoadFromFile(const std::filesystem::path& file) {
    try {
        m_font = detail::FreeTypeFace::FromFile(file);
    } catch (const detail::FreeTypeError& error) {
        throw MeshFontError(error.what());
    }
    m_family = m_font->familyName();
    SLOGD << "MeshFont geladen: " << m_family << " (" << m_font->glyphCount()
          << " Glyphen)";
}

void MeshFontBase::LoadFromMemory(const std::span<const u8> data) {
    if (data.empty()) {
        throw MeshFontError("MeshFont: leerer Puffer");
    }
    try {
        m_font = detail::FreeTypeFace::FromMemory(data);
    } catch (const detail::FreeTypeError& error) {
        throw MeshFontError(error.what());
    }
    m_family = m_font->familyName();
}

u32 MeshFontBase::getGlyphCount() const noexcept {
    return m_font != nullptr ? m_font->glyphCount() : 0u;
}

f32 MeshFontBase::getAscent() const noexcept {
    if (m_font == nullptr) {
        return 0.0f;
    }
    return static_cast<f32>(m_font->face()->ascender) * UnitsScale(*m_font);
}

f32 MeshFontBase::getDescent() const noexcept {
    if (m_font == nullptr) {
        return 0.0f;
    }
    return -static_cast<f32>(m_font->face()->descender) * UnitsScale(*m_font);
}

f32 MeshFontBase::getLineHeight() const noexcept {
    if (m_font == nullptr) {
        return 0.0f;
    }
    return static_cast<f32>(m_font->face()->height) * UnitsScale(*m_font);
}

bool MeshFontBase::hasGlyph(const u32 codepoint) const {
    return m_font != nullptr && m_font->glyphIndex(codepoint) != 0;
}

f32 MeshFontBase::advance(const u32 codepoint) const {
    if (m_font == nullptr) {
        return 0.0f;
    }
    FT_Face face = m_font->face();
    const FT_UInt glyphIndex = m_font->glyphIndex(codepoint);
    if (glyphIndex == 0 ||
        FT_Load_Glyph(face, glyphIndex,
                      FT_LOAD_NO_SCALE | FT_LOAD_NO_HINTING |
                          FT_LOAD_NO_BITMAP) != 0) {
        return 0.0f;
    }
    return static_cast<f32>(face->glyph->advance.x) * UnitsScale(*m_font);
}

f32 MeshFontBase::kerning(const u32 left, const u32 right) const {
    if (m_font == nullptr) {
        return 0.0f;
    }
    return m_font->kerningUnits(left, right) * UnitsScale(*m_font);
}

f32 MeshFontBase::measure(const std::string_view text,
                          const f32 pixelSize) const {
    if (!isValid() || pixelSize <= 0.0f) {
        return 0.0f;
    }

    auto widest = 0.0f;
    auto current = 0.0f;
    bool pendingKerning = false;
    u32 previous = 0;

    for (const u32 codepoint : DecodeUtf8(text)) {
        if (codepoint == '\n') {
            widest = std::max(widest, current);
            current = 0.0f;
            pendingKerning = false;
            continue;
        }
        if (codepoint == '\t') {
            current += advance(' ') * 4.0f;
            pendingKerning = false;
            continue;
        }
        if (pendingKerning) {
            current += kerning(previous, codepoint);
        }
        current += advance(codepoint);
        previous = codepoint;
        pendingKerning = true;
    }
    return std::max(widest, current) * pixelSize;
}

u32 MeshFontBase::LineCount(const std::string_view text) {
    u32 lines = 1;
    for (const char character : text) {
        if (character == '\n') {
            ++lines;
        }
    }
    return lines;
}

void MeshFontBase::setGlyphCacheLimit(const std::size_t limit) noexcept {
    m_meshCacheLimit = std::max<std::size_t>(limit, 64);
}

std::size_t MeshFontBase::getGlyphCacheLimit() const noexcept {
    return m_meshCacheLimit;
}

// ─── Font3d ─────────────────────────────────────────────────────────────────

Font3d Font3d::FromFile(const std::filesystem::path& file) {
    Font3d font;
    font.LoadFromFile(file);
    font.m_mesh3dCache.clear();
    return font;
}

Font3d Font3d::FromMemory(const std::span<const u8> data) {
    Font3d font;
    font.LoadFromMemory(data);
    font.m_mesh3dCache.clear();
    return font;
}

GlyphMesh3d Font3d::glyphMesh3d(const u32 codepoint, const f32 depth,
                                const MeshQuality quality) const {
    if (!isValid() || depth <= 0.0f) {
        return {};
    }
    return BuildGlyphMesh3d(*m_font, codepoint, depth, quality);
}

const GlyphMesh3d& Font3d::cachedGlyphMesh3d(const u32 codepoint,
                                             const f32 depth,
                                             const MeshQuality quality) const {
    if (getGlyphCacheSize() >= getGlyphCacheLimit()) {
        clearGlyphCache();
    }

    const auto key = std::make_tuple(codepoint, static_cast<u8>(quality), depth);
    auto [entry, inserted] =
        m_mesh3dCache.try_emplace(key, CachedMesh3d{GlyphMesh3d{}});
    if (inserted && isValid() && depth > 0.0f) {
        entry->second.mesh = glyphMesh3d(codepoint, depth, quality);
    }
    return entry->second.mesh;
}

void Font3d::clearGlyphCache() const noexcept {
    m_mesh3dCache.clear();
}

std::size_t Font3d::getGlyphCacheSize() const noexcept {
    return m_mesh3dCache.size();
}

// ─── Schriftsuche ───────────────────────────────────────────────────────────

std::filesystem::path FindSystemFont(const std::string& preferred) {
    static auto warnedLegacyVariable = false;
    if (!warnedLegacyVariable) {
        if (const char* legacy = std::getenv("LIBRAY_FONT");
            legacy != nullptr && *legacy != '\0') {
            warnedLegacyVariable = true;
            SLOGW << "LIBRAY_FONT ist veraltet; bitte SGL_FONT verwenden.";
        }
    }

    for (constexpr auto fontEnvironment = "SGL_FONT";
         const char* variable : {fontEnvironment, "LIBRAY_FONT"}) {
        if (const char* fromEnvironment = std::getenv(variable);
            fromEnvironment != nullptr && *fromEnvironment != '\0') {
            if (const std::filesystem::path path(fromEnvironment);
                std::filesystem::is_regular_file(path)) {
                return path;
            }
        }
    }

    std::vector<std::filesystem::path> directories;
#if defined(_WIN32)
    if (const char* windowsDirectory = std::getenv("WINDIR");
        windowsDirectory != nullptr && *windowsDirectory != '\0') {
        directories.emplace_back(std::filesystem::path(windowsDirectory) / "Fonts");
    }
    if (const char* localAppData = std::getenv("LOCALAPPDATA");
        localAppData != nullptr && *localAppData != '\0') {
        directories.emplace_back(std::filesystem::path(localAppData) /
                                 "Microsoft" / "Windows" / "Fonts");
    }
    directories.emplace_back("C:/Windows/Fonts");
#elif defined(__APPLE__)
    directories.emplace_back("/System/Library/Fonts");
    directories.emplace_back("/System/Library/Fonts/Supplemental");
    directories.emplace_back("/Library/Fonts");
#else
    directories.emplace_back("/usr/share/fonts/truetype/dejavu");
    directories.emplace_back("/usr/share/fonts/TTF");
    directories.emplace_back("/usr/share/fonts/truetype");
    directories.emplace_back("/usr/local/share/fonts");
#endif

    const char* const fallbacks[] = {
        "DejaVuSans.ttf",       "LiberationSans-Regular.ttf", "Arial.ttf",
        "arial.ttf",            "SegoeUI.ttf",                "segoeui.ttf",
        "Tahoma.ttf",           "tahoma.ttf",                 "Verdana.ttf",
        "verdana.ttf",          "Calibri.ttf",                "calibri.ttf",
        "Times.ttf",            "times.ttf",
    };

    for (const std::filesystem::path& directory : directories) {
        if (!preferred.empty()) {
            if (const std::filesystem::path candidate = directory / preferred;
                std::filesystem::is_regular_file(candidate)) {
                return candidate;
            }
        }
        for (const char* fallback : fallbacks) {
            if (preferred == fallback) {
                continue;
            }
            if (const std::filesystem::path candidate = directory / fallback;
                std::filesystem::is_regular_file(candidate)) {
                return candidate;
            }
        }
    }
    return {};
}

}  // namespace sgl
