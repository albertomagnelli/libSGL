#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// Glyphenatlas-Schriften (Bitmap und SDF). Öffentliche Schnittstelle dieses Headers:
//
//   FontError, Font, FromBitmap, FromSdf, FromMsdf, load, LoadDefault,
//   LoadSdf, LoadSdfFromMemory, LoadMsdf, LoadMsdfFromMemory,
//   LoadDefaultSdf, LoadDefaultMsdf, LoadBitmap, LoadBitmapFromMemory
//   EnumerateCodepoints
//   g_defaultFont
//   save, saveBinary, isValid, hasGlyph, kerning, getMissingAdvance
//   setMetrics, addGlyph, addGlyphs, addKerning, setFallback
//   bounds, LineCount, KerningKey, rebuildIndex, DecodeUtf8
//   EncodeUtf8
//
// Beispiel:
//
//   Font font = Font::FromBitmap(atlas, metrics);
//   font.addGlyphs(glyphs);
//   font.addKerning('A', 'V', -1.5f);
//   f32 w = font.measure("Hallo", 24.0f);
// ─────────────────────────────────────────────────────────────────────────────

// ─────────────────────────────────────────────────────────────────────────────
// sgl · Font
//
// Schrift aus einem Atlasbild: entweder als Bitmap (Deckung im Alpha- bzw.
// Graukanal) oder als Signed Distance Field (Distanz im Graukanal, dadurch
// beliebig skalierbar ohne Treppchen).
//
//   * Glyphen mit Atlasrechteck, Anlagepunkt (bearing) und Vorschub (advance)
//   * Schriftmaße (em-Größe, Ascent, Descent, Zeilenhöhe) in Schrifteinheiten
//   * Kerning-Paare, Fallback-Zeichen für unbekannte Codepoints
//   * UTF-8-Texte werden selbst dekodiert (DecodeUtf8), ungültige Bytes -> U+FFFD
//   * Vermessen ohne Zeichnen: measure() und bounds()
//   * Persistenz: Textdatei mit den Maßen, Atlasbild als PNG daneben
//     (save/load) oder ein kompaktes Binärformat mit eingebettetem PNG
//     (saveBinary, automatisch erkannt von load)
//
// RAII: der Atlas ist ein Image im Objekt, kein GL-Objekt, keine rohen Puffer.
// Konventionen: Methoden camelCase, freie Funktionen mit Großbuchstaben,
// bool-Getter mit "is", Member "m_".
//
// Beispiel:
//
//   Font font = Font::Load("assets/fonts/inter_16.font");
//   const f32 breite = font.measure("Hallo Welt", 24.0f);
//   const Rectangle flaeche = font.bounds("Hallo Welt", {20.0f, 40.0f}, 24.0f);
// ─────────────────────────────────────────────────────────────────────────────

#include "Types.hpp"

#include "Geometry.hpp"
#include "Image.hpp"

#include <filesystem>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace sgl {

// ─── Fehler ──────────────────────────────────────────────────────────────────

class FontError : public std::runtime_error {
public:
    explicit FontError(const std::string& message) : std::runtime_error(message) {}
};

// ─── Daten ───────────────────────────────────────────────────────────────────

// Ein Zeichen im Atlas. Alle Maße außer dem Atlasrechteck sind in
// Schrifteinheiten (em = FontMetrics::size).
struct Glyph {
    u32 codepoint{0};
    Rectangle atlas{0.0f, 0.0f, 0.0f, 0.0f};  // Ausschnitt im Atlasbild (Pixel)
    // Versatz vom Anlagepunkt (Grundlinie) zur linken oberen Ecke des Zeichens;
    // y zeigt in Textrichtung nach oben
    vec2 bearing{0.0f, 0.0f};
    f32 advance{0.0f};  // Vorschub bis zum nächsten Zeichen
};

struct FontMetrics {
    f32 size{16.0f};        // em-Größe, auf die Maße und Atlas sich beziehen
    f32 ascent{12.0f};      // über der Grundlinie
    f32 descent{4.0f};      // unter der Grundlinie
    f32 lineHeight{19.0f};  // Zeilenabstand
};

enum class FontKind { Bitmap, Sdf, Msdf };

// Empfohlener SDF/MSDF-Spread (Radius in Atlas-Pixeln) fuer eine EM-Groesse.
[[nodiscard]] f32 RecommendedSpread(f32 emSize) noexcept;

// ─── Schrift ────────────────────────────────────────────────────────────────

class Font {
public:
    Font() = default;  // ungültig, bis Atlas und Glyphen gesetzt sind

