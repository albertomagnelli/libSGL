#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// Internes Binärformat für Schriften (Bitmap/SDF/MSDF/Mesh).
//
// Aufbau (Little-Endian, manuell serialisiert):
//
//   Header (80 Bytes)
//   Family-Name (UTF-8, familyBytes)
//   Glyph-Tabelle (32 Bytes je Eintrag)
//   Kerning-Tabelle (12 Bytes je Paar)
//   Payload:
//     * Atlas-Fonts: eingebettetes PNG
//     * Mesh-Fonts:  Positions-/Normalen-/Indexdaten je Glyphe
//
// Die Magic erkennt das Format unabhängig von der Dateiendung. Die konkrete
// Dokumentation steht in docs/font-format.md.
// ─────────────────────────────────────────────────────────────────────────────

#include <sgl/Types.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace sgl::detail {

class FontBinaryError : public std::runtime_error {
public:
    explicit FontBinaryError(const std::string& message)
        : std::runtime_error(message) {}
};

inline constexpr std::array<u8, 8> kFontBinaryMagic{'S', 'G', 'L', 'F',
                                                    'O', 'N', 'T', '\0'};
inline constexpr u32 kFontBinaryVersion = 1;
inline constexpr u32 kFontBinaryHeaderSize = 80;
inline constexpr u32 kFontBinaryNoFallback = 0xFFFFFFFFu;

enum class FontBinaryKind : u32 { Bitmap = 0, Sdf = 1, Msdf = 2, Mesh = 3 };

struct FontBinaryHeader {
    u32 kind{0};
    u32 flags{0};
    u32 glyphCount{0};
    u32 kerningCount{0};
    u32 fallback{kFontBinaryNoFallback};
    u32 unitsPerEm{0};
    u32 familyBytes{0};
    u32 payloadBytes{0};
    f32 emSize{0.0f};
    f32 ascent{0.0f};
    f32 descent{0.0f};
    f32 lineHeight{0.0f};
    f32 spread{0.0f};
};

inline u32 EncodeF32(const f32 value) noexcept {
    return std::bit_cast<u32>(value);
}

inline f32 DecodeF32(const u32 value) noexcept {
    return std::bit_cast<f32>(value);
}

class ByteWriter {
public:
    void U8(const u8 value) { m_data.push_back(value); }

    void U32(const u32 value) {
        m_data.push_back(static_cast<u8>(value & 0xFFu));
        m_data.push_back(static_cast<u8>((value >> 8) & 0xFFu));
        m_data.push_back(static_cast<u8>((value >> 16) & 0xFFu));
        m_data.push_back(static_cast<u8>((value >> 24) & 0xFFu));
    }

    void F32(const f32 value) { U32(EncodeF32(value)); }

    void Bytes(const std::span<const u8> bytes) {
        m_data.insert(m_data.end(), bytes.begin(), bytes.end());
    }

    void String(const std::string_view text) {
        m_data.insert(m_data.end(), text.begin(), text.end());
    }

    [[nodiscard]] const std::vector<u8>& Data() const noexcept { return m_data; }
    [[nodiscard]] std::vector<u8> Take() { return std::move(m_data); }

private:
    std::vector<u8> m_data;
};

class ByteReader {
public:
    explicit ByteReader(const std::span<const u8> data) : m_data(data) {}

    [[nodiscard]] bool U8(u8& value) {
        if (m_offset + 1 > m_data.size()) return false;
        value = m_data[m_offset++];
        return true;
    }

    [[nodiscard]] bool U32(u32& value) {
        if (m_offset + 4 > m_data.size()) return false;
        value = static_cast<u32>(m_data[m_offset]) |
                (static_cast<u32>(m_data[m_offset + 1]) << 8) |
                (static_cast<u32>(m_data[m_offset + 2]) << 16) |
                (static_cast<u32>(m_data[m_offset + 3]) << 24);
        m_offset += 4;
        return true;
    }

    [[nodiscard]] bool F32(f32& value) {
        u32 bits = 0;
        if (!U32(bits)) return false;
        value = DecodeF32(bits);
        return true;
    }

    [[nodiscard]] bool Bytes(const std::span<u8> destination) {
        if (m_offset + destination.size() > m_data.size()) return false;
        std::copy_n(m_data.begin() + static_cast<std::ptrdiff_t>(m_offset),
                    destination.size(), destination.begin());
        m_offset += destination.size();
        return true;
    }

    [[nodiscard]] bool Skip(const std::size_t count) {
        if (m_offset + count > m_data.size()) return false;
        m_offset += count;
        return true;
    }

    [[nodiscard]] std::span<const u8> Remainder() const {
        return m_data.subspan(m_offset);
    }

