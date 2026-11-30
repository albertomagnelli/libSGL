#include <catch_amalgamated.hpp>

#include <string>

#include <sgl/engine/Atlas.hpp>

using namespace sgl;
using namespace sgl::engine;

TEST_CASE("Atlas liest Frames im Objektformat", "[engine][atlas]") {
    const std::string json = R"({
  "frames": {
    "hero":  {"x": 0,  "y": 0, "w": 32, "h": 32},
    "enemy": {"frame": {"x": 32, "y": 0, "w": 16, "h": 24}, "pivot": {"x": 0.25, "y": 0.75}}
  }
})";

    const auto atlas = Atlas::LoadFromMemory(json);
    REQUIRE(atlas.has_value());
    REQUIRE(atlas->size() == 2);
    REQUIRE(atlas->contains("hero"));
    REQUIRE(atlas->contains("enemy"));
    REQUIRE_FALSE(atlas->contains("missing"));

    REQUIRE(atlas->getRegion("hero") == Rectangle{0.0f, 0.0f, 32.0f, 32.0f});
    REQUIRE(atlas->getRegion("enemy") == Rectangle{32.0f, 0.0f, 16.0f, 24.0f});
    REQUIRE(atlas->getRegion("missing").width == 0.0f);

    const AtlasFrame* frame = atlas->tryGetFrame("enemy");
    REQUIRE(frame != nullptr);
    REQUIRE(frame->pivot == vec2(0.25f, 0.75f));
    REQUIRE(frame->sourceSize == vec2(16.0f, 24.0f));
    REQUIRE(atlas->tryGetFrame("missing") == nullptr);

    const std::vector<std::string> names = atlas->frameNames();
    REQUIRE(names == std::vector<std::string>{"enemy", "hero"});
}

TEST_CASE("Atlas liest TexturePacker-Arrays", "[engine][atlas]") {
    const std::string json = R"({
  "frames": [
    {"filename": "hero.png", "frame": {"x": 0, "y": 0, "w": 16, "h": 16}},
    {"filename": "enemy.png", "frame": {"x": 16, "y": 0, "w": 8, "h": 8}}
  ]
})";

    const auto atlas = Atlas::LoadFromMemory(json);
    REQUIRE(atlas.has_value());
    REQUIRE(atlas->contains("hero.png"));
    REQUIRE(atlas->getRegion("enemy.png") == Rectangle{16.0f, 0.0f, 8.0f, 8.0f});
}

TEST_CASE("Atlas meldet ungueltiges JSON", "[engine][atlas]") {
    REQUIRE_FALSE(Atlas::LoadFromMemory("{}").has_value());
    REQUIRE_FALSE(Atlas::LoadFromMemory("not json").has_value());
    REQUIRE_FALSE(Atlas::LoadFromFile("/definitely/missing/atlas.json").has_value());
}

TEST_CASE("ComputeNinePatch erzeugt neun Slices", "[engine][atlas][ninepatch]") {
    AtlasFrame frame;
    frame.region = Rectangle{0.0f, 0.0f, 30.0f, 30.0f};

    const Rectangle destination{10.0f, 20.0f, 100.0f, 80.0f};
    const NinePatchMargins margins{10.0f, 10.0f, 10.0f, 10.0f};

    const auto slices = ComputeNinePatch(frame, destination, margins);
    REQUIRE(slices.size() == 9);

    REQUIRE(slices[0].source == Rectangle{0.0f, 0.0f, 10.0f, 10.0f});
    REQUIRE(slices[0].destination == Rectangle{10.0f, 20.0f, 10.0f, 10.0f});

    REQUIRE(slices[4].source == Rectangle{10.0f, 10.0f, 10.0f, 10.0f});
    REQUIRE(slices[4].destination == Rectangle{20.0f, 30.0f, 80.0f, 60.0f});

    REQUIRE(slices[8].source == Rectangle{20.0f, 20.0f, 10.0f, 10.0f});
    REQUIRE(slices[8].destination == Rectangle{100.0f, 90.0f, 10.0f, 10.0f});
}

TEST_CASE("ComputeNinePatch klemmt zu grosse Margins", "[engine][atlas][ninepatch]") {
    AtlasFrame frame;
    frame.region = Rectangle{0.0f, 0.0f, 20.0f, 20.0f};

    const Rectangle destination{0.0f, 0.0f, 10.0f, 10.0f};
    const NinePatchMargins margins{100.0f, 100.0f, 100.0f, 100.0f};

    const auto slices = ComputeNinePatch(frame, destination, margins);
    REQUIRE(slices[0].source.width == 20.0f);
    REQUIRE(slices[0].destination.width == 10.0f);
    REQUIRE(slices[4].source.width == 0.0f);
    REQUIRE(slices[4].destination.width == 0.0f);
}
