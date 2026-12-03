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
#include <sgl/Render2d.hpp>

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

TEST_CASE("Bitmap-Atlas in 64 px passt vollstaendig", "[font]") {
    const Font font =
        Font::LoadBitmapFromMemory(GetDefaultFontData(), 64.0f);
    REQUIRE(font.isValid());
    REQUIRE(font.getKind() == FontKind::Bitmap);
    REQUIRE(font.getGlyphs().size() > 100);
    REQUIRE(font.hasGlyph(U'A'));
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

TEST_CASE("Atlas-Schriften nutzen dieselbe EM-Skalierung wie Font3d",
          "[font]") {
    constexpr f32 pixelSize = 15.0f;
    const Font3d mesh = Font3d::FromMemory(GetDefaultFontData());
    const f32 meshAscent = mesh.getAscent() * pixelSize;

    const Font bitmap = Font::LoadDefault();
    REQUIRE(bitmap.getUnitsPerEm() == 2048u);
    REQUIRE(bitmap.getEmSize() == Catch::Approx(20.0f));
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

TEST_CASE("RecommendedSpread passt sich an emSize an", "[font]") {
    REQUIRE(RecommendedSpread(20.0f) == Catch::Approx(2.5f));
    REQUIRE(RecommendedSpread(32.0f) == Catch::Approx(4.0f));
    REQUIRE(RecommendedSpread(64.0f) == Catch::Approx(8.0f));
    REQUIRE(RecommendedSpread(256.0f) == Catch::Approx(16.0f));
}

TEST_CASE("SDF-Spread wird automatisch aus emSize gewaehlt", "[font]") {
    const std::array<u32, 1> codepoints{U'A'};
    const Font small =
        Font::LoadSdfFromMemory(GetDefaultFontData(), 32.0f, 0.0f, codepoints);
    REQUIRE(small.getSpread() == Catch::Approx(4.0f));

    const Font large =
        Font::LoadSdfFromMemory(GetDefaultFontData(), 64.0f, 0.0f, codepoints);
    REQUIRE(large.getSpread() == Catch::Approx(8.0f));
}

TEST_CASE("LoadDefaultMsdf erzeugt einen MSDF-Font", "[font]") {
    const std::array<u32, 3> codepoints{U'A', U'B', U'?'};
    const Font msdf =
        Font::LoadMsdfFromMemory(GetDefaultFontData(), 32.0f, 4.0f, codepoints);

    REQUIRE(msdf.isValid());
    REQUIRE(msdf.isMsdf());
    REQUIRE_FALSE(msdf.isSdf());
    REQUIRE(msdf.getKind() == FontKind::Msdf);
    REQUIRE(msdf.getAtlas().getFormat() == ImageFormat::Rgb);
    REQUIRE(msdf.getSpread() == Catch::Approx(4.0f));
    REQUIRE(msdf.getGlyphs().size() == 3);
    REQUIRE(msdf.hasGlyph(U'A'));

    const Glyph* glyph = msdf.getGlyph(U'A');
    REQUIRE(glyph != nullptr);
    REQUIRE(glyph->atlas.width > 0.0f);
    REQUIRE(glyph->atlas.height > 0.0f);

    const Image& atlas = msdf.getAtlas();
    bool varied = false;
    for (i32 y = 0; y < atlas.getHeight() && !varied; ++y) {
        for (i32 x = 0; x < atlas.getWidth(); ++x) {
            if (atlas.getChannel(x, y, 0) != atlas.getChannel(x, y, 1)) {
                varied = true;
                break;
            }
        }
    }
    REQUIRE(varied);

    // 'A' ist unten breiter als oben. Das prueft zugleich, dass die
    // MSDF-Zeilen nicht vertikal gespiegelt in den Atlas kopiert wurden.
    const auto inside = [&atlas](const i32 x, const i32 y) {
        const f32 r = static_cast<f32>(atlas.getChannel(x, y, 0)) / 255.0f;
        const f32 g = static_cast<f32>(atlas.getChannel(x, y, 1)) / 255.0f;
        const f32 b = static_cast<f32>(atlas.getChannel(x, y, 2)) / 255.0f;
        const f32 median =
            std::max(std::min(r, g), std::min(std::max(r, g), b));
        return median > 0.5f;
    };

    const i32 x0 = static_cast<i32>(glyph->atlas.x);
    const i32 y0 = static_cast<i32>(glyph->atlas.y);
    const i32 gw = static_cast<i32>(glyph->atlas.width);
    const i32 gh = static_cast<i32>(glyph->atlas.height);
    const auto rowInkWidth = [&](const i32 row) {
        auto count = 0;
        for (i32 x = 0; x < gw; ++x) {
            if (inside(x0 + x, y0 + row)) {
                ++count;
            }
        }
        return count;
    };

    i32 firstInk = -1;
    i32 lastInk = -1;
    for (i32 row = 0; row < gh; ++row) {
        if (rowInkWidth(row) > 0) {
            if (firstInk < 0) {
                firstInk = row;
            }
            lastInk = row;
        }
    }
    REQUIRE(firstInk >= 0);
    REQUIRE(lastInk > firstInk);

    const i32 span = lastInk - firstInk;
    const i32 topWidth = rowInkWidth(firstInk + span / 10);
    const i32 bottomWidth = rowInkWidth(firstInk + span * 9 / 10);
    REQUIRE(bottomWidth > topWidth);
}

TEST_CASE("MSDF und SDF platzieren Glyphen gleich", "[font]") {
    const std::array<u32, 1> codepoints{U'A'};
    const Font sdf =
        Font::LoadSdfFromMemory(GetDefaultFontData(), 32.0f, 4.0f, codepoints);
    const Font msdf =
        Font::LoadMsdfFromMemory(GetDefaultFontData(), 32.0f, 4.0f, codepoints);

    const Glyph* sdfGlyph = sdf.getGlyph(U'A');
    const Glyph* msdfGlyph = msdf.getGlyph(U'A');
    REQUIRE(sdfGlyph != nullptr);
    REQUIRE(msdfGlyph != nullptr);

    REQUIRE(msdfGlyph->advance == Catch::Approx(sdfGlyph->advance));
    REQUIRE(msdfGlyph->bearing.x ==
            Catch::Approx(sdfGlyph->bearing.x).margin(1.5f));
    REQUIRE(msdfGlyph->bearing.y ==
            Catch::Approx(sdfGlyph->bearing.y).margin(1.5f));
    REQUIRE(std::abs(msdfGlyph->atlas.width - sdfGlyph->atlas.width) <= 2.0f);
    REQUIRE(std::abs(msdfGlyph->atlas.height - sdfGlyph->atlas.height) <= 2.0f);
}

TEST_CASE("Binäre Atlas-Schriften lassen sich speichern und laden",
          "[font][binary]") {
    const std::array<u32, 4> codepoints{U'A', U'B', U'Ä', U' '};
    const std::filesystem::path directory =
        std::filesystem::temp_directory_path() / "sgl-font-binary-test";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);

    struct Variant {
        const char* name;
        Font font;
    };
    std::array<Variant, 3> variants{
        Variant{"bitmap", Font::LoadBitmapFromMemory(GetDefaultFontData(),
                                                     24.0f, codepoints)},
        Variant{"sdf", Font::LoadSdfFromMemory(GetDefaultFontData(), 32.0f,
                                               4.0f, codepoints)},
        Variant{"msdf", Font::LoadMsdfFromMemory(GetDefaultFontData(), 32.0f,
                                                 4.0f, codepoints)},
    };

    for (const Variant& variant : variants) {
        REQUIRE(variant.font.isValid());
        const std::filesystem::path file =
            directory / (std::string(variant.name) + ".sglfont");
        variant.font.saveBinary(file, "Test Family");
        REQUIRE(std::filesystem::exists(file));
        REQUIRE_FALSE(std::filesystem::exists(
            directory / (std::string(variant.name) + ".png")));

        const Font loaded = Font::Load(file);
        REQUIRE(loaded.isValid());
        REQUIRE(loaded.getKind() == variant.font.getKind());
        REQUIRE(loaded.getGlyphs().size() == variant.font.getGlyphs().size());
        REQUIRE(loaded.getUnitsPerEm() == variant.font.getUnitsPerEm());
        REQUIRE(loaded.getSpread() ==
                Catch::Approx(variant.font.getSpread()));
        REQUIRE(loaded.getMetrics().size ==
                Catch::Approx(variant.font.getMetrics().size));
        REQUIRE(loaded.getMetrics().ascent ==
                Catch::Approx(variant.font.getMetrics().ascent));
        REQUIRE(loaded.getMetrics().descent ==
                Catch::Approx(variant.font.getMetrics().descent));
        REQUIRE(loaded.getMetrics().lineHeight ==
                Catch::Approx(variant.font.getMetrics().lineHeight));
        REQUIRE(loaded.getAtlas().getFormat() ==
                variant.font.getAtlas().getFormat());
        REQUIRE(loaded.getAtlas().getByteSize() ==
                variant.font.getAtlas().getByteSize());

        for (const Glyph& glyph : variant.font.getGlyphs()) {
            const Glyph* other = loaded.getGlyph(glyph.codepoint);
            REQUIRE(other != nullptr);
            REQUIRE(other->atlas.x == Catch::Approx(glyph.atlas.x));
            REQUIRE(other->atlas.y == Catch::Approx(glyph.atlas.y));
            REQUIRE(other->atlas.width == Catch::Approx(glyph.atlas.width));
            REQUIRE(other->atlas.height == Catch::Approx(glyph.atlas.height));
            REQUIRE(other->bearing.x == Catch::Approx(glyph.bearing.x));
            REQUIRE(other->bearing.y == Catch::Approx(glyph.bearing.y));
            REQUIRE(other->advance == Catch::Approx(glyph.advance));
        }
    }

    std::filesystem::remove_all(directory);
}

TEST_CASE("Font meldet Mesh-Schriften als falschen Loader", "[font][binary]") {
    const std::array<u32, 2> codepoints{U'A', U'B'};
    const Font3d font = Font3d::FromMemory(GetDefaultFontData());

    const std::filesystem::path directory =
        std::filesystem::temp_directory_path() / "sgl-font-mesh-loader-test";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    const std::filesystem::path file = directory / "mesh.sglfont";

    font.saveBinary(file, 0.1f, MeshQuality::Low, codepoints);
    REQUIRE_THROWS_AS(Font::Load(file), FontError);

    std::filesystem::remove_all(directory);
}

TEST_CASE("MSDF-Font laesst sich speichern und wieder laden", "[font]") {
    const std::array<u32, 2> codepoints{U'A', U'B'};
    const Font msdf =
        Font::LoadMsdfFromMemory(GetDefaultFontData(), 24.0f, 3.0f, codepoints);

    const std::filesystem::path directory =
        std::filesystem::temp_directory_path() / "sgl-font-msdf-test";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    const std::filesystem::path file = directory / "msdf.font";

    msdf.save(file);
    const Font loaded = Font::Load(file);
    REQUIRE(loaded.isMsdf());
    REQUIRE(loaded.getKind() == FontKind::Msdf);
    REQUIRE(loaded.getGlyphs().size() == msdf.getGlyphs().size());
    REQUIRE(loaded.getSpread() == Catch::Approx(msdf.getSpread()));

    std::filesystem::remove_all(directory);
}

TEST_CASE("Text-Pixel-Snapping ist opt-in", "[font]") {
    SetTextPixelSnap(false);
    REQUIRE_FALSE(IsTextPixelSnap());
    SetTextPixelSnap(true);
    REQUIRE(IsTextPixelSnap());
    SetTextPixelSnap(false);
    REQUIRE_FALSE(IsTextPixelSnap());
}

TEST_CASE("GPOS-Kerning wird aus Systemschriften gelesen", "[font][kerning]") {
    const std::filesystem::path path = FindSystemFont();
    if (path.empty()) {
        SKIP("Keine Systemschrift gefunden.");
    }

    const Font font = Font::LoadSdf(path, 32.0f);
    bool found = false;
    for (u32 left = U'A'; left <= U'Z' && !found; ++left) {
        for (u32 right = U'A'; right <= U'Z'; ++right) {
            if (font.kerning(left, right) != 0.0f) {
                found = true;
                break;
            }
        }
    }
    REQUIRE(found);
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
