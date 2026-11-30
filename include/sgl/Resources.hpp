#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · Resources
//
// Zentraler, cachender Zugriff auf Assets:
//   * ResourceId/ResourceHandle statt roher Pfade und Zeiger
//   * ResourceCache<T> mit explizitem Loader, Reload und Datei-Timestamp
//   * ResourceManager für Images, Modelle, Schriften, Sounds und Shader
//   * Manifest (JSON) mit benannten Einträgen
//   * asynchrones CPU-Laden über AsyncResource<T>
//
// GPU-Ressourcen (Texture2d, Shader) müssen weiterhin auf dem Thread mit
// aktivem OpenGL-Kontext erzeugt werden. AsyncResource<Image> liefert nur die
// CPU-Daten; der Upload passiert anschließend bewusst im Render-Thread.
// ─────────────────────────────────────────────────────────────────────────────

#include <chrono>
#include <concepts>
#include <expected>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Audio.hpp"
#include "Font.hpp"
#include "Image.hpp"
#include "MeshFont.hpp"
#include "Model.hpp"
#include "Shader.hpp"
#include "Types.hpp"

namespace sgl {

// ─── Fehler ──────────────────────────────────────────────────────────────────

enum class ResourceErrorCode : i32 {
    None = 0,
    FileNotFound = 1,
    LoadFailed = 2,
    InvalidManifest = 3,
    DuplicateId = 4,
    NotFound = 5,
    Unsupported = 6,
};

struct ResourceError {
    ResourceErrorCode code{ResourceErrorCode::None};
    std::string message;

    [[nodiscard]] bool isError() const noexcept { return code != ResourceErrorCode::None; }
    explicit operator bool() const noexcept { return isError(); }
};

namespace detail {
inline ResourceError MakeResourceError(const ResourceErrorCode code, std::string message) {
    return ResourceError{code, std::move(message)};
}
} // namespace detail

// ─── IDs und Handles ─────────────────────────────────────────────────────────

class ResourceId {
public:
    ResourceId() = default;
    explicit ResourceId(std::string value) : m_value(std::move(value)) {}

    [[nodiscard]] static ResourceId FromString(const std::string_view value) {
        return ResourceId(std::string(value));
    }

    [[nodiscard]] static ResourceId FromPath(const std::filesystem::path& path) {
        return ResourceId(path.lexically_normal().generic_string());
    }

    [[nodiscard]] const std::string& getValue() const noexcept { return m_value; }
    [[nodiscard]] bool isValid() const noexcept { return !m_value.empty(); }

