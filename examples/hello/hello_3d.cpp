// 3D-Würfel mit Kamera, Licht und RenderSystem.
#include <sgl/engine.hpp>

#include <memory>
#include <glm/gtc/matrix_transform.hpp>

int main() {
    sgl::App::Config config;
    config.window.width = 960;
    config.window.height = 540;
    config.window.title = "Hello 3D";
    config.useScene = true;
    auto app = sgl::App::Create(config);
    if (!app) return 1;
    auto& scene = *app.value()->getScene();

    sgl::Camera3d cam3d;
    cam3d.position = glm::vec3(0.0f, 2.0f, 6.0f);
    sgl::engine::Camera camera;
    camera.camera3d = cam3d;
    scene.world.entity("Camera")
        .set<sgl::engine::Camera>(camera)
        .set<sgl::Transform>(sgl::Transform{});

    sgl::engine::Light light;
    light.data.type = sgl::LightType::Directional;
    light.data.direction = glm::vec3(-0.4f, -1.0f, -0.3f);
    scene.world.entity("Sun").set<sgl::engine::Light>(light);

    (void)sgl::engine::RegisterRenderSystem(scene.world, scene,
                                            *app.value()->getFrameGraph());

    auto batch = std::make_shared<sgl::Batch3d>();
    app.value()->onRender = [batch](sgl::Scene&, sgl::engine::FrameGraph& graph) {
        sgl::BeginBatch3d(batch.get());
        sgl::DrawCube(glm::translate(glm::mat4(1.0f), glm::vec3(0.0f)),
                      sgl::Color{230, 140, 70, 255});
        sgl::EndBatch3d();
        graph.submit3d(*batch);
    };
    app.value()->run();
    app->reset();
    sgl::Terminate();
    return 0;
}