    [[nodiscard]] std::size_t Position() const noexcept { return m_offset; }
    [[nodiscard]] std::size_t Remaining() const noexcept {
        return m_data.size() - m_offset;
    }

private:
    std::span<const u8> m_data;
    std::size_t m_offset{0};
};

[[nodiscard]] inline bool HasFontBinaryMagic(
    const std::span<const u8> data) noexcept {
    if (data.size() < kFontBinaryMagic.size()) return false;
    for (std::size_t i = 0; i < kFontBinaryMagic.size(); ++i) {
        if (data[i] != kFontBinaryMagic[i]) return false;
    }
    return true;
}

[[nodiscard]] inline std::vector<u8> ReadFileBytes(
    const std::filesystem::path& file) {
    std::ifstream input(file, std::ios::binary);
    if (!input) {
        throw FontBinaryError("Datei konnte nicht geöffnet werden: " +
                              file.string());
    }
    input.seekg(0, std::ios::end);
    const std::streamoff size = input.tellg();
    if (size < 0) {
        throw FontBinaryError("Dateigröße konnte nicht ermittelt werden: " +
                              file.string());
    }
    input.seekg(0, std::ios::beg);
    std::vector<u8> bytes(static_cast<std::size_t>(size));
    if (!bytes.empty()) {
        input.read(reinterpret_cast<char*>(bytes.data()),
                   static_cast<std::streamsize>(bytes.size()));
        if (!input) {
            throw FontBinaryError("Datei konnte nicht vollständig gelesen "
                                  "werden: " +
                                  file.string());
        }
    }
    return bytes;
}

[[nodiscard]] inline bool IsFontBinaryFile(
    const std::filesystem::path& file) {
    std::ifstream input(file, std::ios::binary);
    if (!input) return false;
    std::array<u8, kFontBinaryMagic.size()> magic{};
    input.read(reinterpret_cast<char*>(magic.data()),
               static_cast<std::streamsize>(magic.size()));
    if (!input) return false;
    return HasFontBinaryMagic(magic);
}

inline void WriteFontHeader(ByteWriter& output,
                            const FontBinaryHeader& header) {
    output.Bytes(kFontBinaryMagic);
    output.U32(kFontBinaryVersion);
    output.U32(kFontBinaryHeaderSize);
    output.U32(header.kind);
    output.U32(header.flags);
    output.U32(header.glyphCount);
    output.U32(header.kerningCount);
    output.U32(header.fallback);
    output.U32(header.unitsPerEm);
    output.U32(header.familyBytes);
    output.U32(header.payloadBytes);
    output.F32(header.emSize);
    output.F32(header.ascent);
    output.F32(header.descent);
    output.F32(header.lineHeight);
    output.F32(header.spread);
    output.U32(0);
    output.U32(0);
    output.U32(0);
}

[[nodiscard]] inline FontBinaryHeader ReadFontHeader(ByteReader& input) {
    std::array<u8, kFontBinaryMagic.size()> magic{};
    if (!input.Bytes(magic)) {
        throw FontBinaryError("Schriftdatei ist zu kurz.");
    }
    if (!HasFontBinaryMagic(magic)) {
        throw FontBinaryError("Keine SGL-Font-Magic.");
    }

    u32 version = 0;
    u32 headerSize = 0;
    if (!input.U32(version)) {
        throw FontBinaryError("Schriftkopf ist unvollständig.");
    }
    if (version != kFontBinaryVersion) {
        throw FontBinaryError("Unbekannte Formatversion " +
                              std::to_string(version) + ".");
    }
    if (!input.U32(headerSize)) {
        throw FontBinaryError("Schriftkopf ist unvollständig.");
    }
    if (headerSize != kFontBinaryHeaderSize) {
        throw FontBinaryError("Ungültige Kopfgröße " +
                              std::to_string(headerSize) + ".");
    }

    FontBinaryHeader header;
    u32 reserved = 0;
    if (!input.U32(header.kind) || !input.U32(header.flags) ||
        !input.U32(header.glyphCount) || !input.U32(header.kerningCount) ||
        !input.U32(header.fallback) || !input.U32(header.unitsPerEm) ||
        !input.U32(header.familyBytes) || !input.U32(header.payloadBytes) ||
        !input.F32(header.emSize) || !input.F32(header.ascent) ||
        !input.F32(header.descent) || !input.F32(header.lineHeight) ||
        !input.F32(header.spread) || !input.U32(reserved) ||
        !input.U32(reserved) || !input.U32(reserved)) {
        throw FontBinaryError("Schriftkopf ist unvollständig.");
    }
    return header;
}

}  // namespace sgl::detail
