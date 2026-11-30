#include <sgl/ShaderCache.hpp>

#include <algorithm>
#include <sstream>

namespace sgl {
namespace {

std::string MakeKey(const std::filesystem::path& path, const ShaderSourceOptions& options) {
    std::ostringstream key;
    key << std::filesystem::absolute(path).lexically_normal().string();

    if (options.version.has_value()) {
        key << "|v" << *options.version << '|' << options.versionProfile;
    } else {
        key << "|vnone";
    }

    auto includes = options.includePaths;
    std::sort(includes.begin(), includes.end());
    for (const auto& include : includes) {
        key << "|i" << include.lexically_normal().string();
    }

    auto defines = options.defines;
    std::sort(defines.begin(), defines.end());
    for (const auto& [name, value] : defines) {
        key << "|d" << name << '=' << value;
    }

    auto bindings = options.attributeBindings;
    std::vector<std::pair<std::string, i32>> sortedBindings(bindings.begin(), bindings.end());
    std::sort(sortedBindings.begin(), sortedBindings.end());
    for (const auto& [name, location] : sortedBindings) {
        key << "|a" << name << '=' << location;
    }

    key << "|depth" << options.maxIncludeDepth;
    return key.str();
}

}  // namespace

std::expected<std::shared_ptr<Shader>, std::string>
ShaderCache::load(const std::filesystem::path& path) {
    return load(path, ShaderSourceOptions{});
}

std::expected<std::shared_ptr<Shader>, std::string>
ShaderCache::load(const std::filesystem::path& path, const ShaderSourceOptions& options) {
    const std::string key = MakeKey(path, options);
    if (const auto found = m_shaders.find(key); found != m_shaders.end()) {
        return found->second;
    }

    try {
        auto shader = std::make_shared<Shader>(Shader::FromFile(path, options));
        m_shaders.emplace(key, shader);
        return shader;
    } catch (const std::exception& error) {
        return std::unexpected(std::string("Shader konnte nicht geladen werden: ") + error.what());
    }
}

std::shared_ptr<Shader> ShaderCache::find(const std::filesystem::path& path) const {
    const auto found = m_shaders.find(MakeKey(path, ShaderSourceOptions{}));
    return found == m_shaders.end() ? nullptr : found->second;
}

}  // namespace sgl
