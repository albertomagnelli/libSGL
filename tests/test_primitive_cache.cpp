#include <catch_amalgamated.hpp>

#include <sgl/Model.hpp>

#include "gl/Primitives3d.hpp"

using namespace sgl;

TEST_CASE("PrimitiveCache3d liefert stabile Meshes je Schluessel",
          "[render3d][primitivecache]") {
    const detail::PrimitiveKey cubeKey{detail::PrimitiveType::Cube, 0u, 0u, 0u, 0u};
    const detail::PrimitiveKey sphereKey{detail::PrimitiveType::Sphere, 16u, 8u, 0u, 0u};
    const detail::PrimitiveKey otherSphereKey{detail::PrimitiveType::Sphere, 32u, 16u, 0u, 0u};

    const Mesh& cubeA = detail::GetPrimitiveMesh(cubeKey);
    const Mesh& cubeB = detail::GetPrimitiveMesh(cubeKey);
    const Mesh& sphereA = detail::GetPrimitiveMesh(sphereKey);
    const Mesh& sphereB = detail::GetPrimitiveMesh(sphereKey);
    const Mesh& sphereC = detail::GetPrimitiveMesh(otherSphereKey);

    CHECK(&cubeA == &cubeB);
    CHECK(&sphereA == &sphereB);
    CHECK(&sphereA != &sphereC);
    CHECK(&cubeA != &sphereA);

    CHECK_FALSE(cubeA.getVertices().empty());
    CHECK_FALSE(cubeA.getIndices().empty());
    CHECK_FALSE(sphereA.getVertices().empty());
    CHECK_FALSE(sphereA.getIndices().empty());
    CHECK(sphereC.getVertices().size() > sphereA.getVertices().size());
}
