#include <catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <sgl/DefaultFont.hpp>
#include <sgl/Font.hpp>
#include <sgl/MeshFont.hpp>

using namespace sgl;

TEST_CASE("UTF-8 wird korrekt dekodiert und kodiert", "[font]") {
    const std::vector<u32> codepoints = DecodeUtf8("AÄ€😀");
    REQUIRE(codepoints.size() == 4);
    REQUIRE(codepoints[0] == U'A');
    REQUIRE(codepoints[1] == U'Ä');
    REQUIRE(codepoints[2] == U'€');
    REQUIRE(codepoints[3] == 0x1F600u);

    REQUIRE(EncodeUtf8(U'A') == "A");
    REQUIRE(EncodeUtf8(U'Ä') == "Ä");
    REQUIRE(EncodeUtf8(0x1F600u) == "😀");
    REQUIRE(EncodeUtf8(0xD800u) == "\xEF\xBF\xBD");
}

TEST_CASE("Eingebettete Standardschrift ist verfügbar", "[font]") {
    const Font font = Font::LoadDefault();
    REQUIRE(font.isValid());
    REQUIRE_FALSE(font.getAtlas().isEmpty());
    REQUIRE(font.hasGlyph(U'A'));
    REQUIRE(font.hasGlyph(U'Ä'));
    REQUIRE(font.hasGlyph(U'?'));
    REQUIRE(font.getGlyph(U'A') != nullptr);
    REQUIRE(font.measure("Hallo", 16.0f) > 0.0f);
    REQUIRE(font.bounds("Hallo", vec2(10.0f, 20.0f), 16.0f).width > 0.0f);
    REQUIRE(Font::LineCount("a\nb\nc") == 3);
}

TEST_CASE("Font lässt sich speichern und wieder laden", "[font]") {
    const Font font = Font::LoadDefault();
    REQUIRE(font.isValid());

    const std::filesystem::path directory =
        std::filesystem::temp_directory_path() / "sgl-font-test";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    const std::filesystem::path file = directory / "default.font";

    font.save(file);
    REQUIRE(std::filesystem::exists(file));
    REQUIRE(std::filesystem::exists(directory / "default.png"));

    const Font loaded = Font::Load(file);
    REQUIRE(loaded.isValid());
    REQUIRE(loaded.getGlyphs().size() == font.getGlyphs().size());
    REQUIRE(loaded.hasGlyph(U'A'));
    REQUIRE(loaded.measure("Hallo", 16.0f) ==
            Catch::Approx(font.measure("Hallo", 16.0f)));

    std::filesystem::remove_all(directory);
}

TEST_CASE("LoadDefaultSdf erzeugt ein Distanzfeld", "[font]") {
    const Font sdf = Font::LoadDefaultSdf(32.0f, 4.0f);
    REQUIRE(sdf.isValid());
    REQUIRE(sdf.isSdf());
    REQUIRE(sdf.getKind() == FontKind::Sdf);
    REQUIRE(sdf.getAtlas().getFormat() == ImageFormat::Gray);
    REQUIRE(sdf.getSpread() == Catch::Approx(4.0f));
    REQUIRE(sdf.getEmSize() == Catch::Approx(32.0f));
    REQUIRE(sdf.getUnitsPerEm() == 2048u);
    REQUIRE(sdf.getLineHeightRatio() ==
            Catch::Approx(2384.0f / 2048.0f).epsilon(0.0001));
    REQUIRE(sdf.hasGlyph(U'A'));
    REQUIRE(sdf.hasGlyph(U'?'));

    const Glyph* glyph = sdf.getGlyph(U'A');
    REQUIRE(glyph != nullptr);
    REQUIRE(glyph->atlas.width >= 8.0f);
    REQUIRE(glyph->atlas.height >= 8.0f);

    bool hasOutside = false;
    bool hasInside = false;
    const Image& atlas = sdf.getAtlas();
    for (i32 y = 0; y < atlas.getHeight(); ++y) {
        for (i32 x = 0; x < atlas.getWidth(); ++x) {
            const u8 value = atlas.getChannel(x, y, 0);
            hasOutside = hasOutside || (value < 128);
            hasInside = hasInside || (value > 128);
        }
    }
    REQUIRE(hasOutside);
    REQUIRE(hasInside);
}

TEST_CASE("LoadDefaultSdf ist deterministisch", "[font]") {
    const Font first = Font::LoadDefaultSdf(24.0f, 3.0f);
    const Font second = Font::LoadDefaultSdf(24.0f, 3.0f);

    REQUIRE(first.getAtlas().getByteSize() == second.getAtlas().getByteSize());
    REQUIRE(std::equal(
        first.getAtlas().getData(),
        first.getAtlas().getData() + first.getAtlas().getByteSize(),
        second.getAtlas().getData()));
}

TEST_CASE("SDF-Font laesst sich speichern und wieder laden", "[font]") {
    const Font font = Font::LoadDefaultSdf(24.0f, 3.0f);
    REQUIRE(font.isSdf());

    const std::filesystem::path directory =
        std::filesystem::temp_directory_path() / "sgl-font-sdf-test";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    const std::filesystem::path file = directory / "default_sdf.font";

    font.save(file);
    REQUIRE(std::filesystem::exists(file));
    REQUIRE(std::filesystem::exists(directory / "default_sdf.png"));

    const Font loaded = Font::Load(file);
    REQUIRE(loaded.isSdf());
    REQUIRE(loaded.getGlyphs().size() == font.getGlyphs().size());
    REQUIRE(loaded.getSpread() == Catch::Approx(font.getSpread()));
    REQUIRE(loaded.getUnitsPerEm() == font.getUnitsPerEm());
    REQUIRE(loaded.hasGlyph(U'A'));

    std::filesystem::remove_all(directory);
}

