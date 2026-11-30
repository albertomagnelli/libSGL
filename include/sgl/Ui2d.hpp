#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · Ui2d
//
// Kleine Immediate-Mode-UI-Schicht für HUDs und Debug-Menüs. Zeichnet direkt in
// den aktuell aktiven Batch2d:
//
//   BeginBatch2d(&batch);
//   ui.button("start", Rectangle{40, 40, 200, 48}, "Start");
//   ui.label(Rectangle{40, 100, 300, 80}, "Mehrzeiliger Text ...");
//   EndBatch2d();
//
// Kein Retained-Mode, keine Layout-Engine: Die Widgets bekommen ihre Rechtecke
// vom Aufrufer. Das reicht für HUDs, Debug-Menüs und Prototypen.
// ─────────────────────────────────────────────────────────────────────────────

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>

#include "Color.hpp"
#include "Geometry.hpp"
#include "Input.hpp"
#include "Render2d.hpp"
#include "TextLayout.hpp"
#include "Types.hpp"

namespace sgl {

struct UiTheme {
    Color panel{20, 24, 32, 235};
    Color surface{38, 44, 56, 255};
    Color surfaceHover{55, 64, 80, 255};
    Color surfacePressed{28, 34, 44, 255};
    Color accent{70, 160, 240, 255};
    Color text{235, 240, 250, 255};
    Color muted{150, 160, 180, 255};
    Color disabled{80, 86, 100, 255};
    f32 rounding{0.15f};
    f32 padding{8.0f};
    f32 textSize{16.0f};
    f32 borderThickness{1.0f};
};

class Ui2d {
public:
    void setTheme(const UiTheme& theme) noexcept { m_theme = theme; }
    [[nodiscard]] const UiTheme& getTheme() const noexcept { return m_theme; }
    UiTheme& getTheme() noexcept { return m_theme; }

    void setFont(const Font2d* font) noexcept { m_font = font; }
    [[nodiscard]] const Font2d* getFont() const noexcept { return m_font; }

    void panel(const Rectangle bounds) const {
        DrawRectangleRounded(bounds, m_theme.rounding, m_theme.panel);
    }

    void label(const Rectangle bounds, const std::string_view text,
               const TextAlign align = TextAlign::Left,
               const std::optional<Color> color = std::nullopt) const {
        DrawTextIn(bounds, text, align, color.value_or(m_theme.text));
    }

    [[nodiscard]] bool button(const std::string_view id, const Rectangle bounds,
                              const std::string_view text) {
        const vec2 mouse = GetMousePosition();
        const bool hovered = bounds.contains(mouse);
        const bool active = IsActive(id);

        if (hovered && IsMouseButtonPressed(MouseButton::Left)) {
            m_activeId.assign(id);
        }

        bool clicked = false;
        if (active && IsMouseButtonReleased(MouseButton::Left)) {
            clicked = hovered;
            m_activeId.clear();
        }

        const bool pressed = active && IsMouseButtonDown(MouseButton::Left);
        const Color fill =
            pressed ? m_theme.surfacePressed : (hovered ? m_theme.surfaceHover : m_theme.surface);

        DrawRectangleRounded(bounds, m_theme.rounding, fill);
        if (hovered || pressed) {
            DrawRectangleRoundedLines(bounds, m_theme.rounding, m_theme.accent,
                                      m_theme.borderThickness);
        }
        DrawTextIn(bounds, text, TextAlign::Center, m_theme.text);
        return clicked;
    }

    [[nodiscard]] bool checkbox(const std::string_view id, const Rectangle bounds,
                                const std::string_view text, bool& value) {
        (void)id;
        const vec2 mouse = GetMousePosition();
        const bool hovered = bounds.contains(mouse);
        bool changed = false;

        if (hovered && IsMouseButtonPressed(MouseButton::Left)) {
            value = !value;
            changed = true;
        }

        const f32 boxSize = std::min(std::max(bounds.height - 8.0f, 12.0f), 24.0f);
        const Rectangle box{bounds.x, bounds.y + (bounds.height - boxSize) * 0.5f, boxSize,
                            boxSize};
        DrawRectangleRounded(box, m_theme.rounding, m_theme.surface);
        DrawRectangleRoundedLines(box, m_theme.rounding, hovered ? m_theme.accent : m_theme.muted,
                                  m_theme.borderThickness);
        if (value) {
            DrawLine(vec2(box.x + boxSize * 0.22f, box.y + boxSize * 0.52f),
                     vec2(box.x + boxSize * 0.43f, box.y + boxSize * 0.74f), m_theme.accent, 2.5f);
            DrawLine(vec2(box.x + boxSize * 0.43f, box.y + boxSize * 0.74f),
                     vec2(box.x + boxSize * 0.80f, box.y + boxSize * 0.27f), m_theme.accent, 2.5f);
        }

        if (!text.empty()) {
            const Rectangle labelBounds{bounds.x + boxSize + m_theme.padding, bounds.y,
                                        std::max(bounds.width - boxSize - m_theme.padding, 0.0f),
                                        bounds.height};
            DrawTextIn(labelBounds, text, TextAlign::Left, m_theme.text);
        }
        return changed;
    }

