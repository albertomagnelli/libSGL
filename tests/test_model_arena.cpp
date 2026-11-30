#include <catch_amalgamated.hpp>

#include <string>
#include <vector>

#include <sgl/Model.hpp>

using namespace sgl;

TEST_CASE("Model und Mesh nutzen eine PMR-Arena", "[model][pmr]") {
    Model model;
    REQUIRE(model.getArena() != nullptr);

    Mesh mesh(model.getArena());
    mesh.getVertices().push_back(MeshVertex{});
    mesh.getIndices().push_back(0);
    REQUIRE(mesh.getVertices().get_allocator().resource() == model.getArena()->resource());
    REQUIRE(mesh.getIndices().get_allocator().resource() == model.getArena()->resource());
}

TEST_CASE("ModelIO nutzt die Arena fuer geladene Meshes", "[model][pmr]") {
    const std::string obj = R"(o triangle
v 0 0 0
v 1 0 0
v 0 1 0
f 1 2 3
)";
    const std::vector<u8> bytes(obj.begin(), obj.end());

    const auto loaded = ModelIO::LoadFromMemory(bytes);
    REQUIRE(loaded.has_value());
    REQUIRE(loaded->getArena() != nullptr);
    REQUIRE_FALSE(loaded->getMeshes().empty());

    const Mesh& mesh = loaded->getMeshes().front();
    REQUIRE(mesh.getVertices().get_allocator().resource() == loaded->getArena()->resource());
    REQUIRE(mesh.getIndices().get_allocator().resource() == loaded->getArena()->resource());
}
