#include <catch_amalgamated.hpp>

#include <sgl/graphics.hpp>

using namespace sgl;

TEST_CASE("graphics.hpp stellt Render- und Asset-API bereit", "[umbrella][graphics]") {
    const Render3dSettings settings;
    (void)settings;
    const Camera3d camera;
    REQUIRE(camera.fovYDegrees > 0.0f);
    REQUIRE(WHITE.r == 255);
    const Rectangle rectangle{0.0f, 0.0f, 4.0f, 4.0f};
    REQUIRE_FALSE(rectangle.isEmpty());
    const ShaderBackground background;
    REQUIRE_FALSE(background.isValid());
}
