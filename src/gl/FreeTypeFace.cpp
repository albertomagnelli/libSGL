#include "FreeTypeFace.hpp"

#include "GposKerning.h"

#include <fstream>
#include <mutex>

namespace sgl::detail {
namespace {

FT_Library g_library = nullptr;
std::once_flag g_libraryOnce;

void InitializeLibrary() {
    if (FT_Init_FreeType(&g_library) != 0) {
        g_library = nullptr;
    }
}

} // namespace

void FreeTypeFace::EnsureLibrary() {
    std::call_once(g_libraryOnce, InitializeLibrary);
    if (g_library == nullptr) {
        throw FreeTypeError("FreeType konnte nicht initialisiert werden.");
    }
}

std::shared_ptr<FreeTypeFace> FreeTypeFace::FromMemory(
    const std::span<const u8> trueTypeData) {
    if (trueTypeData.empty()) {
        throw FreeTypeError("FreeType: leerer TrueType-Puffer.");
    }

    EnsureLibrary();

    auto font = std::shared_ptr<FreeTypeFace>(new FreeTypeFace());
    font->m_data.assign(trueTypeData.begin(), trueTypeData.end());

    FT_Error error = FT_New_Memory_Face(
        g_library, font->m_data.data(),
        static_cast<FT_Long>(font->m_data.size()), 0, &font->m_face);
    if (error != 0 || font->m_face == nullptr) {
        throw FreeTypeError("FreeType: TrueType-Daten konnten nicht gelesen werden (" +
                            std::to_string(error) + ").");
    }

    // Unicode ist der einzige Zeichensatz, den die oeffentliche API nutzt.
    (void)FT_Select_Charmap(font->m_face, FT_ENCODING_UNICODE);
    font->m_family = font->m_face->family_name != nullptr
                         ? font->m_face->family_name
                         : std::string{};
    font->m_kerning = GposKerning_Create(
        font->m_data.data(), static_cast<int>(font->m_data.size()),
        static_cast<int>(font->m_face->num_glyphs));
    return font;
}

std::shared_ptr<FreeTypeFace> FreeTypeFace::FromFile(
    const std::filesystem::path& file) {
    std::ifstream input(file, std::ios::binary | std::ios::ate);
    if (!input) {
        throw FreeTypeError("Schrift konnte nicht geoeffnet werden: " + file.string());
    }

    const std::streamsize size = input.tellg();
    if (size <= 0) {
        throw FreeTypeError("Schrift ist leer: " + file.string());
    }

    std::vector<u8> data(static_cast<std::size_t>(size));
    input.seekg(0, std::ios::beg);
    input.read(reinterpret_cast<char*>(data.data()), size);
    if (!input) {
        throw FreeTypeError("Schrift konnte nicht gelesen werden: " + file.string());
    }

    try {
        return FromMemory(data);
    } catch (const FreeTypeError& error) {
        throw FreeTypeError("Schrift '" + file.string() + "': " + error.what());
    }
}

FreeTypeFace::~FreeTypeFace() {
    GposKerning_Destroy(m_kerning);
    m_kerning = nullptr;
    if (m_face != nullptr) {
        FT_Done_Face(m_face);
        m_face = nullptr;
    }
}

u32 FreeTypeFace::unitsPerEm() const noexcept {
    return m_face != nullptr ? static_cast<u32>(m_face->units_per_EM) : 0u;
}

u32 FreeTypeFace::glyphCount() const noexcept {
    return m_face != nullptr ? static_cast<u32>(m_face->num_glyphs) : 0u;
}

u32 FreeTypeFace::glyphIndex(const u32 codepoint) const noexcept {
    if (m_face == nullptr) {
        return 0;
    }
    return static_cast<u32>(
        FT_Get_Char_Index(m_face, static_cast<FT_ULong>(codepoint)));
}

f32 FreeTypeFace::kerningUnits(const u32 leftCodepoint,
                               const u32 rightCodepoint) const noexcept {
    if (m_kerning == nullptr || m_face == nullptr) {
        return 0.0f;
    }
    const u32 left = glyphIndex(leftCodepoint);
    const u32 right = glyphIndex(rightCodepoint);
    if (left == 0 || right == 0) {
        return 0.0f;
    }
    return static_cast<f32>(GposKerning_Lookup(
        m_kerning, static_cast<int>(left), static_cast<int>(right)));
}

} // namespace sgl::detail