    [[nodiscard]] bool slider(const std::string_view id, const Rectangle bounds, f32& value,
                              const f32 minimum, const f32 maximum) {
        if (maximum <= minimum) {
            return false;
        }

        const vec2 mouse = GetMousePosition();
        const bool hovered = bounds.contains(mouse);
        const bool active = IsActive(id);

        if (hovered && IsMouseButtonPressed(MouseButton::Left)) {
            m_activeId.assign(id);
        }

        bool changed = false;
        f32 next = value;
        if ((active || (hovered && IsMouseButtonPressed(MouseButton::Left))) &&
            IsMouseButtonDown(MouseButton::Left)) {
            const f32 t =
                std::clamp((mouse.x - bounds.x) / std::max(bounds.width, 1.0f), 0.0f, 1.0f);
            next = minimum + (maximum - minimum) * t;
        }
        if (active && IsMouseButtonReleased(MouseButton::Left)) {
            m_activeId.clear();
        }
        if (next != value) {
            value = next;
            changed = true;
        }

        const f32 knobRadius = std::min(std::max(bounds.height * 0.45f, 6.0f), 12.0f);
        const Rectangle track{bounds.x + knobRadius, bounds.y + bounds.height * 0.5f - 3.0f,
                              std::max(bounds.width - knobRadius * 2.0f, 1.0f), 6.0f};
        const f32 t = std::clamp((value - minimum) / (maximum - minimum), 0.0f, 1.0f);
        const f32 knobX = track.x + track.width * t;

        DrawRectangleRounded(track, 1.0f, m_theme.surface);
        DrawRectangleRounded(Rectangle{track.x, track.y, track.width * t, track.height}, 1.0f,
                             m_theme.accent);
        DrawCircle(vec2(knobX, track.y + track.height * 0.5f), knobRadius,
                   (hovered || active) ? m_theme.accent : m_theme.surfaceHover);
        return changed;
    }

    void progressBar(const Rectangle bounds, f32 value) const {
        const f32 t = std::clamp(value, 0.0f, 1.0f);
        DrawRectangleRounded(bounds, m_theme.rounding, m_theme.surface);
        if (t > 0.0f) {
            DrawRectangleRounded(Rectangle{bounds.x, bounds.y, bounds.width * t, bounds.height},
                                 m_theme.rounding, m_theme.accent);
        }
        DrawRectangleRoundedLines(bounds, m_theme.rounding, m_theme.muted, m_theme.borderThickness);
    }

    [[nodiscard]] bool isHovered(const Rectangle bounds) const {
        return bounds.contains(GetMousePosition());
    }

private:
    [[nodiscard]] bool IsActive(const std::string_view id) const noexcept {
        return std::string_view(m_activeId) == id;
    }

    void DrawTextIn(const Rectangle bounds, const std::string_view text, const TextAlign align,
                    const Color color) const {
        if (text.empty()) {
            return;
        }

        const Rectangle inner{bounds.x + m_theme.padding, bounds.y + m_theme.padding,
                              std::max(bounds.width - m_theme.padding * 2.0f, 0.0f),
                              std::max(bounds.height - m_theme.padding * 2.0f, 0.0f)};

        const Font2d* font = m_font != nullptr ? m_font : GetDefaultFont2d();
        if (font == nullptr) {
            DrawText(text, vec2(inner.x, inner.y), m_theme.textSize, color);
            return;
        }

        TextLayoutOptions options;
        options.maxWidth = inner.width;
        options.align = align;
        const TextLayoutResult layout = LayoutText(*font, text, m_theme.textSize, options);
        const f32 y = inner.y + std::max((inner.height - layout.height) * 0.5f, 0.0f);

        for (const TextLine& line : layout.lines) {
            DrawText(*font, line.text, vec2(inner.x + line.offset.x, y + line.offset.y),
                     m_theme.textSize, color, MeshQuality::Normal);
        }
    }

    UiTheme m_theme{};
    const Font2d* m_font{nullptr};
    std::string m_activeId;
};

} // namespace sgl