    auto operator<=>(const ResourceId&) const = default;

private:
    std::string m_value;
};

template <typename T> struct ResourceHandle {
    ResourceId id{};
    std::shared_ptr<T> resource{};

    [[nodiscard]] bool isValid() const noexcept { return resource != nullptr; }
    explicit operator bool() const noexcept { return isValid(); }

    [[nodiscard]] T* get() noexcept { return resource.get(); }
    [[nodiscard]] const T* get() const noexcept { return resource.get(); }
    [[nodiscard]] T& operator*() noexcept { return *resource; }
    [[nodiscard]] const T& operator*() const noexcept { return *resource; }
    [[nodiscard]] T* operator->() noexcept { return resource.get(); }
    [[nodiscard]] const T* operator->() const noexcept { return resource.get(); }
};

// ─── Cache ───────────────────────────────────────────────────────────────────

template <typename T> class ResourceCache {
public:
    using Loader = std::function<std::expected<T, ResourceError>(const std::filesystem::path&)>;

    [[nodiscard]] std::expected<ResourceHandle<T>, ResourceError>
    load(const ResourceId id, const std::filesystem::path& path, const Loader& loader) {
        if (!id.isValid()) {
            return std::unexpected(
                detail::MakeResourceError(ResourceErrorCode::LoadFailed, "ResourceId ist leer"));
        }

        if (const auto found = m_entries.find(id.getValue()); found != m_entries.end()) {
            return ResourceHandle<T>{id, found->second.resource};
        }

        if (!std::filesystem::exists(path)) {
            return std::unexpected(detail::MakeResourceError(
                ResourceErrorCode::FileNotFound, "Datei nicht gefunden: " + path.string()));
        }

        auto result = loader(path);
        if (!result) {
            return std::unexpected(std::move(result).error());
        }

        Entry entry;
        entry.path = path;
        entry.timestamp = TimestampOf(path);
        entry.resource = std::make_shared<T>(std::move(*result));
        const auto [iterator, inserted] =
            m_entries.insert_or_assign(id.getValue(), std::move(entry));
        (void)inserted;
        return ResourceHandle<T>{id, iterator->second.resource};
    }

    [[nodiscard]] ResourceHandle<T> adopt(const ResourceId id, const std::filesystem::path& path,
                                          T value) {
        Entry entry;
        entry.path = path;
        entry.timestamp = TimestampOf(path);
        entry.resource = std::make_shared<T>(std::move(value));
        const auto [iterator, inserted] =
            m_entries.insert_or_assign(id.getValue(), std::move(entry));
        (void)inserted;
        return ResourceHandle<T>{id, iterator->second.resource};
    }

    [[nodiscard]] ResourceHandle<T> find(const ResourceId id) const noexcept {
        if (const auto found = m_entries.find(id.getValue()); found != m_entries.end()) {
            return ResourceHandle<T>{id, found->second.resource};
        }
        return {};
    }

    [[nodiscard]] bool contains(const ResourceId id) const noexcept {
        return m_entries.contains(id.getValue());
    }

    [[nodiscard]] std::filesystem::path pathOf(const ResourceId id) const {
        if (const auto found = m_entries.find(id.getValue()); found != m_entries.end()) {
            return found->second.path;
        }
        return {};
    }

    [[nodiscard]] bool hasChanged(const ResourceId id) const {
        const auto found = m_entries.find(id.getValue());
        if (found == m_entries.end()) {
            return false;
        }
        return TimestampOf(found->second.path) != found->second.timestamp;
    }

    bool remove(const ResourceId id) { return m_entries.erase(id.getValue()) > 0; }

    void clear() noexcept { m_entries.clear(); }

    [[nodiscard]] std::size_t size() const noexcept { return m_entries.size(); }

    std::expected<ResourceHandle<T>, ResourceError> reload(const ResourceId id,
                                                           const Loader& loader) {
        const auto found = m_entries.find(id.getValue());
        if (found == m_entries.end()) {
            return std::unexpected(detail::MakeResourceError(
                ResourceErrorCode::NotFound, "Resource nicht im Cache: " + id.getValue()));
        }

        auto result = loader(found->second.path);
        if (!result) {
            return std::unexpected(std::move(result).error());
        }

        found->second.resource = std::make_shared<T>(std::move(*result));
        found->second.timestamp = TimestampOf(found->second.path);
        return ResourceHandle<T>{id, found->second.resource};
    }

    u32 reloadChanged(const Loader& loader) {
        u32 reloaded = 0;
        for (auto& [key, entry] : m_entries) {
            (void)key;
            if (TimestampOf(entry.path) == entry.timestamp) {
                continue;
            }
            auto result = loader(entry.path);
            if (!result) {
                continue;
            }
            entry.resource = std::make_shared<T>(std::move(*result));
            entry.timestamp = TimestampOf(entry.path);
            ++reloaded;
        }
        return reloaded;
    }

    // Hot-Reload fuer Typen, die ihre Datei selbst neu einlesen koennen
    // (aktuell Shader). Ein fehlgeschlagener Reload laesst das alte Objekt
    // unveraendert und behaelt den alten Timestamp, damit es erneut versucht
    // wird.
    u32 reloadChangedInPlace()
        requires requires(T& resource) {
            { resource.reload() } -> std::convertible_to<bool>;
        }
    {
        u32 reloaded = 0;
        for (auto& [key, entry] : m_entries) {
            (void)key;
            if (TimestampOf(entry.path) == entry.timestamp) {
                continue;
            }
            if (entry.resource && entry.resource->reload()) {
                entry.timestamp = TimestampOf(entry.path);
                ++reloaded;
            }
        }
        return reloaded;
    }

private:
    struct Entry {
        std::shared_ptr<T> resource;
        std::filesystem::path path;
        std::filesystem::file_time_type timestamp{};
    };

    static std::filesystem::file_time_type TimestampOf(const std::filesystem::path& path) {
        std::error_code error;
        const auto timestamp = std::filesystem::last_write_time(path, error);
        return error ? std::filesystem::file_time_type{} : timestamp;
    }

    std::unordered_map<std::string, Entry> m_entries;
};

// ─── Asynchrones CPU-Laden ───────────────────────────────────────────────────

template <typename T> class AsyncResource {
public:
    enum class State : u8 { Idle, Loading, Ready, Failed };

    AsyncResource() = default;
    ~AsyncResource() = default;

    AsyncResource(AsyncResource&&) noexcept = default;
    AsyncResource& operator=(AsyncResource&&) noexcept = default;
    AsyncResource(const AsyncResource&) = delete;
    AsyncResource& operator=(const AsyncResource&) = delete;

    static AsyncResource Start(ResourceId id, std::filesystem::path path,
                               const ResourceCache<T>::Loader loader) {
        AsyncResource result;
        result.m_id = std::move(id);
        result.m_path = std::move(path);
        result.m_state = State::Loading;
        result.m_future = std::async(
            std::launch::async,
            [loader = std::move(loader), path = result.m_path]() mutable { return loader(path); });
        return result;
    }

    [[nodiscard]] const ResourceId& getId() const noexcept { return m_id; }
    [[nodiscard]] const std::filesystem::path& getPath() const noexcept { return m_path; }
    [[nodiscard]] State getState() const noexcept { return m_state; }
    [[nodiscard]] bool isLoading() const noexcept { return m_state == State::Loading; }
    [[nodiscard]] bool isReady() const noexcept { return m_state == State::Ready; }
    [[nodiscard]] bool isFailed() const noexcept { return m_state == State::Failed; }

    // true, sobald der Ladevorgang abgeschlossen ist (Ready oder Failed).
    bool poll() {
        if ((m_state == State::Ready) || (m_state == State::Failed)) {
            return true;
        }
        if (!m_future.valid()) {
            m_state = State::Failed;
            return true;
        }
        if (m_future.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            return false;
        }

        m_result.emplace(m_future.get());
        m_state = m_result->has_value() ? State::Ready : State::Failed;
        return true;
    }

    void wait() {
        if ((m_state == State::Ready) || (m_state == State::Failed)) {
            return;
        }
        if (!m_future.valid()) {
            m_state = State::Failed;
            return;
        }
        m_result.emplace(m_future.get());
        m_state = m_result->has_value() ? State::Ready : State::Failed;
    }

    [[nodiscard]] const std::expected<T, ResourceError>& getResult() const { return *m_result; }

    [[nodiscard]] std::expected<T, ResourceError> takeResult() {
        wait();
        if (!m_result.has_value()) {
            return std::unexpected(detail::MakeResourceError(ResourceErrorCode::LoadFailed,
                                                             "AsyncResource hat kein Ergebnis"));
        }
        auto result = std::move(*m_result);
        m_result.reset();
        return result;
    }

private:
    ResourceId m_id{};
    std::filesystem::path m_path;
    State m_state{State::Idle};
    std::future<std::expected<T, ResourceError>> m_future;
    std::optional<std::expected<T, ResourceError>> m_result;
};

// ─── Manifest ────────────────────────────────────────────────────────────────

enum class ResourceKind : u8 {
    Image,
    Model,
    Font,
    Font2d,
    Font3d,
    Sound,
    Shader,
};

struct ResourceEntry {
    ResourceId id{};
    ResourceKind kind{ResourceKind::Image};
    std::filesystem::path path; // absolut, bereits gegen den Manifest-Root aufgelöst
};

struct ResourceManifest {
    std::filesystem::path source;
    std::filesystem::path root;
    std::vector<ResourceEntry> entries;

