#pragma once

#include "sgl/Types.hpp"

#include <ft2build.h>
#include FT_FREETYPE_H

#include <filesystem>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

struct GposKerning;

namespace sgl::detail {

class FreeTypeError : public std::runtime_error {
public:
    explicit FreeTypeError(const std::string& message) : std::runtime_error(message) {}
};

// Eine geladene FreeType-Schrift. Besitzt FT_Face und – bei Memory-Fonts –
// die TrueType-Bytes, auf die FreeType intern zeigt.
class FreeTypeFace final {
public:
    [[nodiscard]] static std::shared_ptr<FreeTypeFace> FromMemory(
        std::span<const u8> trueTypeData);
    [[nodiscard]] static std::shared_ptr<FreeTypeFace> FromFile(
        const std::filesystem::path& file);

    ~FreeTypeFace();

    FreeTypeFace(const FreeTypeFace&) = delete;
    FreeTypeFace& operator=(const FreeTypeFace&) = delete;

    [[nodiscard]] FT_Face face() const noexcept { return m_face; }
    [[nodiscard]] bool isValid() const noexcept { return m_face != nullptr; }
    [[nodiscard]] u32 unitsPerEm() const noexcept;
    [[nodiscard]] u32 glyphCount() const noexcept;
    [[nodiscard]] const std::string& familyName() const noexcept { return m_family; }

    [[nodiscard]] u32 glyphIndex(u32 codepoint) const noexcept;

    // GPOS-/kern-Unterschneidung in Font-Einheiten.
    [[nodiscard]] f32 kerningUnits(u32 leftCodepoint,
                                   u32 rightCodepoint) const noexcept;

private:
    FreeTypeFace() = default;

    static void EnsureLibrary();

    FT_Face m_face{nullptr};
    std::vector<u8> m_data;
    std::string m_family;
    GposKerning* m_kerning{nullptr};
};

} // namespace sgl::detail
