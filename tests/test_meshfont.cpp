#include <catch_amalgamated.hpp>

#include <filesystem>

#include <sgl/MeshFont.hpp>

using namespace sgl;

TEST_CASE("Font2d tesselliert Glyphen aus einer Systemschrift", "[meshfont]") {
    const std::filesystem::path path = FindSystemFont();
    if (path.empty()) {
        SKIP("Keine TrueType-Systemschrift gefunden.");
    }

    const Font2d font = Font2d::FromFile(path);
    REQUIRE(font.isValid());
    REQUIRE(font.getGlyphCount() > 0);
    REQUIRE(font.getAscent() > 0.0f);
    REQUIRE(font.getLineHeight() > 0.0f);
    REQUIRE(font.hasGlyph(U'A'));
    REQUIRE(font.measure("Hallo", 32.0f) > 0.0f);

    const GlyphMesh mesh = font.glyphMesh(U'A', MeshQuality::Normal);
    REQUIRE_FALSE(mesh.isEmpty());
    REQUIRE(mesh.getTriangleCount() > 0);
    REQUIRE_FALSE(mesh.positions.empty());
    REQUIRE(mesh.indices.size() % 3 == 0);
}

TEST_CASE("MeshFontBase cachedGlyphMesh liefert stabile Referenzen", "[meshfont][cache]") {
    const std::filesystem::path path = FindSystemFont();
    if (path.empty()) {
        SKIP("Keine TrueType-Systemschrift gefunden.");
    }

    const Font2d font = Font2d::FromFile(path);
    REQUIRE(font.isValid());

    const GlyphMesh& first = font.cachedGlyphMesh(U'A', MeshQuality::Normal);
    const GlyphMesh& second = font.cachedGlyphMesh(U'A', MeshQuality::Normal);
    REQUIRE(&first == &second);
    REQUIRE_FALSE(first.isEmpty());

    const GlyphMesh& missing = font.cachedGlyphMesh(U'\u0001', MeshQuality::Normal);
    REQUIRE(missing.isEmpty());

    // Unterschiedliche Qualitaeten sind eigene Cache-Eintraege.
    const GlyphMesh& high = font.cachedGlyphMesh(U'A', MeshQuality::High);
    REQUIRE(&high != &first);

    REQUIRE(font.getGlyphCacheSize() >= 3);
    font.clearGlyphCache();
    REQUIRE(font.getGlyphCacheSize() == 0);
}

TEST_CASE("Font3d cache Glyphennetze je Tiefe", "[meshfont][cache]") {
    const std::filesystem::path path = FindSystemFont();
    if (path.empty()) {
        SKIP("Keine TrueType-Systemschrift gefunden.");
    }

    const Font3d font = Font3d::FromFile(path);
    REQUIRE(font.isValid());

    const GlyphMesh3d& shallow = font.cachedGlyphMesh3d(U'A', 0.1f, MeshQuality::Low);
    const GlyphMesh3d& shallowAgain = font.cachedGlyphMesh3d(U'A', 0.1f, MeshQuality::Low);
    REQUIRE(&shallow == &shallowAgain);
    REQUIRE_FALSE(shallow.isEmpty());

    const GlyphMesh3d& deep = font.cachedGlyphMesh3d(U'A', 0.4f, MeshQuality::Low);
    REQUIRE(&deep != &shallow);
    REQUIRE(deep.positions.front().z != Catch::Approx(0.0f));
}

TEST_CASE("Font3d erzeugt extrudierte Glyphennetze", "[meshfont]") {
    const std::filesystem::path path = FindSystemFont();
    if (path.empty()) {
        SKIP("Keine TrueType-Systemschrift gefunden.");
    }

    const Font3d font = Font3d::FromFile(path);
    REQUIRE(font.isValid());

    const GlyphMesh3d mesh = font.glyphMesh3d(U'A', 0.2f, MeshQuality::Low);
    REQUIRE_FALSE(mesh.isEmpty());
    REQUIRE_FALSE(mesh.positions.empty());
    REQUIRE_FALSE(mesh.normals.empty());
    REQUIRE(mesh.normals.size() == mesh.positions.size());
    REQUIRE(mesh.indices.size() % 3 == 0);
}
