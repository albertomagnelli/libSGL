#include <catch_amalgamated.hpp>

#include <memory>
#include <vector>

#include <sgl/engine/RenderSystem.hpp>
#include <sgl/scene/Scene.hpp>

using namespace sgl;

namespace {

std::shared_ptr<Mesh> MakeMesh(std::string name) {
    auto mesh = std::make_shared<Mesh>();
    mesh->setName(std::move(name));

    std::vector<MeshVertex> vertices;
    vertices.reserve(3);

    MeshVertex a;
    a.setPosition(vec3(-0.5f, -0.5f, 0.0f));
    a.setNormal(vec3(0.0f, 0.0f, 1.0f));
    vertices.push_back(a);

    MeshVertex b;
    b.setPosition(vec3(0.5f, -0.5f, 0.0f));
    b.setNormal(vec3(0.0f, 0.0f, 1.0f));
    vertices.push_back(b);

    MeshVertex c;
    c.setPosition(vec3(0.0f, 0.5f, 0.0f));
    c.setNormal(vec3(0.0f, 0.0f, 1.0f));
    vertices.push_back(c);

    mesh->setVertices(std::move(vertices));
    mesh->setIndices(std::vector<u32>{0u, 1u, 2u});
    return mesh;
}

scene::Transform MakeTransform(vec3 position) {
    scene::Transform transform;
    transform.position = position;
    return transform;
}

}  // namespace

TEST_CASE("RenderSystem trennt statische und dynamische Mesh-Instanzen",
          "[engine][rendersystem][ecs]") {
    scene::Scene scene("RenderSystemStatic");
    engine::FrameGraph graph;
    engine::RenderSystem renderSystem;

    auto mesh = MakeMesh("test_mesh");

    auto staticEntity = scene.createEntity("Static");
    staticEntity.set<scene::Transform>(MakeTransform({0.0f, 0.0f, 0.0f}));
    staticEntity.set<engine::MeshRenderer>(engine::MeshRenderer{.mesh = mesh});
    staticEntity.add<engine::StaticRender>();

    auto dynamicEntity = scene.createEntity("Dynamic");
    dynamicEntity.set<scene::Transform>(MakeTransform({1.0f, 0.0f, 0.0f}));
    dynamicEntity.set<engine::MeshRenderer>(engine::MeshRenderer{.mesh = mesh});
    dynamicEntity.add<engine::DynamicRender>();

    renderSystem.onRender(scene, graph);

    CHECK(renderSystem.staticMeshCount() == 1u);
    CHECK(renderSystem.dynamicMeshCount() == 1u);
    CHECK(renderSystem.staticBatch3d().getInstanceCount() == 1u);
    CHECK(renderSystem.getBatch3d().getInstanceCount() == 1u);
}

TEST_CASE("RenderSystem nutzt RenderDirty fuer statische Aenderungen",
          "[engine][rendersystem][dirty]") {
    scene::Scene scene("RenderSystemDirty");
    engine::FrameGraph graph;
    engine::RenderSystem renderSystem;

    auto mesh = MakeMesh("dirty_mesh");

    auto staticEntity = scene.createEntity("Static");
    staticEntity.set<scene::Transform>(MakeTransform({0.0f, 0.0f, 0.0f}));
    staticEntity.set<engine::MeshRenderer>(engine::MeshRenderer{.mesh = mesh});
    staticEntity.add<engine::StaticRender>();

    renderSystem.onRender(scene, graph);
    CHECK_FALSE(staticEntity.has<engine::RenderDirty>());

    staticEntity.set<scene::Transform>(MakeTransform({2.0f, 0.0f, 0.0f}));
    CHECK(staticEntity.has<engine::RenderDirty>());

    renderSystem.onRender(scene, graph);
    CHECK_FALSE(staticEntity.has<engine::RenderDirty>());
    CHECK(renderSystem.staticMeshCount() == 1u);
    CHECK(renderSystem.staticBatch3d().getInstanceCount() == 1u);
    CHECK(renderSystem.getBatch3d().getInstanceCount() == 0u);
}

TEST_CASE("RenderSystem haelt den statischen 3D-Batch ohne Aenderung",
          "[engine][rendersystem][staticbatch3d]") {
    scene::Scene scene("RenderSystemStaticBatch");
    engine::FrameGraph graph;
    engine::RenderSystem renderSystem;

    auto mesh = MakeMesh("static_batch_mesh");

    auto staticEntity = scene.createEntity("Static");
    staticEntity.set<scene::Transform>(MakeTransform({0.0f, 0.0f, 0.0f}));
    staticEntity.set<engine::MeshRenderer>(engine::MeshRenderer{.mesh = mesh});
    staticEntity.add<engine::StaticRender>();

    auto dynamicEntity = scene.createEntity("Dynamic");
    dynamicEntity.set<scene::Transform>(MakeTransform({3.0f, 0.0f, 0.0f}));
    dynamicEntity.set<engine::MeshRenderer>(engine::MeshRenderer{.mesh = mesh});
    dynamicEntity.add<engine::DynamicRender>();

    renderSystem.onRender(scene, graph);
    CHECK(renderSystem.staticBatchRebuilds() == 1u);
    CHECK(renderSystem.staticBatch3d().getInstanceCount() == 1u);

    renderSystem.onRender(scene, graph);
    CHECK(renderSystem.staticBatchRebuilds() == 1u);
    CHECK(renderSystem.staticBatch3d().getInstanceCount() == 1u);
    CHECK(renderSystem.getBatch3d().getInstanceCount() == 1u);

    dynamicEntity.set<scene::Transform>(MakeTransform({4.0f, 0.0f, 0.0f}));
    renderSystem.onRender(scene, graph);
    CHECK(renderSystem.staticBatchRebuilds() == 1u);

    staticEntity.set<scene::Transform>(MakeTransform({1.0f, 0.0f, 0.0f}));
    renderSystem.onRender(scene, graph);
    CHECK(renderSystem.staticBatchRebuilds() == 2u);
    CHECK(renderSystem.staticBatch3d().getInstanceCount() == 1u);
}
