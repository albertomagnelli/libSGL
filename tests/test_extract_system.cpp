#include <catch_amalgamated.hpp>

#include <memory>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

#include <sgl/engine/ExtractSystem.hpp>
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

TEST_CASE("ExtractSystem erzeugt statische und dynamische Instanzrecords",
          "[engine][extract][ecs]") {
    scene::Scene scene("ExtractStaticDynamic");
    engine::ExtractSystem extract;

    auto mesh = MakeMesh("extract_mesh");

    auto staticEntity = scene.createEntity("Static");
    staticEntity.set<scene::Transform>(MakeTransform({0.0f, 0.0f, 0.0f}));
    staticEntity.set<engine::MeshRenderer>(engine::MeshRenderer{.mesh = mesh});
    staticEntity.add<engine::StaticRender>();

    auto dynamicEntity = scene.createEntity("Dynamic");
    dynamicEntity.set<scene::Transform>(MakeTransform({1.0f, 0.0f, 0.0f}));
    dynamicEntity.set<engine::MeshRenderer>(engine::MeshRenderer{.mesh = mesh});
    dynamicEntity.add<engine::DynamicRender>();

    scene.updateTransforms();
    extract.onExtract(scene);

    CHECK(extract.staticCount() == 1u);
    CHECK(extract.dynamicCount() == 1u);
    CHECK(extract.groupCount() == 1u);
    CHECK(extract.drawGroups()[0].instanceCount == 2u);
    CHECK(extract.slotAllocator().allocatedCount() == 2u);

    const auto* staticInstance = staticEntity.try_get<engine::RenderInstance>();
    const auto* dynamicInstance = dynamicEntity.try_get<engine::RenderInstance>();
    REQUIRE(staticInstance != nullptr);
    REQUIRE(dynamicInstance != nullptr);
    CHECK(staticInstance->slot != engine::kInvalidRenderSlot);
    CHECK(dynamicInstance->slot != engine::kInvalidRenderSlot);
    CHECK(staticInstance->slot != dynamicInstance->slot);
}

TEST_CASE("ExtractSystem rebuildet statische Instanzen nur bei RenderDirty",
          "[engine][extract][dirty]") {
    scene::Scene scene("ExtractDirty");
    engine::ExtractSystem extract;

    auto mesh = MakeMesh("extract_dirty_mesh");

    auto staticEntity = scene.createEntity("Static");
    staticEntity.set<scene::Transform>(MakeTransform({0.0f, 0.0f, 0.0f}));
    staticEntity.set<engine::MeshRenderer>(engine::MeshRenderer{.mesh = mesh});
    staticEntity.add<engine::StaticRender>();

    scene.updateTransforms();
    extract.onExtract(scene);

    REQUIRE(extract.staticCount() == 1u);
    CHECK(extract.staticRecords()[0].transform[3].x == Catch::Approx(0.0f));
    CHECK_FALSE(staticEntity.has<engine::RenderDirty>());

    staticEntity.set<scene::Transform>(MakeTransform({2.0f, 0.0f, 0.0f}));
    CHECK(staticEntity.has<engine::RenderDirty>());

    scene.updateTransforms();
    extract.onExtract(scene);

    CHECK_FALSE(staticEntity.has<engine::RenderDirty>());
    REQUIRE(extract.staticCount() == 1u);
    CHECK(extract.staticRecords()[0].transform[3].x == Catch::Approx(2.0f));
}

TEST_CASE("ExtractSystem gibt Instanz-Slots bei Entity-Zerstoerung frei",
          "[engine][extract][slots]") {
    scene::Scene scene("ExtractSlots");
    engine::ExtractSystem extract;

    auto mesh = MakeMesh("extract_slot_mesh");

    auto entity = scene.createEntity("Temporary");
    entity.set<scene::Transform>(MakeTransform({0.0f, 0.0f, 0.0f}));
    entity.set<engine::MeshRenderer>(engine::MeshRenderer{.mesh = mesh});
    entity.add<engine::DynamicRender>();

    scene.updateTransforms();
    extract.onExtract(scene);

    const auto* instance = entity.try_get<engine::RenderInstance>();
    REQUIRE(instance != nullptr);
    const u32 slot = instance->slot;
    CHECK(extract.slotAllocator().isAllocated(slot));
    CHECK(extract.slotAllocator().allocatedCount() == 1u);

    scene.destroyEntity(entity);
    CHECK_FALSE(extract.slotAllocator().isAllocated(slot));
    CHECK(extract.slotAllocator().allocatedCount() == 0u);
    CHECK(extract.slotAllocator().freeCount() == 1u);

    auto reused = scene.createEntity("Reused");
    reused.set<scene::Transform>(MakeTransform({1.0f, 0.0f, 0.0f}));
    reused.set<engine::MeshRenderer>(engine::MeshRenderer{.mesh = mesh});
    reused.add<engine::DynamicRender>();

    scene.updateTransforms();
    extract.onExtract(scene);

    const auto* reusedInstance = reused.try_get<engine::RenderInstance>();
    REQUIRE(reusedInstance != nullptr);
    CHECK(reusedInstance->slot == slot);
    CHECK(extract.slotAllocator().highWatermark() == 1u);
    CHECK(extract.slotAllocator().allocatedCount() == 1u);
}