TEST_CASE("LoadSdf liest eine TrueType-Datei", "[font]") {
    const std::filesystem::path directory =
        std::filesystem::temp_directory_path() / "sgl-font-sdf-ttf";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    const std::filesystem::path ttf = directory / "default.ttf";

    const std::span<const u8> data = GetDefaultFontData();
    {
        std::ofstream output(ttf, std::ios::binary | std::ios::trunc);
        output.write(reinterpret_cast<const char*>(data.data()),
                     static_cast<std::streamsize>(data.size()));
    }

    const std::array<u32, 2> codepoints{U'A', U'B'};
    const Font font = Font::LoadSdf(ttf, 24.0f, 3.0f, codepoints);
    REQUIRE(font.isSdf());
    REQUIRE(font.getGlyphs().size() == 2);
    REQUIRE(font.hasGlyph(U'A'));
    REQUIRE(font.hasGlyph(U'B'));
    REQUIRE_FALSE(font.hasGlyph(U'C'));

    const Font bitmap = Font::LoadBitmap(ttf, 24.0f, codepoints);
    REQUIRE_FALSE(bitmap.isSdf());
    REQUIRE(bitmap.getKind() == FontKind::Bitmap);
    REQUIRE(bitmap.getGlyphs().size() == 2);

    REQUIRE_THROWS_AS(Font::LoadSdf(directory / "missing.ttf"), FontError);
    REQUIRE_THROWS_AS(Font::LoadBitmap(directory / "missing.ttf"), FontError);

    std::filesystem::remove_all(directory);
}

TEST_CASE("LoadSdfFromMemory erzeugt SDF aus TrueType-Bytes", "[font]") {
    const std::array<u32, 2> codepoints{U'A', U'B'};
    const Font font =
        Font::LoadSdfFromMemory(GetDefaultFontData(), 24.0f, 3.0f, codepoints);
    REQUIRE(font.isSdf());
    REQUIRE(font.getGlyphs().size() == 2);
    REQUIRE(font.hasGlyph(U'A'));
    REQUIRE(font.hasGlyph(U'B'));

    REQUIRE_THROWS_AS(Font::LoadSdfFromMemory(std::span<const u8>{}),
                      FontError);
}

TEST_CASE("LoadBitmapFromMemory erzeugt einen Bitmap-Font", "[font]") {
    const std::array<u32, 3> codepoints{U'A', U'B', U'?'};
    const Font font =
        Font::LoadBitmapFromMemory(GetDefaultFontData(), 24.0f, codepoints);

    REQUIRE(font.isValid());
    REQUIRE_FALSE(font.isSdf());
    REQUIRE(font.getKind() == FontKind::Bitmap);
    REQUIRE(font.getEmSize() == Catch::Approx(24.0f));
    REQUIRE(font.getUnitsPerEm() == 2048u);
    REQUIRE(font.getGlyphs().size() == 3);
    REQUIRE(font.hasGlyph(U'A'));
    REQUIRE(font.getAtlas().getFormat() == ImageFormat::Gray);

    const Glyph* glyph = font.getGlyph(U'A');
    REQUIRE(glyph != nullptr);
    REQUIRE(glyph->atlas.width > 0.0f);

    REQUIRE_THROWS_AS(Font::LoadBitmapFromMemory(std::span<const u8>{}),
                      FontError);
}

TEST_CASE("Atlas-Schriften nutzen dieselbe EM-Skalierung wie MeshFont",
          "[font]") {
    constexpr f32 pixelSize = 15.0f;
    const Font2d mesh = Font2d::FromMemory(GetDefaultFontData());
    const f32 meshAscent = mesh.getAscent() * pixelSize;

    const Font bitmap = Font::LoadDefault();
    REQUIRE(bitmap.getUnitsPerEm() == 2048u);
    REQUIRE(bitmap.getEmSize() == Catch::Approx(64.0f));
    const f32 bitmapAscent =
        bitmap.getMetrics().ascent * (pixelSize / bitmap.getEmSize());
    REQUIRE(bitmapAscent == Catch::Approx(meshAscent).epsilon(0.001));

    const Font sdf = Font::LoadDefaultSdf(32.0f, 4.0f);
    REQUIRE(sdf.getEmSize() == Catch::Approx(32.0f));
    const f32 sdfAscent =
        sdf.getMetrics().ascent * (pixelSize / sdf.getEmSize());
    REQUIRE(sdfAscent == Catch::Approx(meshAscent).epsilon(0.001));

    REQUIRE(sdf.pixelSizeForLineHeight(pixelSize) ==
            Catch::Approx(pixelSize / (2384.0f / 2048.0f)).epsilon(0.001));
}

TEST_CASE("LoadDefault Kerning-Werte liegen in Atlaspixeln", "[font]") {
    const Font font = Font::LoadDefault();
    REQUIRE(font.isValid());

    // Die eingebettete Teilmenge hat keine klassische kern-Tabelle, daher sind
    // die Werte 0. Sobald welche vorhanden sind, muessen sie skaliert sein.
    for (u32 left = 32; left <= 126; ++left) {
        for (u32 right = 32; right <= 126; ++right) {
            const f32 kern = font.kerning(left, right);
            if (kern != 0.0f) {
                REQUIRE(std::abs(kern) < font.getMetrics().size);
            }
        }
    }
}
