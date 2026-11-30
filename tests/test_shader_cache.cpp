#include <catch_amalgamated.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>

#include <sgl/ShaderCache.hpp>
#include <sgl/Init.hpp>
#include <sgl/Window.hpp>

using namespace sgl;

namespace {

struct ShaderCacheContext {
    ShaderCacheContext() {
        sgl::SetInitHint(sgl::InitHint::Platform, static_cast<i64>(sgl::Platform::X11));
        if (auto result = sgl::Init(); !result) return;

        sgl::WindowHints hints;
        hints.width = 64;
        hints.height = 64;
        hints.visible = false;
        hints.contextVersionMajor = 4;
        hints.contextVersionMinor = 6;
        hints.contextProfile = sgl::ContextProfile::Core;

        auto window = sgl::Window::Create(hints);
        if (!window) {
            sgl::Terminate();
            return;
        }
        this->window = std::move(*window);
        this->window->makeContextCurrent();
        gl::Load();
    }

    ~ShaderCacheContext() {
        window.reset();
        sgl::Terminate();
    }

    std::unique_ptr<sgl::Window> window;
};

}  // namespace

TEST_CASE("ShaderCache dedupliziert Shader pro Pfad", "[gl][shader_cache]") {
    if (std::getenv("DISPLAY") == nullptr) SKIP("DISPLAY ist nicht gesetzt.");

    ShaderCacheContext context;
    if (!context.window) SKIP("Kein OpenGL-Kontext verfügbar.");

    const std::filesystem::path directory =
        std::filesystem::temp_directory_path() / "sgl_shader_cache_tests";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    const std::filesystem::path path = directory / "solid.frag";
    {
        std::ofstream file(path);
        file << "#version 460\nout vec4 color;\nvoid main() { color = vec4(1.0); }\n";
    }

    ShaderCache cache;
    const auto first = cache.load(path);
    REQUIRE(first.has_value());
    REQUIRE((*first)->isValid());

    const auto second = cache.load(path);
    REQUIRE(second.has_value());
    REQUIRE(first->get() == second->get());
    REQUIRE(cache.size() == 1);
    REQUIRE(cache.find(path) == *first);

    ShaderSourceOptions options;
    options.defines = {{"TEST_DEFINE", "1"}};
    const auto withOptions = cache.load(path, options);
    REQUIRE(withOptions.has_value());
    REQUIRE(withOptions->get() != first->get());
    REQUIRE(cache.size() == 2);

    const auto missing = cache.load(directory / "missing.frag");
    REQUIRE_FALSE(missing.has_value());

    cache.clear();
    REQUIRE(cache.size() == 0);
    std::filesystem::remove_all(directory);
}
