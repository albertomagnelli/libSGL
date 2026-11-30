#include <catch_amalgamated.hpp>

#include <type_traits>

#include <glm/gtc/matrix_transform.hpp>

#include <sgl/Color.hpp>
#include <sgl/Geometry.hpp>
#include <sgl/engine/RenderQueue.hpp>

using namespace sgl;

TEST_CASE("RenderQueueView vereinheitlicht Batch2d und Batch3d", "[engine][renderqueue]") {
    Batch2d batch2d;
    engine::RenderQueue2d queue2d(batch2d);
    REQUIRE(queue2d.isEmpty());
    REQUIRE(queue2d.getCount() == 0);
    REQUIRE(queue2d.getStats().count == 0);

    BeginBatch2d(&batch2d);
    DrawRectangle(Rectangle{0.0f, 0.0f, 10.0f, 10.0f}, RED);
    EndBatch2d();

    REQUIRE_FALSE(queue2d.isEmpty());
    REQUIRE(queue2d.getCount() == batch2d.getCommandCount());
    REQUIRE(queue2d.getStats().count == queue2d.getCount());

    queue2d.clear();
    REQUIRE(queue2d.isEmpty());
    REQUIRE(batch2d.isEmpty());

    Batch3d batch3d;
    engine::RenderQueue3d queue3d(batch3d);
    REQUIRE(queue3d.isEmpty());

    BeginBatch3d(&batch3d);
    DrawCube(glm::translate(mat4(1.0f), vec3(0.0f, 0.0f, 0.0f)), RED);
    EndBatch3d();

    REQUIRE_FALSE(queue3d.isEmpty());
    REQUIRE(queue3d.getCount() == batch3d.getInstanceCount());
    REQUIRE(queue3d.getStats().count == 1);

    queue3d.clear();
    REQUIRE(queue3d.isEmpty());
}
