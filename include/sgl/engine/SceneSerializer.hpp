#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · SceneSerializer
//
// Vollstaendigerer Szenen-Roundtrip als scene::Scene::saveToJson: zusaetzlich
// Camera, Light, SpriteRenderer, MeshRenderer, Text2d. Asset-Referenzen werden
// als Pfade gespeichert; beim Laden koennen Resolver die GPU-Objekte erzeugen.
// ─────────────────────────────────────────────────────────────────────────────

#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include "sgl/Material.hpp"
#include "sgl/Model.hpp"
#include "sgl/Texture.hpp"
#include "sgl/scene/Scene.hpp"

namespace sgl::engine {

struct SceneLoadOptions {
    std::function<std::shared_ptr<Texture2d>(std::string_view)> loadTexture;
    std::function<std::shared_ptr<Mesh>(std::string_view)>      loadMesh;
    std::function<std::shared_ptr<Material>(std::string_view)>  loadMaterial;
};

class SceneSerializer {
public:
    [[nodiscard]] static std::expected<std::string, std::string>
    toJson(const scene::Scene& scene);

    [[nodiscard]] static std::expected<void, std::string>
    fromJson(scene::Scene& scene, std::string_view text, const SceneLoadOptions& options = {});

    [[nodiscard]] static std::expected<void, std::string>
    save(const scene::Scene& scene, const std::filesystem::path& path);

    [[nodiscard]] static std::expected<void, std::string>
    load(scene::Scene& scene, const std::filesystem::path& path,
         const SceneLoadOptions& options = {});
};

}  // namespace sgl::engine
