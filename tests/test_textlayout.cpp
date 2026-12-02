#include <catch_amalgamated.hpp>

#include <sgl/TextLayout.hpp>

using namespace sgl;

TEST_CASE("TextLayout bricht Text an der maximalen Breite um", "[textlayout]") {
    const Font font = Font::LoadDefaultSdf();

    TextLayoutOptions options;
    options.maxWidth = 120.0f;

    const TextLayoutResult layout = LayoutText(
        font, "Dies ist ein etwas laengerer Beispieltext fuer den Umbruch.", 20.0f, options);

    REQUIRE(layout.lines.size() > 1);
    REQUIRE(layout.height > 0.0f);
    for (const TextLine& line : layout.lines) {
        REQUIRE(line.width <= Catch::Approx(options.maxWidth).margin(0.5f));
    }
}

TEST_CASE("TextLayout erhaelt explizite Zeilen und ausrichtung", "[textlayout]") {
    const Font font = Font::LoadDefaultSdf();

    TextLayoutOptions options;
    options.maxWidth = 200.0f;
    options.align = TextAlign::Center;

    const TextLayoutResult layout = LayoutText(font, "links\nrechts", 18.0f, options);
    REQUIRE(layout.lines.size() == 2);
    REQUIRE(layout.lines[0].text == "links");
    REQUIRE(layout.lines[1].text == "rechts");
    REQUIRE(layout.lines[0].offset.x > 0.0f);
    REQUIRE(layout.lines[1].offset.x > 0.0f);
}

TEST_CASE("TextLayout bricht ueberlange Einzelwoerter hart um", "[textlayout]") {
    const Font font = Font::LoadDefaultSdf();

    TextLayoutOptions options;
    options.maxWidth = 60.0f;
    const TextLayoutResult layout =
        LayoutText(font, "Superkalifragilistischexpialigetisch", 22.0f, options);

    REQUIRE(layout.lines.size() > 1);
    for (const TextLine& line : layout.lines) {
        REQUIRE_FALSE(line.text.empty());
        REQUIRE(line.width <= Catch::Approx(options.maxWidth).margin(0.5f));
    }
}

TEST_CASE("TextLayout respektiert lineSpacing", "[textlayout]") {
    const Font font = Font::LoadDefaultSdf();

    TextLayoutOptions options;
    options.lineSpacing = 2.0f;
    const TextLayoutResult layout = LayoutText(font, "eins\nzwei\ndrei", 20.0f, options);

    REQUIRE(layout.lines.size() == 3);
    const f32 lineHeight =
        font.getMetrics().lineHeight * (20.0f / font.getMetrics().size);
    REQUIRE(layout.lineHeight == Catch::Approx(lineHeight * 2.0f).margin(0.01f));
    REQUIRE(layout.lines[1].offset.y == Catch::Approx(layout.lineHeight).margin(0.01f));
}
