#include <catch_amalgamated.hpp>

#include <memory>

#include <sgl/engine/ExtractSystem.hpp>
#include <sgl/engine/RenderSystem.hpp>
#include <sgl/scene/Scene.hpp>

using namespace sgl;

namespace {

scene::Transform MakeTransform(vec3 position) {
    scene::Transform transform;
    transform.position = position;
    return transform;
}

}  // namespace

TEST_CASE("GetPrimitiveMesh3d liefert stabile Primitive-Meshes", "[render3d][primitive]") {
    const Mesh& cubeA = GetPrimitiveMesh3d(PrimitiveKind3d::Cube);
    const Mesh& cubeB = GetPrimitiveMesh3d(PrimitiveKind3d::Cube);
    const Mesh& sphereA = GetPrimitiveMesh3d(PrimitiveKind3d::Sphere, 16u, 8u);
    const Mesh& sphereB = GetPrimitiveMesh3d(PrimitiveKind3d::Sphere, 16u, 8u);
    const Mesh& sphereDefault = GetPrimitiveMesh3d(PrimitiveKind3d::Sphere);
    const Mesh& cylinder = GetPrimitiveMesh3d(PrimitiveKind3d::Cylinder, 8u);

    CHECK(&cubeA == &cubeB);
    CHECK(&sphereA == &sphereB);
    CHECK(&sphereA != &sphereDefault);
    CHECK(&cubeA != &sphereA);
    CHECK(&cubeA != &cylinder);

    CHECK_FALSE(cubeA.getVertices().empty());
    CHECK_FALSE(cubeA.getIndices().empty());
    CHECK(sphereDefault.getVertices().size() > sphereA.getVertices().size());
}

TEST_CASE("ExtractSystem uebersetzt PrimitiveRenderer in Instanzrecords",
          "[engine][extract][primitive]") {
    scene::Scene scene("PrimitiveExtract");
    engine::ExtractSystem extract;

    auto material = std::make_shared<Material>();

    auto staticEntity = scene.createEntity("StaticCube");
    staticEntity.set<scene::Transform>(MakeTransform({0.0f, 0.0f, 0.0f}));
    staticEntity.set<engine::PrimitiveRenderer>(engine::PrimitiveRenderer{
        .kind = PrimitiveKind3d::Cube,
        .material = material,
    });
    staticEntity.add<engine::StaticRender>();

    auto dynamicEntity = scene.createEntity("DynamicSphere");
    dynamicEntity.set<scene::Transform>(MakeTransform({2.0f, 0.0f, 0.0f}));
    dynamicEntity.set<engine::PrimitiveRenderer>(engine::PrimitiveRenderer{
        .kind = PrimitiveKind3d::Sphere,
        .arg0 = 12u,
        .arg1 = 6u,
        .material = material,
    });
    dynamicEntity.add<engine::DynamicRender>();

    extract.onExtract(scene);

    CHECK(extract.staticCount() == 1u);
    CHECK(extract.dynamicCount() == 1u);
    REQUIRE_FALSE(extract.staticRecords().empty());
    CHECK(extract.staticRecords()[0].mesh == &GetPrimitiveMesh3d(PrimitiveKind3d::Cube));
    CHECK(extract.staticRecords()[0].material == material.get());
    CHECK(extract.staticRecords()[0].slot != engine::kInvalidRenderSlot);
    CHECK(extract.groupCount() >= 2u);

    const u64 revision = extract.staticRevision();

    extract.onExtract(scene);
    CHECK(extract.staticRevision() == revision);

    dynamicEntity.set<scene::Transform>(MakeTransform({3.0f, 0.0f, 0.0f}));
    extract.onExtract(scene);
    CHECK(extract.staticRevision() == revision);

    staticEntity.set<scene::Transform>(MakeTransform({1.0f, 0.0f, 0.0f}));
    extract.onExtract(scene);
    CHECK(extract.staticRevision() == revision + 1u);
}

TEST_CASE("RenderSystem zeichnet PrimitiveRenderer als statische und dynamische Instanz",
          "[engine][rendersystem][primitive]") {
    scene::Scene scene("PrimitiveRender");
    engine::FrameGraph graph;
    engine::RenderSystem renderSystem;

    auto material = std::make_shared<Material>();

    auto staticEntity = scene.createEntity("StaticCube");
    staticEntity.set<scene::Transform>(MakeTransform({0.0f, 0.0f, 0.0f}));
    staticEntity.set<engine::PrimitiveRenderer>(engine::PrimitiveRenderer{
        .kind = PrimitiveKind3d::Cube,
        .material = material,
    });
    staticEntity.add<engine::StaticRender>();

    auto dynamicEntity = scene.createEntity("DynamicSphere");
    dynamicEntity.set<scene::Transform>(MakeTransform({2.0f, 0.0f, 0.0f}));
    dynamicEntity.set<engine::PrimitiveRenderer>(engine::PrimitiveRenderer{
        .kind = PrimitiveKind3d::Sphere,
        .arg0 = 12u,
        .arg1 = 6u,
        .material = material,
    });
    dynamicEntity.add<engine::DynamicRender>();

    renderSystem.onRender(scene, graph);

    CHECK(renderSystem.staticMeshCount() == 1u);
    CHECK(renderSystem.dynamicMeshCount() == 1u);
    CHECK(renderSystem.staticBatch3d().getInstanceCount() == 1u);
    CHECK(renderSystem.getBatch3d().getInstanceCount() == 1u);
    CHECK(renderSystem.staticBatchRebuilds() == 1u);

    renderSystem.onRender(scene, graph);
    CHECK(renderSystem.staticBatchRebuilds() == 1u);
    CHECK(renderSystem.staticBatch3d().getInstanceCount() == 1u);
}
