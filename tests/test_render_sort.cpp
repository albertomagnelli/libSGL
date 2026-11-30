#include <catch_amalgamated.hpp>

#include <cstddef>
#include <vector>

#include <sgl/engine/RenderSort.hpp>

using namespace sgl::engine;

TEST_CASE("2D-Sortierung ordnet nach sortingOrder und dann Y", "[engine][rendersort]") {
    const std::vector<SpriteSortKey> keys = {
        {1, 10.0f}, {0, 20.0f}, {0, 5.0f}, {1, 3.0f}, {0, 5.0f},
    };

    const std::vector<std::size_t> order = SortSpriteIndices(keys);
    REQUIRE(order == std::vector<std::size_t>{2, 4, 1, 3, 0});
}

TEST_CASE("3D-Sortierung: opak front-to-back, transparent back-to-front", "[engine][rendersort]") {
    const std::vector<MeshSortKey> keys = {
        {false, -5.0f}, // 0: opak, weit
        {true, -2.0f},  // 1: transparent, nah
        {false, -1.0f}, // 2: opak, nah
        {true, -10.0f}, // 3: transparent, weit
        {false, -3.0f}, // 4: opak, mittel
    };

    const std::vector<std::size_t> order = SortMeshIndices(keys);
    REQUIRE(order == std::vector<std::size_t>{2, 4, 0, 3, 1});
}

TEST_CASE("Sortierung ist stabil bei gleichen Schluesseln", "[engine][rendersort]") {
    const std::vector<SpriteSortKey> keys = {
        {0, 1.0f}, {0, 1.0f}, {0, 1.0f},
    };

    const std::vector<std::size_t> order = SortSpriteIndices(keys);
    REQUIRE(order == std::vector<std::size_t>{0, 1, 2});

    const std::vector<MeshSortKey> meshKeys = {
        {false, -2.0f}, {false, -2.0f}, {true, -2.0f}, {true, -2.0f},
    };

    const std::vector<std::size_t> meshOrder = SortMeshIndices(meshKeys);
    REQUIRE(meshOrder == std::vector<std::size_t>{0, 1, 2, 3});
}

TEST_CASE("Leere Eingaben liefern leere Reihenfolgen", "[engine][rendersort]") {
    REQUIRE(SortSpriteIndices({}).empty());
    REQUIRE(SortMeshIndices({}).empty());
}
