#include <catch_amalgamated.hpp>

#include <string>
#include <vector>

#include <sgl/engine/System.hpp>

using namespace sgl;
using namespace sgl::engine;
using sgl::scene::Scene;

namespace {

struct RecordingSystem : System {
    std::vector<std::string>* log{nullptr};
    std::string label;
    f32 lastDt{-1.0f};
    i32 lastFrameBatches{-1};

    void onUpdate(Scene& scene, f32 dt) override {
        (void)scene;
        lastDt = dt;
        if (log != nullptr) log->push_back(label + ":update");
    }
    void onFixedUpdate(Scene& scene, f32 dt) override {
        (void)scene;
        lastDt = dt;
        if (log != nullptr) log->push_back(label + ":fixed");
    }
    void onRender(Scene& scene, FrameGraph& graph) override {
        (void)scene;
        lastFrameBatches = static_cast<i32>(graph.batchCount3d());
        if (log != nullptr) log->push_back(label + ":render");
    }
};

}  // namespace

TEST_CASE("SystemScheduler ruft Systeme in Anlagereihenfolge auf", "[engine][system]") {
    Scene scene("Test");
    SystemScheduler scheduler;

    std::vector<std::string> log;
    auto& first = scheduler.add<RecordingSystem>();
    first.log = &log;
    first.label = "first";

    auto& second = scheduler.add<RecordingSystem>();
    second.log = &log;
    second.label = "second";

    REQUIRE(scheduler.size() == 2);
    REQUIRE_FALSE(scheduler.isEmpty());

    scheduler.update(scene, 0.25f);
    REQUIRE(log == std::vector<std::string>{"first:update", "second:update"});
    REQUIRE(first.lastDt == 0.25f);
    REQUIRE(second.lastDt == 0.25f);

    log.clear();
    scheduler.fixedUpdate(scene, 1.0f / 60.0f);
    REQUIRE(log == std::vector<std::string>{"first:fixed", "second:fixed"});

    log.clear();
    FrameGraph graph;
    graph.beginFrame(Render3dSettings{});
    scheduler.render(scene, graph);
    REQUIRE(log == std::vector<std::string>{"first:render", "second:render"});
    REQUIRE(first.lastFrameBatches == 0);
    graph.endFrame();
}

TEST_CASE("SystemScheduler ignoriert leere Systeme und kann geleert werden", "[engine][system]") {
    Scene scene("Test");
    SystemScheduler scheduler;

    scheduler.add(nullptr);
    REQUIRE(scheduler.isEmpty());

    auto system = std::make_unique<RecordingSystem>();
    system->label = "owned";
    scheduler.add(std::move(system));
    REQUIRE(scheduler.size() == 1);

    scheduler.clear();
    REQUIRE(scheduler.isEmpty());

    // Leerer Scheduler ist ein No-op.
    scheduler.update(scene, 0.1f);
    scheduler.fixedUpdate(scene, 0.1f);
    FrameGraph graph;
    graph.beginFrame(Render3dSettings{});
    scheduler.render(scene, graph);
    graph.endFrame();
    REQUIRE(graph.batchCount3d() == 0);
}
