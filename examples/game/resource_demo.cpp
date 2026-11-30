// ─────────────────────────────────────────────────────────────────────────────
// resource_demo – ResourceManager, Manifest, Async Loading und Hot Reload
//
// Lädt Bilder, Modell, Sound und Font über ResourceManager/ResourceCache.
// Ein zweites Bild wird asynchron geladen und im Render-Thread zur Textur
// hochgeladen.
//
// Steuerung:
//   Space  – Coin-Sound abspielen
//   R      – reloadChanged() ausführen und Bildtextur erneuern
//   Esc    – beenden
// ─────────────────────────────────────────────────────────────────────────────

#include <sgl/sgl.hpp>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>

using namespace sgl;
using namespace gl;

#ifndef SGL_GAME_RESOURCES
#define SGL_GAME_RESOURCES "resources"
#endif

namespace {

class ResourceDemo final : public AppState {
public:
    void setAutoFrames(const u64 frames) noexcept { m_autoFrames = frames; }

    void onEnter(App&) override {
        const std::filesystem::path manifestPath =
            std::filesystem::path(SGL_GAME_RESOURCES) / "assets.json";

        auto manifest = m_manager.loadManifest(manifestPath);
        if (!manifest) {
            m_error = manifest.error().message;
            return;
        }
        m_manifest = std::move(*manifest);
        m_manager.setRoot(m_manifest.root);

        for (const ResourceEntry& entry : m_manifest.entries) {
            switch (entry.kind) {
            case ResourceKind::Image: {
                const auto loaded = m_manager.loadImage(entry.id, entry.path);
                if (!loaded) {
                    m_error = loaded.error().message;
                    break;
                }
                if (entry.id.getValue() == "girl_basecolor") {
                    m_image = *loaded;
                    m_imageId = entry.id;
                    m_texture = Texture2d::FromImage(*m_image);
                    m_async = m_manager.loadImageAsync(
                        ResourceId::FromString("girl_basecolor_async"), entry.path);
                }
                break;
            }
            case ResourceKind::Model: {
                const auto loaded = m_manager.loadModel(entry.id, entry.path);
                if (!loaded)
                    m_error = loaded.error().message;
                else
                    m_model = *loaded;
                break;
            }
            case ResourceKind::Sound: {
                const auto loaded = m_manager.loadSound(entry.id, entry.path);
                if (!loaded)
                    m_error = loaded.error().message;
                else
                    m_sound = *loaded;
                break;
            }
            default:
                break;
            }
        }

        if (const std::filesystem::path fontPath = FindSystemFont(); !fontPath.empty()) {
            const auto loaded = m_manager.loadFont2d(ResourceId::FromString("ui"), fontPath);
            if (loaded) {
                m_font = *loaded;
            } else {
                m_error = loaded.error().message;
            }
        }
    }

    void onInput(App& app) override {
        if (IsKeyPressed(Key::Escape)) {
            app.requestExit();
        }
        if (IsKeyPressed(Key::Space) && m_sound) {
            m_sound->play();
        }
        if (IsKeyPressed(Key::R)) {
            const u32 reloaded = m_manager.reloadChanged();
            if (reloaded > 0 && m_imageId.isValid()) {
                const ResourceHandle<Image> refreshed = m_manager.images().find(m_imageId);
                if (refreshed) {
                    m_image = refreshed;
                    m_texture = Texture2d::FromImage(*m_image);
                }
            }
            m_lastReloaded = reloaded;
        }
    }

    void onUpdate(App&, const f32) override {
        if (!m_async.isLoading()) {
            return;
        }
        if (!m_async.poll()) {
            return;
        }

        if (!m_async.isReady()) {
            m_error = m_async.getResult().error().message;
            return;
        }

        auto result = m_async.takeResult();
        if (!result) {
            m_error = result.error().message;
            return;
        }

        m_asyncImage =
            m_manager.images().adopt(m_async.getId(), m_async.getPath(), std::move(*result));
        if (m_asyncImage) {
            m_asyncTexture = Texture2d::FromImage(*m_asyncImage);
        }
    }

