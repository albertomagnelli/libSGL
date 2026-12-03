#include <sgl/Font.hpp>

#include <sgl/DefaultFont.hpp>

#include "FontBinary.hpp"
#include "FreeTypeFace.hpp"

#include <ext/import-font.h>
#include <msdfgen.h>
#include <sgl/Log.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <limits>
#include <sstream>

namespace sgl {
namespace {

constexpr auto kReplacementCharacter = 0xFFFDu;
// Vorschub für Zeichen, die in der Schrift fehlen (Anteil der em-Größe)
constexpr auto kMissingAdvanceRatio = 0.25f;

[[noreturn]] void ThrowFontError(const std::string &file, const i32 line,
                                 const std::string &text) {
  throw FontError(file + ":" + std::to_string(line) + ": " + text);
}

} // namespace

// ─── Erzeugen ───────────────────────────────────────────────────────────────

Font Font::FromBitmap(Image atlas, const FontMetrics metrics) {
  Font font;
  font.m_atlas = std::move(atlas);
  font.m_metrics = metrics;
  font.m_kind = FontKind::Bitmap;
  return font;
}

Font Font::FromSdf(Image atlas, const FontMetrics metrics, const f32 spread) {
  Font font;
  font.m_atlas = std::move(atlas);
  font.m_metrics = metrics;
  font.m_kind = FontKind::Sdf;
  font.m_spread = std::max(spread, 0.5f);
  return font;
}

Font Font::FromMsdf(Image atlas, const FontMetrics metrics, const f32 spread) {
  Font font;
  font.m_atlas = std::move(atlas);
  font.m_metrics = metrics;
  font.m_kind = FontKind::Msdf;
  font.m_spread = std::max(spread, 0.5f);
  return font;
}

f32 RecommendedSpread(const f32 emSize) noexcept {
  return std::clamp(emSize * 0.125f, 2.0f, 16.0f);
}

// ─── Zugriff ────────────────────────────────────────────────────────────────

void Font::rebuildIndex() {
  m_glyphIndex.clear();
  for (std::size_t index = 0; index < m_glyphs.size(); ++index) {
    m_glyphIndex[m_glyphs[index].codepoint] = index;
  }
}

bool Font::isValid() const noexcept {
  return !m_atlas.isEmpty() && !m_glyphs.empty() && m_metrics.size > 0.0f;
}

const Glyph *Font::getGlyph(const u32 codepoint) const {
  if (const auto found = m_glyphIndex.find(codepoint);
      found != m_glyphIndex.end()) {
    return &m_glyphs[found->second];
  }
  if (m_fallback.has_value()) {
    if (const auto substitute = m_glyphIndex.find(*m_fallback);
        substitute != m_glyphIndex.end()) {
      return &m_glyphs[substitute->second];
    }
  }
  return nullptr;
}

bool Font::hasGlyph(const u32 codepoint) const {
  return m_glyphIndex.contains(codepoint);
}

f32 Font::getMissingAdvance() const noexcept {
  return m_metrics.size * kMissingAdvanceRatio;
}

f32 Font::getLineHeightRatio() const noexcept {
  if (m_metrics.size <= 0.0f) {
    return 0.0f;
  }
  return (m_metrics.ascent + m_metrics.descent) / m_metrics.size;
}

f32 Font::pixelSizeForLineHeight(const f32 lineHeightPixels) const noexcept {
  const f32 ratio = getLineHeightRatio();
  return ratio > 0.0f ? lineHeightPixels / ratio : 0.0f;
}

f32 Font::kerning(const u32 left, const u32 right) const {
  const auto found = m_kerning.find(KerningKey(left, right));
  return found != m_kerning.end() ? found->second : 0.0f;
}

void Font::setMetrics(const FontMetrics &metrics) { m_metrics = metrics; }

void Font::addGlyph(const Glyph &glyphValue) {
  m_glyphIndex[glyphValue.codepoint] = m_glyphs.size();
  m_glyphs.push_back(glyphValue);
}

void Font::addGlyphs(std::span<const Glyph> glyphs) {
  for (const Glyph &value : glyphs) {
    addGlyph(value);
  }
}

void Font::addKerning(const u32 left, const u32 right, const f32 adjustment) {
  m_kerning[KerningKey(left, right)] = adjustment;
}

void Font::setFallback(const u32 codepoint) { m_fallback = codepoint; }

// ─── Vermessen ──────────────────────────────────────────────────────────────

f32 Font::measure(const std::string_view utf8, const f32 pixelSize) const {
  if (!isValid() || pixelSize <= 0.0f) {
    return 0.0f;
  }
  const f32 scale = pixelSize / m_metrics.size;
  const f32 missingAdvance = m_metrics.size * kMissingAdvanceRatio;

  auto widest = 0.0f;
  auto current = 0.0f;
  std::optional<u32> previous;
  for (const u32 codepoint : DecodeUtf8(utf8)) {
    if (codepoint == '\n') {
      widest = std::max(widest, current);
      current = 0.0f;
      previous.reset();
      continue;
    }
    if (codepoint == '\r') {
      continue;
    }
    if (codepoint == '\t') {
      const Glyph *space = getGlyph(' ');
      current +=
          (space != nullptr ? space->advance : missingAdvance) * 4.0f * scale;
      previous.reset();
      continue;
    }
    if (previous.has_value()) {
      current += kerning(*previous, codepoint) * scale;
    }
    const Glyph *entry = getGlyph(codepoint);
    current += (entry != nullptr ? entry->advance : missingAdvance) * scale;
    previous = codepoint;
  }
  return std::max(widest, current);
}

i32 Font::LineCount(const std::string_view utf8) {
  if (utf8.empty()) {
    return 0;
  }
  auto lines = 1;
  for (const char character : utf8) {
    if (character == '\n') {
      ++lines;
    }
  }
  return lines;
}

Rectangle Font::bounds(const std::string_view utf8, const vec2 &position,
                       const f32 pixelSize) const {
  if (!isValid() || pixelSize <= 0.0f) {
    return Rectangle{position.x, position.y, 0.0f, 0.0f};
  }
  const f32 scale = pixelSize / m_metrics.size;
  const i32 lines = LineCount(utf8);
  const f32 width = measure(utf8, pixelSize);
  const f32 height = lines <= 0
                         ? 0.0f
                         : (static_cast<f32>(lines - 1) * m_metrics.lineHeight +
                            m_metrics.ascent + m_metrics.descent) *
                               scale;
  return Rectangle{position.x, position.y, width, height};
}

// ─── Speichern und Laden ────────────────────────────────────────────────────

void Font::save(const std::filesystem::path &file) const {
  if (!isValid()) {
    throw FontError("save: Schrift enthält keinen Atlas oder keine Glyphen");
  }
  std::filesystem::path atlasName = file.stem();
  atlasName += ".png";
  const std::filesystem::path atlasPath =
      file.parent_path().empty() ? atlasName : file.parent_path() / atlasName;
  ImageIO::Save(m_atlas, atlasPath);

  std::ofstream output(file, std::ios::trunc);
  if (!output) {
    throw FontError("Schriftdatei konnte nicht geschrieben werden: " +
                    file.string());
  }
  output.precision(6);
  output << "sgl-font 1\n";
  output << "kind "
         << (isMsdf() ? "msdf" : (isSdf() ? "sdf" : "bitmap")) << "\n";
  output << "size " << m_metrics.size << "\n";
  output << "ascent " << m_metrics.ascent << "\n";
  output << "descent " << m_metrics.descent << "\n";
  output << "lineHeight " << m_metrics.lineHeight << "\n";
  output << "spread " << m_spread << "\n";
  if (m_unitsPerEm > 0) {
    output << "unitsPerEm " << m_unitsPerEm << "\n";
  }
  output << "atlas " << atlasName.string() << "\n";
  for (const Glyph &entry : m_glyphs) {
    output << "glyph " << entry.codepoint << ' ' << entry.atlas.x << ' '
           << entry.atlas.y << ' ' << entry.atlas.width << ' '
           << entry.atlas.height << ' ' << entry.bearing.x << ' '
           << entry.bearing.y << ' ' << entry.advance << "\n";
  }
  for (const auto &[key, adjustment] : m_kerning) {
    output << "kerning " << static_cast<u32>(key >> 32) << ' '
           << static_cast<u32>(key & 0xFFFFFFFFu) << ' ' << adjustment << "\n";
  }
  if (m_fallback.has_value()) {
    output << "fallback " << *m_fallback << "\n";
  }
  if (!output) {
    throw FontError("Schreiben der Schriftdatei fehlgeschlagen: " +
                    file.string());
  }
  SLOGD << "Schrift gespeichert: " << file.string() << " (" << m_glyphs.size()
       << " Glyphen)";
}

void Font::saveBinary(const std::filesystem::path &file,
                      const std::string_view family) const {
  if (!isValid()) {
    throw FontError("saveBinary: Schrift enthält keinen Atlas oder keine "
                    "Glyphen");
  }
  if (family.size() > std::numeric_limits<u32>::max()) {
    throw FontError("saveBinary: Family-Name ist zu lang");
  }

  std::vector<u8> png;
  try {
    png = ImageIO::Encode(m_atlas, ImageFileFormat::Png);
  } catch (const ImageError &error) {
    throw FontError(std::string("saveBinary: Atlas konnte nicht als PNG "
                                "kodiert werden: ") +
                    error.what());
  }
  if (png.size() > std::numeric_limits<u32>::max()) {
    throw FontError("saveBinary: Atlas-PNG ist zu groß");
  }

  std::vector<std::pair<u64, f32>> kerning(m_kerning.begin(), m_kerning.end());
  std::sort(kerning.begin(), kerning.end(),
            [](const auto &left, const auto &right) {
              return left.first < right.first;
            });

  detail::FontBinaryHeader header;
  header.kind = static_cast<u32>(
      isMsdf() ? detail::FontBinaryKind::Msdf
               : (isSdf() ? detail::FontBinaryKind::Sdf
                          : detail::FontBinaryKind::Bitmap));
  header.glyphCount = static_cast<u32>(m_glyphs.size());
  header.kerningCount = static_cast<u32>(kerning.size());
  header.fallback = m_fallback.value_or(detail::kFontBinaryNoFallback);
  header.unitsPerEm = m_unitsPerEm;
  header.familyBytes = static_cast<u32>(family.size());
  header.payloadBytes = static_cast<u32>(png.size());
  header.emSize = m_metrics.size;
  header.ascent = m_metrics.ascent;
  header.descent = m_metrics.descent;
  header.lineHeight = m_metrics.lineHeight;
  header.spread = m_spread;

  detail::ByteWriter output;
  detail::WriteFontHeader(output, header);
  output.String(family);
  for (const Glyph &entry : m_glyphs) {
    output.U32(entry.codepoint);
    output.F32(entry.atlas.x);
    output.F32(entry.atlas.y);
    output.F32(entry.atlas.width);
    output.F32(entry.atlas.height);
    output.F32(entry.bearing.x);
    output.F32(entry.bearing.y);
    output.F32(entry.advance);
  }
  for (const auto &[key, adjustment] : kerning) {
    output.U32(static_cast<u32>(key >> 32));
    output.U32(static_cast<u32>(key & 0xFFFFFFFFu));
    output.F32(adjustment);
  }
  output.Bytes(png);

  if (!file.parent_path().empty()) {
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    if (error) {
      throw FontError("saveBinary: Verzeichnis konnte nicht angelegt werden: " +
                      error.message());
    }
  }
  std::ofstream stream(file, std::ios::binary | std::ios::trunc);
  if (!stream) {
    throw FontError("saveBinary: Schriftdatei konnte nicht geschrieben "
                    "werden: " +
                    file.string());
  }
  const std::vector<u8> &bytes = output.Data();
  stream.write(reinterpret_cast<const char *>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
  if (!stream) {
    throw FontError("saveBinary: Schreiben der Schriftdatei fehlgeschlagen: " +
                    file.string());
  }
  SLOGD << "Binäre Schrift gespeichert: " << file.string() << " ("
        << m_glyphs.size() << " Glyphen, " << bytes.size() << " Bytes)";
}

Font Font::Load(const std::filesystem::path &file) {
  if (detail::IsFontBinaryFile(file)) {
    return LoadBinary(file);
  }
  return LoadText(file);
}

Font Font::LoadText(const std::filesystem::path &file) {
  std::ifstream input(file);
  if (!input) {
    throw FontError("Schriftdatei konnte nicht geöffnet werden: " +
                    file.string());
  }

  Font font;
  std::string line;
  std::string atlasName;
  auto headerSeen = false;
  auto lineNumber = 0;

  while (std::getline(input, line)) {
    ++lineNumber;
    if (line.empty() || line.front() == '#') {
      continue;
    }
    std::istringstream stream(line);
    std::string keyword;
    stream >> keyword;

    if (keyword == "sgl-font" || keyword == "libray-font") {
      auto version = 0;
      stream >> version;
      if (stream.fail() || version != 1) {
        ThrowFontError(file.string(), lineNumber, "unbekannte Formatversion");
      }
      headerSeen = true;
      continue;
    }
    if (!headerSeen) {
      ThrowFontError(file.string(), lineNumber,
                     "Kopfzeile 'sgl-font 1' fehlt");
    }

    if (keyword == "kind") {
      std::string kind;
      stream >> kind;
      if (kind == "sdf") {
        font.m_kind = FontKind::Sdf;
      } else if (kind == "msdf") {
        font.m_kind = FontKind::Msdf;
      } else if (kind == "bitmap") {
        font.m_kind = FontKind::Bitmap;
      } else {
        ThrowFontError(file.string(), lineNumber,
                       "kind muss 'bitmap', 'sdf' oder 'msdf' sein");
      }
    } else if (keyword == "size") {
      stream >> font.m_metrics.size;
    } else if (keyword == "ascent") {
      stream >> font.m_metrics.ascent;
    } else if (keyword == "descent") {
      stream >> font.m_metrics.descent;
    } else if (keyword == "lineHeight") {
      stream >> font.m_metrics.lineHeight;
    } else if (keyword == "spread") {
      stream >> font.m_spread;
    } else if (keyword == "unitsPerEm") {
      stream >> font.m_unitsPerEm;
      if (stream.fail()) {
        ThrowFontError(file.string(), lineNumber,
                       "unitsPerEm erwartet: einheiten");
      }
    } else if (keyword == "atlas") {
      stream >> atlasName;
    } else if (keyword == "fallback") {
      u32 codepoint = 0;
      stream >> codepoint;
      font.m_fallback = codepoint;
    } else if (keyword == "glyph") {
      Glyph entry;
      auto atlasX = 0.0f;
      auto atlasY = 0.0f;
      auto atlasWidth = 0.0f;
      auto atlasHeight = 0.0f;
      stream >> entry.codepoint >> atlasX >> atlasY >> atlasWidth >>
          atlasHeight >> entry.bearing.x >> entry.bearing.y >> entry.advance;
      entry.atlas = Rectangle{atlasX, atlasY, atlasWidth, atlasHeight};
      if (stream.fail()) {
        ThrowFontError(
            file.string(), lineNumber,
            "glyph erwartet: codepoint x y breite hoehe bearingX bearingY "
            "vorschub");
      }
      font.m_glyphs.push_back(entry);
    } else if (keyword == "kerning") {
      u32 left = 0;
      u32 right = 0;
      auto adjustment = 0.0f;
      stream >> left >> right >> adjustment;
      if (stream.fail()) {
        ThrowFontError(file.string(), lineNumber,
                       "kerning erwartet: linke rechte anpassung");
      }
      font.m_kerning[KerningKey(left, right)] = adjustment;
    } else {
      ThrowFontError(file.string(), lineNumber,
                     "unbekannter Schlüssel '" + keyword + "'");
    }
  }

  if (!headerSeen) {
    throw FontError("Schriftdatei ohne Kopfzeile: " + file.string());
  }
  if (atlasName.empty()) {
    throw FontError("Schriftdatei ohne Atlasangabe: " + file.string());
  }

  const std::filesystem::path atlasPath = file.parent_path().empty()
                                              ? std::filesystem::path(atlasName)
                                              : file.parent_path() / atlasName;
  try {
    font.m_atlas = ImageIO::Load(atlasPath);
  } catch (const ImageError &error) {
    throw FontError(std::string("Atlas konnte nicht geladen werden: ") +
                    error.what());
  }

  font.rebuildIndex();
  if (!font.isValid()) {
    throw FontError("Schrift enthält keine Glyphen: " + file.string());
  }
  SLOGD << "Schrift geladen: " << file.string() << " (" << font.m_glyphs.size()
       << " Glyphen)";
  return font;
}

Font Font::LoadBinary(const std::filesystem::path &file) {
  try {
    const std::vector<u8> bytes = detail::ReadFileBytes(file);
    detail::ByteReader input(bytes);
    const detail::FontBinaryHeader header = detail::ReadFontHeader(input);

    if (header.kind == static_cast<u32>(detail::FontBinaryKind::Mesh)) {
      throw FontError("Binäre Mesh-Schrift muss mit Font3d::FromFile geladen "
                      "werden: " +
                      file.string());
    }
    if (header.kind > static_cast<u32>(detail::FontBinaryKind::Msdf)) {
      throw FontError("Unbekannte Schriftart in Binärdatei: " + file.string());
    }
    if (header.glyphCount == 0) {
      throw FontError("Binäre Schrift enthält keine Glyphen: " + file.string());
    }
    if (header.emSize <= 0.0f || !std::isfinite(header.emSize) ||
        !std::isfinite(header.ascent) || !std::isfinite(header.descent) ||
        !std::isfinite(header.lineHeight) || !std::isfinite(header.spread)) {
      throw FontError("Ungültige Schriftmetriken in Binärdatei: " +
                      file.string());
    }

    if (header.familyBytes > input.Remaining()) {
      throw FontError("Abgeschnittener Family-Name in Binärdatei: " +
                      file.string());
    }
    std::vector<u8> familyBytes(header.familyBytes);
    if (!input.Bytes(familyBytes)) {
      throw FontError("Abgeschnittener Family-Name in Binärdatei: " +
                      file.string());
    }
    const std::string family(reinterpret_cast<const char *>(familyBytes.data()),
                             familyBytes.size());
    (void)family;

    if (header.glyphCount >
        input.Remaining() / static_cast<std::size_t>(32)) {
      throw FontError("Glyphentabelle ist abgeschnitten: " + file.string());
    }

    Font font;
    font.m_kind = header.kind == static_cast<u32>(detail::FontBinaryKind::Msdf)
                      ? FontKind::Msdf
                      : (header.kind ==
                                 static_cast<u32>(detail::FontBinaryKind::Sdf)
                             ? FontKind::Sdf
                             : FontKind::Bitmap);
    font.m_metrics.size = header.emSize;
    font.m_metrics.ascent = header.ascent;
    font.m_metrics.descent = header.descent;
    font.m_metrics.lineHeight = header.lineHeight;
    font.m_spread = header.spread;
    font.m_unitsPerEm = header.unitsPerEm;
    if (header.fallback != detail::kFontBinaryNoFallback) {
      font.m_fallback = header.fallback;
    }

    font.m_glyphs.reserve(header.glyphCount);
    for (u32 index = 0; index < header.glyphCount; ++index) {
      Glyph entry;
      f32 atlasX = 0.0f;
      f32 atlasY = 0.0f;
      f32 atlasWidth = 0.0f;
      f32 atlasHeight = 0.0f;
      if (!input.U32(entry.codepoint) || !input.F32(atlasX) ||
          !input.F32(atlasY) || !input.F32(atlasWidth) ||
          !input.F32(atlasHeight) || !input.F32(entry.bearing.x) ||
          !input.F32(entry.bearing.y) || !input.F32(entry.advance)) {
        throw FontError("Glyphentabelle ist abgeschnitten: " + file.string());
      }
      entry.atlas = Rectangle{atlasX, atlasY, atlasWidth, atlasHeight};
      if (!std::isfinite(entry.atlas.x) || !std::isfinite(entry.atlas.y) ||
          !std::isfinite(entry.atlas.width) ||
          !std::isfinite(entry.atlas.height) ||
          !std::isfinite(entry.bearing.x) ||
          !std::isfinite(entry.bearing.y) || !std::isfinite(entry.advance) ||
          entry.atlas.x < 0.0f || entry.atlas.y < 0.0f ||
          entry.atlas.width < 0.0f || entry.atlas.height < 0.0f) {
        throw FontError("Ungültiger Glypheneintrag in Binärdatei: " +
                        file.string());
      }
      font.m_glyphs.push_back(entry);
    }

    if (header.kerningCount >
        input.Remaining() / static_cast<std::size_t>(12)) {
      throw FontError("Kerning-Tabelle ist abgeschnitten: " + file.string());
    }
    for (u32 index = 0; index < header.kerningCount; ++index) {
      u32 left = 0;
      u32 right = 0;
      f32 adjustment = 0.0f;
      if (!input.U32(left) || !input.U32(right) ||
          !input.F32(adjustment) || !std::isfinite(adjustment)) {
        throw FontError("Kerning-Tabelle ist abgeschnitten: " + file.string());
      }
      font.m_kerning[KerningKey(left, right)] = adjustment;
    }

    if (header.payloadBytes > input.Remaining()) {
      throw FontError("PNG-Payload ist abgeschnitten: " + file.string());
    }
    const std::span<const u8> png =
        input.Remainder().first(header.payloadBytes);

    LoadOptions options;
    options.forceFormat = font.isMsdf() ? ImageFormat::Rgb : ImageFormat::Gray;
    try {
      font.m_atlas = ImageIO::LoadFromMemory(png, options);
    } catch (const ImageError &error) {
      throw FontError(std::string("Atlas konnte nicht dekodiert werden: ") +
                      error.what());
    }

    for (const Glyph &entry : font.m_glyphs) {
      if (entry.atlas.width <= 0.0f || entry.atlas.height <= 0.0f) {
        continue;
      }
      const f32 maxX = static_cast<f32>(font.m_atlas.getWidth()) + 0.5f;
      const f32 maxY = static_cast<f32>(font.m_atlas.getHeight()) + 0.5f;
      if (entry.atlas.x + entry.atlas.width > maxX ||
          entry.atlas.y + entry.atlas.height > maxY) {
        throw FontError("Glyphenrechteck liegt außerhalb des Atlas: " +
                        file.string());
      }
    }

    font.rebuildIndex();
    if (!font.isValid()) {
      throw FontError("Binäre Schrift ist ungültig: " + file.string());
    }
    SLOGD << "Binäre Schrift geladen: " << file.string() << " ("
          << font.m_glyphs.size() << " Glyphen)";
    return font;
  } catch (const detail::FontBinaryError &error) {
    throw FontError(error.what());
  }
}

// ─── Eingebettete Standardschrift ───────────────────────────────────────────

namespace {

constexpr auto kDefaultAtlasWidth = 1024;
constexpr auto kDefaultAtlasPadding = 1;
// Mehr Abstand fuer Bitmap-Atlanten mit Mipmaps, damit tiefere Mip-Level
// nicht in die Nachbarglyphen bluten.
constexpr auto kBitmapAtlasPadding = 4;
constexpr auto kDefaultAtlasMaxHeight = 4096;

std::vector<u32> DefaultCodepoints() {
  std::vector<u32> codepoints;
  codepoints.reserve(detail::DefaultFontGlyphCount);
  for (u32 codepoint = 32; codepoint <= 126; ++codepoint) {
    codepoints.push_back(codepoint);
  }
  for (u32 codepoint = 160; codepoint <= 255; ++codepoint) {
    codepoints.push_back(codepoint);
  }
  return codepoints;
}

struct RasterGlyph {
  u32 codepoint{0};
  i32 width{0};
  i32 height{0};
  i32 xOffset{0};
  i32 yOffset{0};
  f32 advance{0.0f};
  i32 channels{1};
  std::vector<u8> bitmap{};
  i32 x{0};
  i32 y{0};
};

// Einfache Regalpackung: Zeilen von links nach rechts, Atlas waechst nach
// unten. Liefert die benoetigte Atlas-Hoehe oder -1, wenn das Bild nicht passt.
i32 PackRasterGlyphs(std::vector<RasterGlyph> &raster, const i32 atlasWidth,
                     const i32 atlasPadding, const i32 maxHeight) {
  i32 penX = atlasPadding;
  i32 penY = atlasPadding;
  auto rowHeight = 0;

  for (RasterGlyph &entry : raster) {
    if (entry.width > atlasWidth - (2 * atlasPadding)) {
      return -1;
    }
    if (penX + entry.width + atlasPadding > atlasWidth) {
      penX = atlasPadding;
      penY += rowHeight + atlasPadding;
      rowHeight = 0;
    }
    entry.x = penX;
    entry.y = penY;
    penX += entry.width + atlasPadding;
    rowHeight = std::max(rowHeight, entry.height);
  }

  const i32 atlasHeight = penY + rowHeight + atlasPadding;
  if (atlasHeight <= 0 || atlasHeight > maxHeight) {
    return -1;
  }
  return atlasHeight;
}

std::shared_ptr<detail::FreeTypeFace> FaceFromMemory(
    std::span<const u8> trueTypeData, const char *context) {
  try {
    return detail::FreeTypeFace::FromMemory(trueTypeData);
  } catch (const detail::FreeTypeError &error) {
    throw FontError(std::string(context) + ": " + error.what());
  }
}

std::shared_ptr<detail::FreeTypeFace> FaceFromFile(
    const std::filesystem::path &file, const char *context) {
  try {
    return detail::FreeTypeFace::FromFile(file);
  } catch (const detail::FreeTypeError &error) {
    throw FontError(std::string(context) + ": " + error.what());
  }
}

FontMetrics MetricsFor(const detail::FreeTypeFace &typeface, const f32 emSize) {
  const FT_Face face = typeface.face();
  const f32 units = static_cast<f32>(typeface.unitsPerEm());
  const f32 scale = units > 0.0f ? emSize / units : 0.0f;

  FontMetrics metrics;
  metrics.size = emSize;
  metrics.ascent = static_cast<f32>(face->ascender) * scale;
  metrics.descent = static_cast<f32>(-face->descender) * scale;
  metrics.lineHeight = static_cast<f32>(face->height) * scale;
  return metrics;
}

f32 KerningFor(const detail::FreeTypeFace &typeface, const u32 left,
               const u32 right, const f32 scale) {
  return typeface.kerningUnits(left, right) * scale;
}

void AddKerning(Font &font, const detail::FreeTypeFace &typeface,
                const std::span<const u32> charset, const f32 scale) {
  for (const u32 left : charset) {
    for (const u32 right : charset) {
      const f32 adjustment = KerningFor(typeface, left, right, scale);
      if (adjustment != 0.0f) {
        font.addKerning(left, right, adjustment);
      }
    }
  }
}

Font BuildBitmapFont(const std::shared_ptr<detail::FreeTypeFace> &typeface,
                     const f32 emSize, std::span<const u32> codepoints) {
  FT_Face face = typeface->face();
  const f32 height = std::max(emSize, 1.0f);
  const FT_F26Dot6 pixelSize =
      static_cast<FT_F26Dot6>(std::lround(height * 64.0f));
  if (FT_Set_Char_Size(face, 0, pixelSize, 0, 0) != 0) {
    throw FontError("LoadBitmapFromMemory: Schriftgroesse konnte nicht gesetzt werden");
  }

  const FontMetrics metrics = MetricsFor(*typeface, height);
  const f32 unitsScale =
      typeface->unitsPerEm() > 0
          ? height / static_cast<f32>(typeface->unitsPerEm())
          : 0.0f;

  std::vector<u32> defaultCodepoints;
  std::span<const u32> charset = codepoints;
  if (charset.empty()) {
    defaultCodepoints = DefaultCodepoints();
    charset = defaultCodepoints;
  }

  std::vector<RasterGlyph> raster;
  raster.reserve(charset.size());

  for (const u32 codepoint : charset) {
    const FT_UInt glyphIndex = FT_Get_Char_Index(face, codepoint);
    if (glyphIndex == 0) {
      continue;
    }

    if (FT_Load_Glyph(face, glyphIndex,
                      FT_LOAD_DEFAULT | FT_LOAD_TARGET_LIGHT |
                          FT_LOAD_NO_BITMAP) != 0) {
      throw FontError("LoadBitmapFromMemory: Glyphe U+" +
                      std::to_string(codepoint) + " konnte nicht geladen werden");
    }
    if (FT_Render_Glyph(face->glyph, FT_RENDER_MODE_NORMAL) != 0) {
      throw FontError("LoadBitmapFromMemory: Glyphe U+" +
                      std::to_string(codepoint) + " konnte nicht gerastert werden");
    }

    FT_GlyphSlot slot = face->glyph;
    RasterGlyph entry;
    entry.codepoint = codepoint;
    entry.width = static_cast<i32>(slot->bitmap.width);
    entry.height = static_cast<i32>(slot->bitmap.rows);
    entry.xOffset = slot->bitmap_left;
    entry.yOffset = -slot->bitmap_top;
    entry.advance = static_cast<f32>(slot->advance.x) / 64.0f;

    if (entry.width > 0 && entry.height > 0 && slot->bitmap.buffer != nullptr) {
      entry.bitmap.resize(static_cast<std::size_t>(entry.width) *
                          static_cast<std::size_t>(entry.height));
      for (i32 row = 0; row < entry.height; ++row) {
        const u8 *source =
            slot->bitmap.buffer + row * slot->bitmap.pitch;
        std::copy_n(source, entry.width,
                    entry.bitmap.data() +
                        static_cast<std::size_t>(row) * entry.width);
      }
    }

    raster.push_back(std::move(entry));
  }

  if (raster.empty()) {
    throw FontError("LoadBitmapFromMemory: keine Glyphen erzeugt");
  }

  const i32 atlasHeight = PackRasterGlyphs(
      raster, kDefaultAtlasWidth, kBitmapAtlasPadding, kDefaultAtlasMaxHeight);
  if (atlasHeight <= 0) {
    throw FontError("LoadBitmapFromMemory: Glyphen passen nicht in den Atlas (" +
                    std::to_string(kDefaultAtlasWidth) + " px breit)");
  }

  Image atlas(kDefaultAtlasWidth, atlasHeight, ImageFormat::Gray, 0);
  for (const RasterGlyph &entry : raster) {
    for (i32 row = 0; row < entry.height; ++row) {
      const u8 *source =
          entry.bitmap.data() +
          static_cast<std::size_t>(row) * static_cast<std::size_t>(entry.width);
      u8 *target = atlas.getScanline(entry.y + row) + entry.x;
      std::copy_n(source, entry.width, target);
    }
  }

  Font font = Font::FromBitmap(std::move(atlas), metrics);
  font.setUnitsPerEm(typeface->unitsPerEm());
  for (const RasterGlyph &entry : raster) {
    Glyph glyph;
    glyph.codepoint = entry.codepoint;
    glyph.atlas = Rectangle{
        static_cast<f32>(entry.x), static_cast<f32>(entry.y),
        static_cast<f32>(entry.width), static_cast<f32>(entry.height)};
    glyph.bearing =
        vec2(static_cast<f32>(entry.xOffset), -static_cast<f32>(entry.yOffset));
    glyph.advance = entry.advance;
    font.addGlyph(glyph);
  }
  font.setFallback('?');
  AddKerning(font, *typeface, charset, unitsScale);

  SLOGD << "Bitmap-Schrift erzeugt: " << font.getGlyphs().size() << " Glyphen, "
        << "Atlas " << kDefaultAtlasWidth << 'x' << atlasHeight;
  return font;
}

Font BuildDistanceFieldFont(const std::shared_ptr<detail::FreeTypeFace> &typeface,
                            const f32 emSize, const f32 spread,
                            std::span<const u32> codepoints, const bool msdf) {
  FT_Face face = typeface->face();
  const f32 height = std::max(emSize, 1.0f);
  const f32 sdfSpread =
      spread > 0.0f ? std::max(spread, 0.5f) : RecommendedSpread(height);
  const u32 unitsPerEm = typeface->unitsPerEm();
  if (unitsPerEm == 0) {
    throw FontError("Distance-Field: ungueltige unitsPerEm");
  }

  const FontMetrics metrics = MetricsFor(*typeface, height);
  const f64 outlineScale = 1.0 / static_cast<f64>(unitsPerEm);
  const f64 pixelScale = static_cast<f64>(height);
  const f32 advanceScale = height / static_cast<f32>(unitsPerEm);
  const i32 padding = static_cast<i32>(std::ceil(sdfSpread));

  std::vector<u32> defaultCodepoints;
  std::span<const u32> charset = codepoints;
  if (charset.empty()) {
    defaultCodepoints = DefaultCodepoints();
    charset = defaultCodepoints;
  }

  std::vector<RasterGlyph> raster;
  raster.reserve(charset.size());

  for (const u32 codepoint : charset) {
    const FT_UInt glyphIndex = FT_Get_Char_Index(face, codepoint);
    if (glyphIndex == 0) {
      continue;
    }

    if (FT_Load_Glyph(face, glyphIndex,
                      FT_LOAD_NO_SCALE | FT_LOAD_NO_HINTING |
                          FT_LOAD_NO_BITMAP) != 0) {
      throw FontError("Distance-Field: Glyphe U+" +
                      std::to_string(codepoint) + " konnte nicht geladen werden");
    }

    FT_GlyphSlot slot = face->glyph;
    RasterGlyph entry;
    entry.codepoint = codepoint;
    entry.channels = msdf ? 3 : 1;
    entry.advance = static_cast<f32>(slot->advance.x) * advanceScale;

    if (slot->format == FT_GLYPH_FORMAT_OUTLINE &&
        slot->outline.n_points > 0) {
      msdfgen::Shape shape;
      if (msdfgen::readFreetypeOutline(shape, &slot->outline, outlineScale) !=
          0) {
        throw FontError("Distance-Field: Kontur von U+" +
                        std::to_string(codepoint) + " konnte nicht gelesen werden");
      }

      shape.normalize();
      if (msdf) {
        msdfgen::edgeColoringSimple(shape, 3.0);
      }

      if (!shape.validate()) {
        SLOGW << "Distance-Field: Glyphe " << codepoint
              << " hat ungueltige Konturen und wird uebersprungen";
      } else {
        const msdfgen::Shape::Bounds bounds = shape.getBounds();
        const i32 width = std::max(
            1, static_cast<i32>(
                   std::ceil((bounds.r - bounds.l) * pixelScale)) +
                   2 * padding);
        const i32 rows = std::max(
            1, static_cast<i32>(
                   std::ceil((bounds.t - bounds.b) * pixelScale)) +
                   2 * padding);

        const msdfgen::Projection projection(
            msdfgen::Vector2(pixelScale, pixelScale),
            msdfgen::Vector2(
                -bounds.l + padding / pixelScale,
                -bounds.b + padding / pixelScale));
        const msdfgen::Range range(-sdfSpread / pixelScale,
                                   sdfSpread / pixelScale);

        entry.width = width;
        entry.height = rows;
        entry.bitmap.resize(static_cast<std::size_t>(width) *
                            static_cast<std::size_t>(rows) *
                            static_cast<std::size_t>(entry.channels));

        if (msdf) {
          msdfgen::Bitmap<float, 3> bitmap(width, rows);
          msdfgen::MSDFGeneratorConfig config;
          msdfgen::generateMSDF(bitmap, shape, projection, range, config);
          for (i32 y = 0; y < rows; ++y) {
            const float *source = bitmap(0, rows - 1 - y);
            for (i32 x = 0; x < width; ++x) {
              for (i32 channel = 0; channel < 3; ++channel) {
                const f32 value =
                    std::clamp(source[x * 3 + channel], 0.0f, 1.0f);
                entry.bitmap[(static_cast<std::size_t>(y) * width + x) * 3 +
                             channel] =
                    static_cast<u8>(std::lround(value * 255.0f));
              }
            }
          }
        } else {
          msdfgen::Bitmap<float, 1> bitmap(width, rows);
          msdfgen::GeneratorConfig config;
          msdfgen::generateSDF(bitmap, shape, projection, range, config);
          for (i32 y = 0; y < rows; ++y) {
            const float *source = bitmap(0, rows - 1 - y);
            for (i32 x = 0; x < width; ++x) {
              const f32 value = std::clamp(source[x], 0.0f, 1.0f);
              entry.bitmap[static_cast<std::size_t>(y) * width + x] =
                  static_cast<u8>(std::lround(value * 255.0f));
            }
          }
        }

        entry.xOffset = static_cast<i32>(
            std::lround(bounds.l * pixelScale - static_cast<double>(padding)));
        entry.yOffset = static_cast<i32>(
            -std::lround(bounds.t * pixelScale + static_cast<double>(padding)));
      }
    }

    raster.push_back(std::move(entry));
  }

  if (raster.empty()) {
    throw FontError("Distance-Field: keine Glyphen erzeugt");
  }

  const i32 atlasHeight = PackRasterGlyphs(
      raster, kDefaultAtlasWidth, kDefaultAtlasPadding, kDefaultAtlasMaxHeight);
  if (atlasHeight <= 0) {
    throw FontError("Distance-Field: Glyphen passen nicht in den Atlas (" +
                    std::to_string(kDefaultAtlasWidth) + " px breit)");
  }

  const ImageFormat format = msdf ? ImageFormat::Rgb : ImageFormat::Gray;
  Image atlas(kDefaultAtlasWidth, atlasHeight, format, 0);
  for (const RasterGlyph &entry : raster) {
    for (i32 row = 0; row < entry.height; ++row) {
      const u8 *source =
          entry.bitmap.data() +
          static_cast<std::size_t>(row) * static_cast<std::size_t>(entry.width) *
              static_cast<std::size_t>(entry.channels);
      u8 *target = atlas.getScanline(entry.y + row) +
                   static_cast<std::size_t>(entry.x) *
                       static_cast<std::size_t>(entry.channels);
      std::copy_n(source, static_cast<std::size_t>(entry.width) *
                              static_cast<std::size_t>(entry.channels),
                  target);
    }
  }

  Font font = msdf ? Font::FromMsdf(std::move(atlas), metrics, sdfSpread)
                   : Font::FromSdf(std::move(atlas), metrics, sdfSpread);
  font.setUnitsPerEm(unitsPerEm);
  for (const RasterGlyph &entry : raster) {
    Glyph glyph;
    glyph.codepoint = entry.codepoint;
    glyph.atlas = Rectangle{
        static_cast<f32>(entry.x), static_cast<f32>(entry.y),
        static_cast<f32>(entry.width), static_cast<f32>(entry.height)};
    glyph.bearing =
        vec2(static_cast<f32>(entry.xOffset), -static_cast<f32>(entry.yOffset));
    glyph.advance = entry.advance;
    font.addGlyph(glyph);
  }
  font.setFallback('?');
  AddKerning(font, *typeface, charset, advanceScale);

  SLOGD << (msdf ? "MSDF" : "SDF") << "-Schrift erzeugt: "
        << font.getGlyphs().size() << " Glyphen, Atlas " << kDefaultAtlasWidth
        << 'x' << atlasHeight;
  return font;
}

} // namespace
Font Font::LoadDefault(const f32 emSize) {
  try {
    Font font = LoadBitmapFromMemory(GetDefaultFontData(), emSize,
                                     DefaultCodepoints());
    SLOGD << "Standardschrift geladen: " << font.getGlyphs().size()
          << " Glyphen, Atlas " << font.getAtlas().getWidth() << 'x'
          << font.getAtlas().getHeight();
    return font;
  } catch (const FontError &error) {
    SLOGE << "Standardschrift: " << error.what();
    return Font{};
  }
}

Font Font::LoadSdf(const std::filesystem::path &file, const f32 emSize,
                   const f32 spread, const std::span<const u32> codepoints) {
  return BuildDistanceFieldFont(FaceFromFile(file, "SDF-Schrift"), emSize,
                                spread, codepoints, false);
}

Font Font::LoadSdfFromMemory(const std::span<const u8> trueTypeData,
                             const f32 emSize, const f32 spread,
                             const std::span<const u32> codepoints) {
  return BuildDistanceFieldFont(FaceFromMemory(trueTypeData, "SDF-Schrift"),
                                emSize, spread, codepoints, false);
}

Font Font::LoadMsdf(const std::filesystem::path &file, const f32 emSize,
                    const f32 spread, const std::span<const u32> codepoints) {
  return BuildDistanceFieldFont(FaceFromFile(file, "MSDF-Schrift"), emSize,
                                spread, codepoints, true);
}

Font Font::LoadMsdfFromMemory(const std::span<const u8> trueTypeData,
                              const f32 emSize, const f32 spread,
                              const std::span<const u32> codepoints) {
  return BuildDistanceFieldFont(FaceFromMemory(trueTypeData, "MSDF-Schrift"),
                                emSize, spread, codepoints, true);
}

Font Font::LoadDefaultSdf(const f32 emSize, const f32 spread) {
  return LoadSdfFromMemory(GetDefaultFontData(), emSize, spread,
                           DefaultCodepoints());
}

Font Font::LoadDefaultMsdf(const f32 emSize, const f32 spread) {
  return LoadMsdfFromMemory(GetDefaultFontData(), emSize, spread,
                            DefaultCodepoints());
}

Font Font::LoadBitmap(const std::filesystem::path &file, const f32 emSize,
                      const std::span<const u32> codepoints) {
  return BuildBitmapFont(FaceFromFile(file, "Bitmap-Schrift"), emSize,
                         codepoints);
}

Font Font::LoadBitmapFromMemory(const std::span<const u8> trueTypeData,
                                const f32 emSize,
                                const std::span<const u32> codepoints) {
  return BuildBitmapFont(FaceFromMemory(trueTypeData, "Bitmap-Schrift"), emSize,
                         codepoints);
}

Font g_defaultFont{};

// ─── UTF-8 ──────────────────────────────────────────────────────────────────

std::vector<u32> DecodeUtf8(const std::string_view text) {
  std::vector<u32> codepoints;
  codepoints.reserve(text.size());

  std::size_t index = 0;
  while (index < text.size()) {
    const auto lead = static_cast<u8>(text[index]);
    u32 value = 0;
    i32 continuationCount = 0;
    u32 minimum = 0;

    if (lead < 0x80) {
      value = lead;
    } else if ((lead & 0xE0) == 0xC0) {
      value = lead & 0x1Fu;
      continuationCount = 1;
      minimum = 0x80u;
    } else if ((lead & 0xF0) == 0xE0) {
      value = lead & 0x0Fu;
      continuationCount = 2;
      minimum = 0x800u;
    } else if ((lead & 0xF8) == 0xF0) {
      value = lead & 0x07u;
      continuationCount = 3;
      minimum = 0x10000u;
    } else {
      codepoints.push_back(kReplacementCharacter);
      ++index;
      continue;
    }

    auto valid = true;
    for (auto offset = 1; offset <= continuationCount; ++offset) {
      const std::size_t position = index + static_cast<std::size_t>(offset);
      if (position >= text.size()) {
        valid = false;
        break;
      }
      const auto continuation = static_cast<u8>(text[position]);
      if ((continuation & 0xC0) != 0x80) {
        valid = false;
        break;
      }
      value = (value << 6) | (continuation & 0x3Fu);
    }
    if (!valid || (continuationCount > 0 && value < minimum) ||
        value > 0x10FFFFu || (value >= 0xD800u && value <= 0xDFFFu)) {
      codepoints.push_back(kReplacementCharacter);
      ++index;
      continue;
    }
    codepoints.push_back(value);
    index += static_cast<std::size_t>(continuationCount) + 1;
  }
  return codepoints;
}

std::string EncodeUtf8(u32 codepoint) {
  std::string text;
  if (codepoint > 0x10FFFFu || (codepoint >= 0xD800u && codepoint <= 0xDFFFu)) {
    codepoint = kReplacementCharacter;
  }
  if (codepoint < 0x80u) {
    text.push_back(static_cast<char>(codepoint));
  } else if (codepoint < 0x800u) {
    text.push_back(static_cast<char>(0xC0u | (codepoint >> 6)));
    text.push_back(static_cast<char>(0x80u | (codepoint & 0x3Fu)));
  } else if (codepoint < 0x10000u) {
    text.push_back(static_cast<char>(0xE0u | (codepoint >> 12)));
    text.push_back(static_cast<char>(0x80u | ((codepoint >> 6) & 0x3Fu)));
    text.push_back(static_cast<char>(0x80u | (codepoint & 0x3Fu)));
  } else {
    text.push_back(static_cast<char>(0xF0u | (codepoint >> 18)));
    text.push_back(static_cast<char>(0x80u | ((codepoint >> 12) & 0x3Fu)));
    text.push_back(static_cast<char>(0x80u | ((codepoint >> 6) & 0x3Fu)));
    text.push_back(static_cast<char>(0x80u | (codepoint & 0x3Fu)));
  }
  return text;
}
std::vector<u32> EnumerateCodepoints(const std::filesystem::path &fontFile) {
  try {
    const auto face = detail::FreeTypeFace::FromFile(fontFile);
    if (face == nullptr || !face->isValid()) {
      return {};
    }

    std::vector<u32> codepoints;
    FT_UInt glyphIndex = 0;
    FT_ULong codepoint =
        FT_Get_First_Char(face->face(), &glyphIndex);
    while (glyphIndex != 0) {
      if (codepoint <= 0x10FFFFu) {
        codepoints.push_back(static_cast<u32>(codepoint));
      }
      codepoint = FT_Get_Next_Char(face->face(), codepoint, &glyphIndex);
    }
    return codepoints;
  } catch (const detail::FreeTypeError &error) {
    throw FontError(error.what());
  }
}

std::span<const u8> GetDefaultFontData() {
    return std::span(detail::g_defaultFontData,detail::g_defaultFontDataSize);
}
} // namespace sgl