    [[nodiscard]] const ResourceEntry* find(const ResourceId id) const noexcept {
        for (const ResourceEntry& entry : entries) {
            if (entry.id == id) {
                return &entry;
            }
        }
        return nullptr;
    }
};

// ─── Manager ─────────────────────────────────────────────────────────────────

class ResourceManager {
public:
    explicit ResourceManager(std::filesystem::path root = {});

    void setRoot(std::filesystem::path root);
    [[nodiscard]] const std::filesystem::path& getRoot() const noexcept { return m_root; }
    [[nodiscard]] std::filesystem::path resolve(const std::filesystem::path& path) const;

    [[nodiscard]] std::expected<ResourceManifest, ResourceError>
    loadManifest(const std::filesystem::path& file) const;

    [[nodiscard]] ResourceCache<Image>& images() noexcept { return m_images; }
    [[nodiscard]] const ResourceCache<Image>& images() const noexcept { return m_images; }
    [[nodiscard]] ResourceCache<Model>& models() noexcept { return m_models; }
    [[nodiscard]] const ResourceCache<Model>& models() const noexcept { return m_models; }
    [[nodiscard]] ResourceCache<Font>& fonts() noexcept { return m_fonts; }
    [[nodiscard]] const ResourceCache<Font>& fonts() const noexcept { return m_fonts; }
    [[nodiscard]] ResourceCache<Font2d>& fonts2d() noexcept { return m_fonts2d; }
    [[nodiscard]] const ResourceCache<Font2d>& fonts2d() const noexcept { return m_fonts2d; }
    [[nodiscard]] ResourceCache<Font3d>& fonts3d() noexcept { return m_fonts3d; }
    [[nodiscard]] const ResourceCache<Font3d>& fonts3d() const noexcept { return m_fonts3d; }
    [[nodiscard]] ResourceCache<Sound>& sounds() noexcept { return m_sounds; }
    [[nodiscard]] const ResourceCache<Sound>& sounds() const noexcept { return m_sounds; }
    [[nodiscard]] ResourceCache<Shader>& shaders() noexcept { return m_shaders; }
    [[nodiscard]] const ResourceCache<Shader>& shaders() const noexcept { return m_shaders; }

