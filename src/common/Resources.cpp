#include <sgl/Resources.hpp>

#include <algorithm>
#include <unordered_set>

#include "common/Json.hpp"

namespace sgl {
namespace {

using ImageLoader = ResourceCache<Image>::Loader;
using ModelLoader = ResourceCache<Model>::Loader;
using FontLoader = ResourceCache<Font>::Loader;
using Font2dLoader = ResourceCache<Font2d>::Loader;
using Font3dLoader = ResourceCache<Font3d>::Loader;
using SoundLoader = ResourceCache<Sound>::Loader;
using ShaderLoader = ResourceCache<Shader>::Loader;

ImageLoader MakeImageLoader() {
    return [](const std::filesystem::path& path) -> std::expected<Image, ResourceError> {
        auto result = ImageIO::TryLoad(path);
        if (!result) {
            return std::unexpected(
                detail::MakeResourceError(ResourceErrorCode::LoadFailed, result.error().what()));
        }
        return std::move(*result);
    };
}

ModelLoader MakeModelLoader() {
    return [](const std::filesystem::path& path) -> std::expected<Model, ResourceError> {
        auto result = ModelIO::Load(path);
        if (!result) {
            return std::unexpected(
                detail::MakeResourceError(ResourceErrorCode::LoadFailed, result.error().what()));
        }
        return std::move(*result);
    };
}

FontLoader MakeFontLoader() {
    return [](const std::filesystem::path& path) -> std::expected<Font, ResourceError> {
        try {
            return Font::Load(path);
        } catch (const std::exception& error) {
            return std::unexpected(
                detail::MakeResourceError(ResourceErrorCode::LoadFailed, error.what()));
        }
    };
}

Font2dLoader MakeFont2dLoader() {
    return [](const std::filesystem::path& path) -> std::expected<Font2d, ResourceError> {
        try {
            return Font2d::FromFile(path);
        } catch (const std::exception& error) {
            return std::unexpected(
                detail::MakeResourceError(ResourceErrorCode::LoadFailed, error.what()));
        }
    };
}

Font3dLoader MakeFont3dLoader() {
    return [](const std::filesystem::path& path) -> std::expected<Font3d, ResourceError> {
        try {
            return Font3d::FromFile(path);
        } catch (const std::exception& error) {
            return std::unexpected(
                detail::MakeResourceError(ResourceErrorCode::LoadFailed, error.what()));
        }
    };
}

SoundLoader MakeSoundLoader() {
    return [](const std::filesystem::path& path) -> std::expected<Sound, ResourceError> {
        Sound sound;
        if (!sound.loadFromFile(path.string())) {
            return std::unexpected(
                detail::MakeResourceError(ResourceErrorCode::LoadFailed,
                                          "Sound konnte nicht geladen werden: " + path.string()));
        }
        return sound;
    };
}

ShaderLoader MakeShaderLoader() {
    return [](const std::filesystem::path& path) -> std::expected<Shader, ResourceError> {
        try {
            return Shader::FromFile(path);
        } catch (const std::exception& error) {
            return std::unexpected(
                detail::MakeResourceError(ResourceErrorCode::LoadFailed, error.what()));
        }
    };
}

std::expected<void, ResourceError> AddManifestCategory(const detail::Json& document,
                                                       const std::filesystem::path& root,
                                                       const char* key, const ResourceKind kind,
                                                       std::unordered_set<std::string>& ids,
                                                       std::vector<ResourceEntry>& entries) {
    const detail::Json* category = document.find(key);
    if (category == nullptr) {
        return {};
    }
    if (!category->isObject()) {
        return std::unexpected(detail::MakeResourceError(ResourceErrorCode::InvalidManifest,
                                                         std::string("Manifest-Kategorie '") + key +
                                                             "' muss ein Objekt sein"));
    }

    for (i32 i = 0; i < category->size(); ++i) {
        const std::string& id = category->keyAt(i);
        const detail::Json* value = category->find(id);
        if (value == nullptr || !value->isString() || id.empty()) {
            return std::unexpected(detail::MakeResourceError(
                ResourceErrorCode::InvalidManifest,
                std::string("Ungueltiger Eintrag in Manifest-Kategorie '") + key + "'"));
        }
        if (!ids.insert(id).second) {
            return std::unexpected(detail::MakeResourceError(ResourceErrorCode::DuplicateId,
                                                             "Doppelte ResourceId: " + id));
        }

        std::filesystem::path path = value->string();
        if (!path.is_absolute()) {
            path = root / path;
        }
        entries.push_back(ResourceEntry{ResourceId::FromString(id), kind, path.lexically_normal()});
    }
    return {};
}

} // namespace

ResourceManager::ResourceManager(std::filesystem::path root) {
    setRoot(std::move(root));
}

void ResourceManager::setRoot(std::filesystem::path root) {
    if (root.empty()) {
        m_root.clear();
        return;
    }
    m_root = std::filesystem::absolute(std::move(root)).lexically_normal();
}

std::filesystem::path ResourceManager::resolve(const std::filesystem::path& path) const {
    if (path.is_absolute()) {
        return path.lexically_normal();
    }
    if (m_root.empty()) {
        return path.lexically_normal();
    }
    return (m_root / path).lexically_normal();
}

std::expected<ResourceManifest, ResourceError>
ResourceManager::loadManifest(const std::filesystem::path& file) const {
    const std::filesystem::path source = std::filesystem::absolute(file).lexically_normal();
    const detail::Json document = detail::Json::ParseFile(source.string());
    if (!document.isValid()) {
        return std::unexpected(
            detail::MakeResourceError(ResourceErrorCode::InvalidManifest,
                                      "Manifest konnte nicht gelesen werden: " + document.error()));
    }
    if (!document.isObject()) {
        return std::unexpected(detail::MakeResourceError(ResourceErrorCode::InvalidManifest,
                                                         "Manifest-Wurzel muss ein Objekt sein"));
    }

    std::filesystem::path root = source.parent_path();
    if (const detail::Json* rootValue = document.find("root");
        rootValue != nullptr && rootValue->isString()) {
        const std::filesystem::path configured = rootValue->string();
        root = configured.is_absolute() ? configured : root / configured;
        root = root.lexically_normal();
    }

    ResourceManifest manifest;
    manifest.source = source;
    manifest.root = root;

    std::unordered_set<std::string> ids;
    const std::pair<const char*, ResourceKind> categories[] = {
        {"images", ResourceKind::Image},   {"textures", ResourceKind::Image},
        {"models", ResourceKind::Model},   {"fonts", ResourceKind::Font},
        {"fonts2d", ResourceKind::Font2d}, {"font2d", ResourceKind::Font2d},
        {"fonts3d", ResourceKind::Font3d}, {"font3d", ResourceKind::Font3d},
        {"sounds", ResourceKind::Sound},   {"shaders", ResourceKind::Shader},
    };

    for (const auto& [key, kind] : categories) {
        if (auto result = AddManifestCategory(document, root, key, kind, ids, manifest.entries);
            !result) {
            return std::unexpected(std::move(result).error());
        }
    }

    return manifest;
}

std::expected<ResourceHandle<Image>, ResourceError>
ResourceManager::loadImage(const std::filesystem::path& path) {
    return loadImage(ResourceId::FromPath(path), path);
}

std::expected<ResourceHandle<Image>, ResourceError>
ResourceManager::loadImage(const ResourceId id, const std::filesystem::path& path) {
    return m_images.load(id, resolve(path), MakeImageLoader());
}

AsyncResource<Image> ResourceManager::loadImageAsync(const ResourceId id,
                                                     const std::filesystem::path& path) {
    return AsyncResource<Image>::Start(id, resolve(path), MakeImageLoader());
}

std::expected<ResourceHandle<Model>, ResourceError>
ResourceManager::loadModel(const std::filesystem::path& path) {
    return loadModel(ResourceId::FromPath(path), path);
}

std::expected<ResourceHandle<Model>, ResourceError>
ResourceManager::loadModel(const ResourceId id, const std::filesystem::path& path) {
    return m_models.load(id, resolve(path), MakeModelLoader());
}

std::expected<ResourceHandle<Font>, ResourceError>
ResourceManager::loadFont(const std::filesystem::path& path) {
    return loadFont(ResourceId::FromPath(path), path);
}

std::expected<ResourceHandle<Font>, ResourceError>
ResourceManager::loadFont(const ResourceId id, const std::filesystem::path& path) {
    return m_fonts.load(id, resolve(path), MakeFontLoader());
}

std::expected<ResourceHandle<Font2d>, ResourceError>
ResourceManager::loadFont2d(const std::filesystem::path& path) {
    return loadFont2d(ResourceId::FromPath(path), path);
}

std::expected<ResourceHandle<Font2d>, ResourceError>
ResourceManager::loadFont2d(const ResourceId id, const std::filesystem::path& path) {
    return m_fonts2d.load(id, resolve(path), MakeFont2dLoader());
}

std::expected<ResourceHandle<Font3d>, ResourceError>
ResourceManager::loadFont3d(const std::filesystem::path& path) {
    return loadFont3d(ResourceId::FromPath(path), path);
}

std::expected<ResourceHandle<Font3d>, ResourceError>
ResourceManager::loadFont3d(const ResourceId id, const std::filesystem::path& path) {
    return m_fonts3d.load(id, resolve(path), MakeFont3dLoader());
}

std::expected<ResourceHandle<Sound>, ResourceError>
ResourceManager::loadSound(const std::filesystem::path& path) {
    return loadSound(ResourceId::FromPath(path), path);
}

std::expected<ResourceHandle<Sound>, ResourceError>
ResourceManager::loadSound(const ResourceId id, const std::filesystem::path& path) {
    return m_sounds.load(id, resolve(path), MakeSoundLoader());
}

std::expected<ResourceHandle<Shader>, ResourceError>
ResourceManager::loadShader(const std::filesystem::path& path) {
    return loadShader(ResourceId::FromPath(path), path);
}

std::expected<ResourceHandle<Shader>, ResourceError>
ResourceManager::loadShader(const ResourceId id, const std::filesystem::path& path) {
    return m_shaders.load(id, resolve(path), MakeShaderLoader());
}

u32 ResourceManager::reloadChanged() {
    u32 reloaded = 0;
    reloaded += m_images.reloadChanged(MakeImageLoader());
    reloaded += m_models.reloadChanged(MakeModelLoader());
    reloaded += m_fonts.reloadChanged(MakeFontLoader());
    reloaded += m_fonts2d.reloadChanged(MakeFont2dLoader());
    reloaded += m_fonts3d.reloadChanged(MakeFont3dLoader());
    reloaded += m_sounds.reloadChanged(MakeSoundLoader());
    // Shader lesen ihre Stufen selbst neu ein (Shader::reload()); auf diese
    // Weise gibt es nur einen Hot-Reload-Pfad.
    reloaded += m_shaders.reloadChangedInPlace();
    return reloaded;
}

} // namespace sgl