    // Atlas mit Deckung (Bitmap) bzw. Distanzfeld (SDF) übernehmen.
    [[nodiscard]] static Font FromBitmap(Image atlas, FontMetrics metrics);
    [[nodiscard]] static Font FromSdf(Image atlas, FontMetrics metrics, f32 spread = 8.0f);
    [[nodiscard]] static Font FromMsdf(Image atlas, FontMetrics metrics, f32 spread = 8.0f);

    // Textdatei lesen/schreiben; das Atlasbild liegt daneben und wird
    // beim Speichern mitgeschrieben (gleicher Dateiname mit .png).
    [[nodiscard]] static Font Load(const std::filesystem::path& file);
    // Eingebettete DejaVu-Teilmenge aus DefaultFont.cpp. Die Glyphen werden
    // beim Aufruf aus dem TrueType-Programm in einen Graustufenatlas gerastert
    // (191 Zeichen, ASCII 32..126 und Latin-1 160..255).
    // emSize = 20 ist auf kleine UI-Schriften bis ca. 20 px abgestimmt.
    [[nodiscard]] static Font LoadDefault(f32 emSize = 20.0f);
    // Erzeugt direkt aus einer TrueType-Datei einen SDF-Font. emSize ist die
    // EM-Groesse im Atlas (Pixel). spread = 0 waehlt automatisch einen zu
    // emSize passenden Radius (RecommendedSpread). Ist codepoints leer, wird
    // die Standard-Teilmenge (ASCII 32..126 und Latin-1 160..255) verwendet.
    [[nodiscard]] static Font LoadSdf(const std::filesystem::path& file,
                                      f32 emSize = 64.0f,
                                      f32 spread = 0.0f,
                                      std::span<const u32> codepoints = {});
    // Wie LoadSdf, aber aus bereits geladenen TrueType-Bytes.
    [[nodiscard]] static Font LoadSdfFromMemory(
        std::span<const u8> trueTypeData, f32 emSize = 64.0f,
        f32 spread = 0.0f, std::span<const u32> codepoints = {});
    // Wie LoadSdf, aber aus der eingebetteten DejaVu-TTF.
    [[nodiscard]] static Font LoadDefaultSdf(f32 emSize = 64.0f,
                                             f32 spread = 0.0f);
    // MSDF-Pendants: scharfe Ecken, drei Distanzkanaele im RGB-Atlas.
    // emSize = 32 ist ein guter Default fuer UI-Text; fuer sehr grosse
    // Darstellungen explizit 48/64 uebergeben.
    [[nodiscard]] static Font LoadMsdf(const std::filesystem::path& file,
                                       f32 emSize = 32.0f,
                                       f32 spread = 0.0f,
                                       std::span<const u32> codepoints = {});
    [[nodiscard]] static Font LoadMsdfFromMemory(
        std::span<const u8> trueTypeData, f32 emSize = 32.0f,
        f32 spread = 0.0f, std::span<const u32> codepoints = {});
    [[nodiscard]] static Font LoadDefaultMsdf(f32 emSize = 32.0f,
                                              f32 spread = 0.0f);
    // Bitmap-Font direkt aus einer TrueType-Datei bzw. aus TrueType-Bytes
    // erzeugen. codepoints leer -> Standard-Teilmenge; Default-emSize 20 ist
    // fuer kleine Schriften bis ca. 20 px optimiert.
    [[nodiscard]] static Font LoadBitmap(const std::filesystem::path& file,
                                         f32 emSize = 20.0f,
                                         std::span<const u32> codepoints = {});
    [[nodiscard]] static Font LoadBitmapFromMemory(
        std::span<const u8> trueTypeData, f32 emSize = 20.0f,
        std::span<const u32> codepoints = {});
    void save(const std::filesystem::path& file) const;
    // Binärformat mit eingebettetem PNG. Wird von Load() automatisch erkannt.
    // family ist optionaler Klartextname für Metadaten/Tools.
    void saveBinary(const std::filesystem::path& file,
                    std::string_view family = {}) const;

