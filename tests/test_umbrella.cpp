#include <catch_amalgamated.hpp>

#include <sgl/core.hpp>

using namespace sgl;

TEST_CASE("core.hpp stellt Fenster-, Input- und Zeit-API bereit", "[umbrella][core]") {
    const WindowHints hints;
    REQUIRE(hints.width > 0);
    REQUIRE(Key::Space != Key::Unknown);
    REQUIRE(GetTime() >= 0.0);
    REQUIRE(sgl::Color{1, 2, 3, 4}.r == 1);
}
