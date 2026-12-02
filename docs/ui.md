# sgl · TextLayout / Ui2d

## TextLayout

`TextLayout` bricht Text anhand der Schriftmetriken um und berechnet die
Positionen der einzelnen Zeilen. Es arbeitet CPU-seitig mit `Font`.

```cpp
sgl::TextLayoutOptions options;
options.maxWidth = 320.0f;
options.align = sgl::TextAlign::Center;
options.lineSpacing = 1.1f;

const sgl::TextLayoutResult layout =
    sgl::LayoutText(font, "Ein laengerer Text ...", 18.0f, options);

for (const sgl::TextLine& line : layout.lines) {
    sgl::DrawText(font, line.text,
                  position + line.offset, 18.0f, sgl::WHITE);
}
```

Enthalten:

- Umbruch an Leerzeichen
- harter Umbruch bei überlangen Wörtern
- explizite `\n`-Zeilen
- `TextAlign::Left`, `Center`, `Right`
- `maxWidth`, `lineSpacing`
- `TextLayoutResult` mit Zeilen, Breite, Höhe und Zeilenhöhe

## Ui2d

`Ui2d` ist eine kleine Immediate-Mode-Schicht für HUDs und Debug-Menüs. Die
Widgets zeichnen direkt in den aktuell aktiven `Batch2d`.

```cpp
sgl::BeginBatch2d(&batch);

sgl::Ui2d ui;
// Optional: ui.setFont(&customFont); sonst wird der Default-Bitmap-Font (12 px) genutzt.

ui.panel({20, 20, 320, 240});
ui.label({36, 32, 288, 40}, "HUD-Titel");

bool animate = true;
ui.checkbox("anim", {36, 76, 288, 30}, "Animation", animate);

float zoom = 2.0f;
ui.slider("zoom", {36, 114, 288, 30}, zoom, 1.0f, 5.0f);

if (ui.button("center", {36, 154, 288, 38}, "Zentrieren")) {
    // Aktion
}
ui.progressBar({36, 204, 288, 12}, 0.65f);

sgl::EndBatch2d();
```

Widgets:

- `panel`
- `label` mit TextLayout / Alignment
- `button`
- `checkbox`
- `slider`
- `progressBar`

`UiTheme` steuert Farben, Rundung, Padding, Textgröße und Randstärke.

## Beispiel

`examples/game/ui_tilemap_demo.cpp`

- Tilemap im Hintergrund
- HUD mit Panel, Label, Checkbox, Slider, Button und ProgressBar
- Kamera mit A/D/W/S bewegen