    [[nodiscard]] std::expected<ResourceHandle<Image>, ResourceError>
    loadImage(const std::filesystem::path& path);
    [[nodiscard]] std::expected<ResourceHandle<Image>, ResourceError>
    loadImage(const ResourceId id, const std::filesystem::path& path);
    [[nodiscard]] AsyncResource<Image> loadImageAsync(const ResourceId id,
                                                      const std::filesystem::path& path);

    [[nodiscard]] std::expected<ResourceHandle<Model>, ResourceError>
    loadModel(const std::filesystem::path& path);
    [[nodiscard]] std::expected<ResourceHandle<Model>, ResourceError>
    loadModel(const ResourceId id, const std::filesystem::path& path);

    [[nodiscard]] std::expected<ResourceHandle<Font>, ResourceError>
    loadFont(const std::filesystem::path& path);
    [[nodiscard]] std::expected<ResourceHandle<Font>, ResourceError>
    loadFont(const ResourceId id, const std::filesystem::path& path);

    [[nodiscard]] std::expected<ResourceHandle<Font2d>, ResourceError>
    loadFont2d(const std::filesystem::path& path);
    [[nodiscard]] std::expected<ResourceHandle<Font2d>, ResourceError>
    loadFont2d(const ResourceId id, const std::filesystem::path& path);

    [[nodiscard]] std::expected<ResourceHandle<Font3d>, ResourceError>
    loadFont3d(const std::filesystem::path& path);
    [[nodiscard]] std::expected<ResourceHandle<Font3d>, ResourceError>
    loadFont3d(const ResourceId id, const std::filesystem::path& path);

    [[nodiscard]] std::expected<ResourceHandle<Sound>, ResourceError>
    loadSound(const std::filesystem::path& path);
    [[nodiscard]] std::expected<ResourceHandle<Sound>, ResourceError>
    loadSound(const ResourceId id, const std::filesystem::path& path);

    [[nodiscard]] std::expected<ResourceHandle<Shader>, ResourceError>
    loadShader(const std::filesystem::path& path);
    [[nodiscard]] std::expected<ResourceHandle<Shader>, ResourceError>
    loadShader(const ResourceId id, const std::filesystem::path& path);

    // Generische Frontdoor; die typisierten Methoden bleiben als Wrapper.
    template <class T>
    [[nodiscard]] std::expected<ResourceHandle<T>, ResourceError>
    load(const std::filesystem::path& path) {
        if constexpr (std::is_same_v<T, Image>) return loadImage(path);
        else if constexpr (std::is_same_v<T, Model>) return loadModel(path);
        else if constexpr (std::is_same_v<T, Font>) return loadFont(path);
        else if constexpr (std::is_same_v<T, Font2d>) return loadFont2d(path);
        else if constexpr (std::is_same_v<T, Font3d>) return loadFont3d(path);
        else if constexpr (std::is_same_v<T, Sound>) return loadSound(path);
        else if constexpr (std::is_same_v<T, Shader>) return loadShader(path);
        else static_assert(!sizeof(T), "ResourceManager::load<T>: nicht unterstuetzter Typ");
    }

    template <class T>
    [[nodiscard]] std::expected<ResourceHandle<T>, ResourceError>
    load(const ResourceId id, const std::filesystem::path& path) {
        if constexpr (std::is_same_v<T, Image>) return loadImage(id, path);
        else if constexpr (std::is_same_v<T, Model>) return loadModel(id, path);
        else if constexpr (std::is_same_v<T, Font>) return loadFont(id, path);
        else if constexpr (std::is_same_v<T, Font2d>) return loadFont2d(id, path);
        else if constexpr (std::is_same_v<T, Font3d>) return loadFont3d(id, path);
        else if constexpr (std::is_same_v<T, Sound>) return loadSound(id, path);
        else if constexpr (std::is_same_v<T, Shader>) return loadShader(id, path);
        else static_assert(!sizeof(T), "ResourceManager::load<T>: nicht unterstuetzter Typ");
    }

    // Prüft alle Caches auf geänderte Datei-Timestamps und lädt sie neu.
    [[nodiscard]] u32 reloadChanged();

private:
    std::filesystem::path m_root;
    ResourceCache<Image> m_images;
    ResourceCache<Model> m_models;
    ResourceCache<Font> m_fonts;
    ResourceCache<Font2d> m_fonts2d;
    ResourceCache<Font3d> m_fonts3d;
    ResourceCache<Sound> m_sounds;
    ResourceCache<Shader> m_shaders;
};

} // namespace sgl