    // ── Zustand ──────────────────────────────────────────────────────────────
    [[nodiscard]] bool isValid() const noexcept;
    [[nodiscard]] bool isSdf() const noexcept { return m_kind == FontKind::Sdf; }
    [[nodiscard]] bool isMsdf() const noexcept { return m_kind == FontKind::Msdf; }
    [[nodiscard]] bool isDistanceField() const noexcept {
        return m_kind != FontKind::Bitmap;
    }
    [[nodiscard]] FontKind getKind() const noexcept { return m_kind; }
    [[nodiscard]] const Image& getAtlas() const noexcept { return m_atlas; }
    [[nodiscard]] const FontMetrics& getMetrics() const noexcept { return m_metrics; }
    [[nodiscard]] f32 getSpread() const noexcept { return m_spread; }
    // EM-Groesse in Atlas-Einheiten (identisch zu getMetrics().size).
    [[nodiscard]] f32 getEmSize() const noexcept { return m_metrics.size; }
    // TrueType-Einheiten pro EM der Quelle; 0, wenn unbekannt.
    [[nodiscard]] u32 getUnitsPerEm() const noexcept { return m_unitsPerEm; }
    void setUnitsPerEm(u32 unitsPerEm) noexcept { m_unitsPerEm = unitsPerEm; }
    // (Ascent + Descent) / EM, z. B. 1.164 bei DejaVu Sans.
    [[nodiscard]] f32 getLineHeightRatio() const noexcept;
    // EM-Pixelgroesse, deren Ascent+Descent der gewuenschten Zeilenhoehe
    // entspricht. Nuetzlich, um alte "Ascent+Descent = pixelSize"-Werte
    // auf die EM-basierte Skalierung umzurechnen.
    [[nodiscard]] f32 pixelSizeForLineHeight(f32 lineHeightPixels) const noexcept;
    [[nodiscard]] const std::vector<Glyph>& getGlyphs() const noexcept { return m_glyphs; }

    // nullptr, wenn der Codepoint nicht vorhanden ist
    [[nodiscard]] const Glyph* getGlyph(u32 codepoint) const;
    [[nodiscard]] bool hasGlyph(u32 codepoint) const;
    // Anpassung des Vorschubs für ein Paar (0, wenn kein Kerning hinterlegt ist)
    [[nodiscard]] f32 kerning(u32 left, u32 right) const;
    // Vorschub für Zeichen, die in der Schrift fehlen (Anteil der em-Größe)
    [[nodiscard]] f32 getMissingAdvance() const noexcept;

    // ── Aufbau ───────────────────────────────────────────────────────────────
    void setMetrics(const FontMetrics& metrics);
    void addGlyph(const Glyph &glyph);
    void addGlyphs(std::span<const Glyph> glyphs);
    void addKerning(u32 left, u32 right, f32 adjustment);
    // Zeichen für unbekannte Codepoints (z. B. '?')
    void setFallback(u32 codepoint);
    [[nodiscard]] std::optional<u32> getFallback() const noexcept { return m_fallback; }

    // ── Vermessen (pixelSize = gewünschte em-Größe in Pixeln) ────────────────
    // Breite der breitesten Zeile
    [[nodiscard]] f32 measure(std::string_view utf8, f32 pixelSize) const;
    // Umschließendes Rechteck ab position (linke obere Ecke der ersten Zeile)
    [[nodiscard]] Rectangle bounds(std::string_view utf8, const vec2& position, f32 pixelSize) const;
    static i32 LineCount(std::string_view utf8) ;

private:
    [[nodiscard]] static Font LoadText(const std::filesystem::path& file);
    [[nodiscard]] static Font LoadBinary(const std::filesystem::path& file);
    [[nodiscard]] static u64 KerningKey(u32 left, u32 right) {
        return (static_cast<u64>(left) << 32) | static_cast<u64>(right);
    }
    void rebuildIndex();

    Image m_atlas{};
    FontMetrics m_metrics{};
    FontKind m_kind{FontKind::Bitmap};
    f32 m_spread{8.0f};
    u32 m_unitsPerEm{0};
    std::vector<Glyph> m_glyphs{};
    std::unordered_map<u32, std::size_t> m_glyphIndex{};
    std::unordered_map<u64, f32> m_kerning{};
    std::optional<u32> m_fallback{};
};

// ─── Freie Helfer ───────────────────────────────────────────────────────────

// Standardschrift der Bibliothek. Wird beim ersten Window::Create einmalig
// geladen und ist danach global verfügbar; ohne Fenster ist sie ungültig.
extern Font g_defaultFont;

// UTF-8 -> Codepoints; ungültige Sequenzen werden zu U+FFFD.
std::vector<u32> DecodeUtf8(std::string_view text);
// Umgekehrt, für Meldungen und Dateien.
std::string EncodeUtf8(u32 codepoint);
// Alle Unicode-Codepoints, die die Schrift über ihre Unicode-Charmap abbildet.
// Nützlich für Font-Generatoren; wirft FontError, wenn die Datei nicht lesbar
// ist.
std::vector<u32> EnumerateCodepoints(const std::filesystem::path& fontFile);

}  // namespace sgl
