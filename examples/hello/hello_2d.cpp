// 2D-Rechteck ohne AppState-Unterklasse.
#include <sgl/engine.hpp>

#include <memory>

int main() {
    sgl::App::Config config;
    config.window.width = 800;
    config.window.height = 600;
    config.window.title = "Hello 2D";
    config.useScene = true;

    auto app = sgl::App::Create(config);
    if (!app) return 1;

    auto batch = std::make_shared<sgl::Batch2d>();
    app.value()->onRender = [batch](sgl::Scene&, sgl::engine::FrameGraph& graph) {
        sgl::BeginBatch2d(batch.get());
        sgl::DrawRectangle(sgl::Rectangle{300.0f, 250.0f, 200.0f, 120.0f},
                           sgl::Color{70, 160, 240, 255});
        sgl::EndBatch2d();
        graph.submit2d(*batch);
    };

    app.value()->run();
    app->reset();
    sgl::Terminate();
    return 0;
}
