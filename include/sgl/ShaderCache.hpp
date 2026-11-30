#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · ShaderCache
//
// Dedupliziert Shader::FromFile-Aufrufe pro Pfad + Quelloptionen. Der Cache
// haelt shared_ptr<Shader>; Shader selbst bleibt move-only.
// ─────────────────────────────────────────────────────────────────────────────

#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>

#include "sgl/Shader.hpp"

namespace sgl {

class ShaderCache {
public:
    [[nodiscard]] std::expected<std::shared_ptr<Shader>, std::string>
    load(const std::filesystem::path& path);

    [[nodiscard]] std::expected<std::shared_ptr<Shader>, std::string>
    load(const std::filesystem::path& path, const ShaderSourceOptions& options);

    [[nodiscard]] std::shared_ptr<Shader> find(const std::filesystem::path& path) const;

    void clear() noexcept { m_shaders.clear(); }
    [[nodiscard]] std::size_t size() const noexcept { return m_shaders.size(); }

private:
    std::unordered_map<std::string, std::shared_ptr<Shader>> m_shaders;
};

}  // namespace sgl
