#include <catch_amalgamated.hpp>

#include <sgl/AssetRegistry.hpp>

using namespace sgl;

TEST_CASE("AssetRegistry vergibt stabile Handles mit Generation",
          "[assets][registry]") {
    AssetRegistry registry;

    const AssetId first = registry.add("mesh:first");
    const AssetId second = registry.add("mesh:second");

    REQUIRE(first.isValid());
    REQUIRE(second.isValid());
    REQUIRE(first != second);
    REQUIRE(registry.size() == 2u);
    REQUIRE(registry.contains(first));
    REQUIRE(registry.name(first) == "mesh:first");

    REQUIRE(registry.remove(first));
    CHECK_FALSE(registry.contains(first));
    CHECK(registry.size() == 1u);

    // Der alte Handle bleibt ungültig, auch wenn der Slot wiederverwendet wird.
    const AssetId reused = registry.add("mesh:reused");
    CHECK(reused.index == first.index);
    CHECK_FALSE(reused == first);
    CHECK(reused.generation != first.generation);
    CHECK(registry.contains(reused));
    CHECK(registry.name(reused) == "mesh:reused");
}

TEST_CASE("AssetHandle ist typgetrennt, aber kopierbar", "[assets][registry]") {
    AssetRegistry registry;

    const AssetId meshId = registry.add("mesh");
    AssetHandle<int> mesh{meshId};
    AssetHandle<int> copy = mesh;

    CHECK(copy.isValid());
    CHECK(copy == mesh);

    AssetHandle<float> material{registry.add("material")};
    CHECK_FALSE(material.id == copy.id);

    REQUIRE(registry.remove(meshId));
    CHECK(mesh.id.isValid());
    CHECK_FALSE(registry.contains(mesh.id));
}
