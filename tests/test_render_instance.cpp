#include <catch_amalgamated.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <sgl/Material.hpp>
#include <sgl/Model.hpp>
#include <sgl/engine/RenderInstance.hpp>

using namespace sgl;
using namespace sgl::engine;

TEST_CASE("InstanceBuffer sammelt Instanzdaten pro Frame", "[engine][instancebuffer]") {
    InstanceBuffer buffer;
    buffer.beginFrame();

    RenderInstanceRecord first{};
    first.transform = mat4(1.0f);
    first.slot = 1;

    RenderInstanceRecord second{};
    second.transform = glm::translate(mat4(1.0f), vec3(1.0f, 0.0f, 0.0f));
    second.slot = 2;

    buffer.add(first);
    buffer.add(second);

    CHECK(buffer.size() == 2u);
    CHECK(buffer.records()[0].slot == 1u);
    CHECK(buffer.records()[1].transform[3].x == Catch::Approx(1.0f));

    buffer.beginFrame();
    CHECK(buffer.empty());
}

TEST_CASE("BuildDrawGroups gruppiert stabil nach Mesh und Material",
          "[engine][drawgroups]") {
    Mesh meshA;
    Mesh meshB;
    Material materialA;

    std::vector<RenderInstanceRecord> records;

    records.push_back(RenderInstanceRecord{.mesh = &meshB, .material = nullptr, .slot = 3});
    records.push_back(RenderInstanceRecord{.mesh = &meshA, .material = &materialA, .slot = 2});
    records.push_back(RenderInstanceRecord{.mesh = &meshA, .material = nullptr, .slot = 1});
    records.push_back(RenderInstanceRecord{.mesh = &meshA, .material = nullptr, .slot = 4});

    const std::vector<DrawGroup> groups = BuildDrawGroups(records);

    REQUIRE(groups.size() == 3u);

    const DrawGroup* nullMaterialA = nullptr;
    for (const DrawGroup& group : groups) {
        if (group.mesh == &meshA && group.material == nullptr) nullMaterialA = &group;
    }

    REQUIRE(nullMaterialA != nullptr);
    CHECK(nullMaterialA->instanceCount == 2u);
    CHECK(records[nullMaterialA->firstInstance].slot == 1u);
    CHECK(records[nullMaterialA->firstInstance + 1].slot == 4u);
}

TEST_CASE("RenderSlotAllocator nutzt Free-List und erhoeht Slots nicht bei Reuse",
          "[engine][slots]") {
    RenderSlotAllocator allocator;

    const u32 first = allocator.allocate();
    const u32 second = allocator.allocate();

    CHECK(first == 0u);
    CHECK(second == 1u);
    CHECK(allocator.allocatedCount() == 2u);
    CHECK(allocator.highWatermark() == 2u);

    allocator.free(first);
    CHECK(allocator.allocatedCount() == 1u);
    CHECK(allocator.freeCount() == 1u);
    CHECK_FALSE(allocator.isAllocated(first));

    const u32 reused = allocator.allocate();
    CHECK(reused == first);
    CHECK(allocator.highWatermark() == 2u);
    CHECK(allocator.allocatedCount() == 2u);
    CHECK(allocator.freeCount() == 0u);
}
