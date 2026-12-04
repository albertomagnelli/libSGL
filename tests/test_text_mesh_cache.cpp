#include <catch_amalgamated.hpp>

#include <memory>
#include <string_view>

#include <sgl/DefaultFont.hpp>
#include <sgl/Model.hpp>
#include <sgl/Render3d.hpp>

using namespace sgl;

TEST_CASE("TextMeshCache3d cached BuildTextMesh-Meshes", "[render3d][textmesh][cache]") {
    const Font3d font = Font3d::FromMemory(GetDefaultFontData());
    REQUIRE(font.isValid());

    TextMeshCache3d cache;

    const Mesh& first = cache.getOrCreate(font, "Hello", 1.0f, 0.2f, MeshQuality::Low);
    const Mesh& again = cache.getOrCreate(font, "Hello", 1.0f, 0.2f, MeshQuality::Low);
    const Mesh& other = cache.getOrCreate(font, "World", 1.0f, 0.2f, MeshQuality::Low);

    CHECK(cache.size() == 2u);
    CHECK(&first == &again);
    CHECK(&first != &other);
    CHECK_FALSE(first.getIndices().empty());
    CHECK_FALSE(other.getIndices().empty());

    const Mesh& quality = cache.getOrCreate(font, "Hello", 1.0f, 0.2f, MeshQuality::High);
    CHECK(cache.size() == 3u);
    CHECK(&quality != &first);

    const std::shared_ptr<Mesh> shared = cache.getShared(font, "Hello", 1.0f, 0.2f,
                                                          MeshQuality::Low);
    CHECK(shared.get() == &first);
    CHECK(cache.size() == 3u);

    cache.clear();
    CHECK(cache.size() == 0u);
}
