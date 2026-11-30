#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · TextLayout
//
// Mehrzeiliger Text mit Umbruch und Ausrichtung. Arbeitet CPU-seitig mit den
// Metriken von Font (Bitmap/SDF) und Font2d (MeshFont) und ist damit auch ohne
// OpenGL testbar.
//
//   TextLayoutOptions options;
//   options.maxWidth = 320.0f;
//   options.align = TextAlign::Center;
//
//   const TextLayoutResult layout = LayoutText(font, "langer Text ...", 18.0f, options);
//   // layout.lines[i].offset ist relativ zum Textblock-Ursprung.
// ─────────────────────────────────────────────────────────────────────────────

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Font.hpp"
#include "MeshFont.hpp"
#include "Types.hpp"

namespace sgl {

enum class TextAlign : u8 {
    Left,
    Center,
    Right,
};

struct TextLayoutOptions {
    f32 maxWidth{0.0f}; // 0 = kein Umbruch
    f32 lineSpacing{1.0f};
    TextAlign align{TextAlign::Left};
};

struct TextLine {
    std::string text;
    f32 width{0.0f};
    vec2 offset{0.0f};
};

struct TextLayoutResult {
    std::vector<TextLine> lines;
    f32 width{0.0f};
    f32 height{0.0f};
    f32 lineHeight{0.0f};
};

namespace detail {

inline std::size_t Utf8SequenceLength(const char lead) noexcept {
    const auto byte = static_cast<unsigned char>(lead);
    if ((byte & 0x80u) == 0u)
        return 1;
    if ((byte & 0xE0u) == 0xC0u)
        return 2;
    if ((byte & 0xF0u) == 0xE0u)
        return 3;
    if ((byte & 0xF8u) == 0xF0u)
        return 4;
    return 1;
}

inline f32 LineHeightPixels(const Font& font, const f32 pixelSize) noexcept {
    const FontMetrics& metrics = font.getMetrics();
    const f32 scale = metrics.size > 0.0f ? pixelSize / metrics.size : 1.0f;
    return metrics.lineHeight * scale;
}

inline f32 LineHeightPixels(const Font2d& font, const f32 pixelSize) noexcept {
    return font.getLineHeight() * pixelSize;
}

template <typename FontT>
TextLayoutResult LayoutTextImpl(const FontT& font, const std::string_view text, const f32 pixelSize,
                                const TextLayoutOptions& options) {
    TextLayoutResult result;
    if (text.empty() || pixelSize <= 0.0f) {
        return result;
    }

    const f32 maximumWidth = std::max(options.maxWidth, 0.0f);
    const f32 lineHeight =
        std::max(LineHeightPixels(font, pixelSize) * std::max(options.lineSpacing, 0.0f), 1.0f);
    result.lineHeight = lineHeight;

    std::vector<std::string> wrapped;
    std::size_t lineStart = 0;
    while (lineStart <= text.size()) {
        const std::size_t newline = text.find('\n', lineStart);
        const std::string_view sourceLine =
            text.substr(lineStart, newline == std::string_view::npos ? std::string_view::npos
                                                                     : newline - lineStart);

        if (maximumWidth <= 0.0f) {
            wrapped.emplace_back(sourceLine);
        } else {
            std::string current;
            std::size_t cursor = 0;
            while (cursor < sourceLine.size()) {
                while (cursor < sourceLine.size() &&
                       (sourceLine[cursor] == ' ' || sourceLine[cursor] == '\t')) {
                    ++cursor;
                }
                if (cursor >= sourceLine.size()) {
                    break;
                }

                const std::size_t wordStart = cursor;
                while (cursor < sourceLine.size() && sourceLine[cursor] != ' ' &&
                       sourceLine[cursor] != '\t') {
                    ++cursor;
                }
                std::string word(sourceLine.substr(wordStart, cursor - wordStart));

                const std::string candidate = current.empty() ? word : current + " " + word;
                if (font.measure(candidate, pixelSize) <= maximumWidth) {
                    current = candidate;
                    continue;
                }

                if (!current.empty()) {
                    wrapped.push_back(current);
                    current.clear();
                }

                if (font.measure(word, pixelSize) <= maximumWidth) {
                    current = std::move(word);
                    continue;
                }

                // Einzelnes Wort ist breiter als die Zeile: an UTF-8-Grenzen
                // hart umbrechen.
                std::string chunk;
                std::size_t wordOffset = 0;
                while (wordOffset < word.size()) {
                    const std::size_t length =
                        std::max<std::size_t>(1, Utf8SequenceLength(word[wordOffset]));
                    const std::string next =
                        chunk + word.substr(wordOffset, std::min(length, word.size() - wordOffset));
                    if (!chunk.empty() && font.measure(next, pixelSize) > maximumWidth) {
                        wrapped.push_back(chunk);
                        chunk.clear();
                        continue;
                    }
                    chunk = next;
                    wordOffset += length;
                }
                current = std::move(chunk);
            }

            if (!current.empty()) {
                wrapped.push_back(current);
            } else if (sourceLine.empty()) {
                wrapped.emplace_back();
            }
        }

        if (newline == std::string_view::npos) {
            break;
        }
        lineStart = newline + 1;
    }

    if (wrapped.empty()) {
        wrapped.emplace_back();
    }

    result.lines.reserve(wrapped.size());
    for (std::string& line : wrapped) {
        TextLine entry;
        entry.width = font.measure(line, pixelSize);
        entry.text = std::move(line);
        result.width = std::max(result.width, entry.width);
        result.lines.push_back(std::move(entry));
    }

    const f32 alignmentWidth = maximumWidth > 0.0f ? maximumWidth : result.width;
    for (std::size_t i = 0; i < result.lines.size(); ++i) {
        TextLine& line = result.lines[i];
        f32 x = 0.0f;
        if (options.align == TextAlign::Center) {
            x = (alignmentWidth - line.width) * 0.5f;
        } else if (options.align == TextAlign::Right) {
            x = alignmentWidth - line.width;
        }
        line.offset = vec2(x, static_cast<f32>(i) * lineHeight);
    }
    result.height = static_cast<f32>(result.lines.size()) * lineHeight;
    return result;
}

} // namespace detail

[[nodiscard]] inline TextLayoutResult LayoutText(const Font& font, const std::string_view text,
                                                 const f32 pixelSize,
                                                 const TextLayoutOptions& options = {}) {
    return detail::LayoutTextImpl(font, text, pixelSize, options);
}

[[nodiscard]] inline TextLayoutResult LayoutText(const Font2d& font, const std::string_view text,
                                                 const f32 pixelSize,
                                                 const TextLayoutOptions& options = {}) {
    return detail::LayoutTextImpl(font, text, pixelSize, options);
}

} // namespace sgl