TEST_CASE("ExtractSystem vergibt stabile AssetIds fuer Mesh und Material",
          "[engine][extract][assetids]") {
    scene::Scene scene("ExtractAssetIds");
    engine::ExtractSystem extract;

    auto sharedMesh = MakeMesh("shared_mesh");
    auto otherMesh = MakeMesh("other_mesh");
    auto material = std::make_shared<Material>();

    auto firstEntity = scene.createEntity("First");
    firstEntity.set<scene::Transform>(MakeTransform({0.0f, 0.0f, 0.0f}));
    firstEntity.set<engine::MeshRenderer>(engine::MeshRenderer{.mesh = sharedMesh, .material = material});
    firstEntity.add<engine::StaticRender>();

    auto secondEntity = scene.createEntity("Second");
    secondEntity.set<scene::Transform>(MakeTransform({1.0f, 0.0f, 0.0f}));
    secondEntity.set<engine::MeshRenderer>(engine::MeshRenderer{.mesh = sharedMesh, .material = material});
    secondEntity.add<engine::DynamicRender>();

    auto thirdEntity = scene.createEntity("Third");
    thirdEntity.set<scene::Transform>(MakeTransform({2.0f, 0.0f, 0.0f}));
    thirdEntity.set<engine::MeshRenderer>(engine::MeshRenderer{.mesh = otherMesh, .material = material});
    thirdEntity.add<engine::DynamicRender>();

    scene.updateTransforms();
    extract.onExtract(scene);

    REQUIRE(extract.staticCount() == 1u);
    REQUIRE(extract.dynamicCount() == 2u);

    const AssetId sharedMeshId = extract.staticRecords()[0].meshId;
    CHECK(sharedMeshId.isValid());
    CHECK(extract.assetRegistry().contains(sharedMeshId));
    CHECK(extract.assetRegistry().name(sharedMeshId) == "shared_mesh#1");

    bool foundSharedDynamic = false;
    bool foundOtherMesh = false;
    for (const engine::RenderInstanceRecord& record : extract.dynamicBuffer().records()) {
        if (record.mesh == sharedMesh.get()) {
            foundSharedDynamic = true;
            CHECK(record.meshId == sharedMeshId);
        }
        if (record.mesh == otherMesh.get()) {
            foundOtherMesh = true;
            CHECK(record.meshId != sharedMeshId);
        }
        CHECK(record.materialId.isValid());
        CHECK(record.materialId == extract.staticRecords()[0].materialId);
    }
    CHECK(foundSharedDynamic);
    CHECK(foundOtherMesh);

    CHECK(extract.meshAssetCount() == 2u);
    CHECK(extract.materialAssetCount() == 1u);

    bool groupHasSharedId = false;
    for (const engine::DrawGroup& group : extract.drawGroups()) {
        if (group.mesh == sharedMesh.get()) {
            groupHasSharedId = true;
            CHECK(group.meshId == sharedMeshId);
            CHECK(group.materialId == extract.staticRecords()[0].materialId);
        }
    }
    CHECK(groupHasSharedId);

    extract.onExtract(scene);
    CHECK(extract.staticRecords()[0].meshId == sharedMeshId);
    CHECK(extract.meshAssetCount() == 2u);
}

TEST_CASE("ExtractSystem laeuft mit vorbereiteten Slots im readonly Systemlauf",
          "[engine][extract][readonly]") {
    scene::Scene scene("ExtractReadonly");
    engine::ExtractSystem extract;
    extract.prepare(scene);

    auto mesh = MakeMesh("readonly_mesh");
    auto entity = scene.createEntity("Readonly");
    entity.set<scene::Transform>(MakeTransform({0.0f, 0.0f, 0.0f}));
    entity.set<engine::MeshRenderer>(engine::MeshRenderer{.mesh = mesh});
    entity.add<engine::DynamicRender>();
    scene.updateTransforms();

    // OnAdd-Observer aus prepare() muessen den Slot sofort vergeben.
    REQUIRE(entity.has<engine::RenderInstance>());
    CHECK(entity.get<engine::RenderInstance>().slot != engine::kInvalidRenderSlot);

    // Transform-Aenderung markiert die Entity dirty.
    entity.set<scene::Transform>(MakeTransform({1.0f, 0.0f, 0.0f}));
    REQUIRE(entity.has<engine::RenderDirty>());

    // Readonly wie waehrend eines flecs-Systemlaufs. RenderDirty darf nur
    // ueber die Stage entfernt werden.
    const bool wasReadonly = scene.world.readonly_begin(false);
    CHECK_FALSE(wasReadonly);
    flecs::world stage = scene.world.get_stage(0);
    extract.onExtract(scene, &stage);
    scene.world.readonly_end();

    CHECK_FALSE(entity.has<engine::RenderDirty>());
    CHECK(extract.dynamicCount() == 1u);
}
