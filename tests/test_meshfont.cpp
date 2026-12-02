#include <catch_amalgamated.hpp>

#include <glm/geometric.hpp>

#include <cmath>

#include <sgl/DefaultFont.hpp>
#include <sgl/MeshFont.hpp>

using namespace sgl;

TEST_CASE("Font3d liest Metriken aus der eingebetteten Schrift", "[meshfont]") {
    const Font3d font = Font3d::FromMemory(GetDefaultFontData());

    REQUIRE(font.isValid());
    REQUIRE(font.getGlyphCount() > 0);
    REQUIRE(font.getAscent() > 0.0f);
    REQUIRE(font.getDescent() > 0.0f);
    REQUIRE(font.getLineHeight() > 0.0f);
    REQUIRE(font.hasGlyph(U'A'));
    REQUIRE(font.measure("Hallo", 32.0f) > 0.0f);
    REQUIRE(font.advance(U'A') > 0.0f);
}

TEST_CASE("Font3d erzeugt extrudierte Glyphennetze", "[meshfont]") {
    const Font3d font = Font3d::FromMemory(GetDefaultFontData());

    const GlyphMesh3d mesh = font.glyphMesh3d(U'A', 0.2f, MeshQuality::Low);
    REQUIRE_FALSE(mesh.isEmpty());
    REQUIRE_FALSE(mesh.positions.empty());
    REQUIRE_FALSE(mesh.normals.empty());
    REQUIRE(mesh.normals.size() == mesh.positions.size());
    REQUIRE(mesh.indices.size() % 3 == 0);

    // Vorder- und Rueckseite muessen beide vorhanden sein.
    bool hasFront = false;
    bool hasBack = false;
    for (const vec3& position : mesh.positions) {
        hasFront = hasFront || position.z > 0.0f;
        hasBack = hasBack || position.z < 0.0f;
    }
    REQUIRE(hasFront);
    REQUIRE(hasBack);

    // Alle Normalen sind normiert; Wandnormalen liegen in der XY-Ebene.
    bool hasWallNormal = false;
    for (const vec3& normal : mesh.normals) {
        REQUIRE(std::abs(glm::length(normal) - 1.0f) < 1e-3f);
        hasWallNormal = hasWallNormal || (std::abs(normal.z) < 1e-4f);
    }
    REQUIRE(hasWallNormal);

    // Geschlossenes, nach aussen orientiertes Netz: Volumen positiv.
    f64 volume = 0.0;
    for (std::size_t index = 0; index + 2 < mesh.indices.size(); index += 3) {
        const vec3& a = mesh.positions[mesh.indices[index + 0]];
        const vec3& b = mesh.positions[mesh.indices[index + 1]];
        const vec3& c = mesh.positions[mesh.indices[index + 2]];
        volume += glm::dot(a, glm::cross(b, c)) / 6.0;
    }
    REQUIRE(volume > 0.0);
}

TEST_CASE("Font3d erzeugt Loecher in Glyphen", "[meshfont]") {
    const Font3d font = Font3d::FromMemory(GetDefaultFontData());

    const GlyphMesh3d meshO = font.glyphMesh3d(U'O', 0.2f, MeshQuality::Low);
    const GlyphMesh3d meshI = font.glyphMesh3d(U'I', 0.2f, MeshQuality::Low);

    REQUIRE_FALSE(meshO.isEmpty());
    REQUIRE_FALSE(meshI.isEmpty());
    REQUIRE(meshO.getTriangleCount() > meshI.getTriangleCount());
}

TEST_CASE("Font3d cached Glyphennetze je Tiefe", "[meshfont][cache]") {
    const Font3d font = Font3d::FromMemory(GetDefaultFontData());

    const GlyphMesh3d& shallow =
        font.cachedGlyphMesh3d(U'A', 0.1f, MeshQuality::Low);
    const GlyphMesh3d& shallowAgain =
        font.cachedGlyphMesh3d(U'A', 0.1f, MeshQuality::Low);
    REQUIRE(&shallow == &shallowAgain);
    REQUIRE_FALSE(shallow.isEmpty());

    const GlyphMesh3d& deep =
        font.cachedGlyphMesh3d(U'A', 0.4f, MeshQuality::Low);
    REQUIRE(&deep != &shallow);
    REQUIRE(deep.positions.front().z != Catch::Approx(0.0f));

    REQUIRE(font.getGlyphCacheSize() >= 2);
    font.clearGlyphCache();
    REQUIRE(font.getGlyphCacheSize() == 0);
}