    void onRender(App& app) override {
        const ivec2 framebuffer = app.getWindow().getFramebufferSize();
        if (framebuffer.x <= 0 || framebuffer.y <= 0) {
            return;
        }

        glViewport(0, 0, framebuffer.x, framebuffer.y);
        glClearColor(0.05f, 0.06f, 0.08f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        BeginBatch2d(&m_batch);

        if (m_texture.isValid() && m_image) {
            const Rectangle source{0.0f, 0.0f, static_cast<f32>(m_image->getWidth()),
                                   static_cast<f32>(m_image->getHeight())};
            DrawTexture(m_texture, source, Rectangle{40.0f, 110.0f, 256.0f, 256.0f}, vec2(0.0f),
                        0.0f, WHITE);
        }

        if (m_asyncTexture.isValid() && m_asyncImage) {
            const Rectangle source{0.0f, 0.0f, static_cast<f32>(m_asyncImage->getWidth()),
                                   static_cast<f32>(m_asyncImage->getHeight())};
            DrawTexture(m_asyncTexture, source, Rectangle{320.0f, 110.0f, 256.0f, 256.0f},
                        vec2(0.0f), 0.0f, WHITE);
        }

        std::array<char, 512> text{};
        std::snprintf(text.data(), text.size(),
                      "ResourceManager  |  Manifest: %zu Eintraege  |  Bilder: %zu  Modelle: %zu  "
                      "Sounds: %zu  Fonts2d: %zu\n"
                      "Async: %s  |  Hot-Reload zuletzt: %u  |  Space = Coin, R = reloadChanged",
                      m_manifest.entries.size(), m_manager.images().size(),
                      m_manager.models().size(), m_manager.sounds().size(),
                      m_manager.fonts2d().size(), AsyncStateText(), m_lastReloaded);

        if (m_font) {
            DrawText(*m_font, text.data(), vec2(40.0f, 28.0f), 18.0f, WHITE);
        } else {
            DrawText(text.data(), vec2(40.0f, 28.0f), 18.0f, WHITE);
        }

        if (!m_error.empty()) {
            DrawText(m_error, vec2(40.0f, 390.0f), 16.0f, Color{255, 120, 120, 255});
        }

        EndBatch2d();
        BeginRender2d(&m_batch, mat3(1.0f));
        EndRender2d();

        if (m_autoFrames > 0 && app.getTiming().frameCount + 1 >= m_autoFrames) {
            app.requestExit();
        }
    }

private:
    const char* AsyncStateText() const noexcept {
        if (m_asyncImage)
            return "adopted";
        if (m_async.isReady())
            return "ready";
        if (m_async.isFailed())
            return "failed";
        if (m_async.isLoading())
            return "loading";
        return "idle";
    }

    ResourceManager m_manager{};
    ResourceManifest m_manifest{};
    ResourceHandle<Image> m_image{};
    ResourceHandle<Image> m_asyncImage{};
    ResourceHandle<Model> m_model{};
    ResourceHandle<Sound> m_sound{};
    ResourceHandle<Font2d> m_font{};
    AsyncResource<Image> m_async{};
    Texture2d m_texture{};
    Texture2d m_asyncTexture{};
    ResourceId m_imageId{};
    Batch2d m_batch{};
    std::string m_error;
    u32 m_lastReloaded{0};
    u64 m_autoFrames{0};
};

} // namespace

int main(int argc, char** argv) {
    u64 autoFrames = 0;
    for (i32 i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--frames") == 0) {
            autoFrames = std::strtoull(argv[++i], nullptr, 10);
        }
    }

    App::Config config;
    config.window.width = 1280;
    config.window.height = 720;
    config.window.title = "sgl · ResourceManager Demo";
    config.fixedDeltaSeconds = 1.0f / 60.0f;
    config.swapInterval = 1;

    auto app = App::Create(config);
    if (!app) {
        std::fprintf(stderr, "App: %s\n", app.error().message.c_str());
        Terminate();
        return 1;
    }

    ResourceDemo state;
    state.setAutoFrames(autoFrames);
    (*app)->run(state);
    app->reset();
    Terminate();
    return 0;
}
