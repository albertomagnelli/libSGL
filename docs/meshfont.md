# sgl · MeshFont

Mesh-Schriften als Dreiecksnetze – keine Texturen, kein Atlas. Die Glyphen
kommen aus `ttf2mesh` (TrueType-Umrisse, 'glyf') und sind in EM-Einheiten
angegeben. Die Basisklasse `MeshFontBase` bündelt Metriken, Laden und die
Netz-Tessellierung; `Font2d`/`Font3d` sind dünne Ableitungen.

- `Font2d` – flache Glyphennetze (Dreiecke in der Ebene)
- `Font3d` – extrudierte Glyphennetze mit Normalen (für 3D-Schrift)

## Laden

```cpp
#include <sgl/MeshFont.hpp>

const sgl::Font2d font = sgl::Font2d::FromFile("DejaVuSans.ttf");
const sgl::Font3d font3d = sgl::Font3d::FromFile("DejaVuSans.ttf");
```

Suchpfad für Systemschriften (`FindSystemFont()`): Umgebungsvariable
`SGL_FONT` → übliche Systempfade → verbreitete Ersatzschriften.
`LIBRAY_FONT` wird nur noch als veralteter Alias gelesen.

## Metriken

Alle Metriken sind in EM-Einheiten (1.0 = Geviertbreite). Für Pixel gilt:

```cpp
f32 width   = font.measure("Hallo", 24.0f);
f32 advance = font.advance(U'A');      // EM
f32 kerning = font.kerning(U'V', U'A'); // EM
u32 lines   = sgl::Font2d::LineCount("zeile 1\nzeile 2");
```

## Netze

```cpp
const sgl::GlyphMesh    flat = font.glyphMesh(U'A');
const sgl::GlyphMesh3d solid = font3d.glyphMesh3d(U'A', 0.2f);
```

`GlyphMesh`/`GlyphMesh3d` liefern Positionen und Indizes (Dreiecke). Der Index
bereich basiert auf `positions`.

## Caching

Renderpfade (2D-Text, 3D-Text) sind ein Hot Path: dieselbe Glyphe würde sonst
in jedem Frame neu tesselliert. `cachedGlyphMesh()` / `cachedGlyphMesh3d()`
liefern daher eine stabile Referenz auf ein gecachtes Netz – auch für fehlende
Glyphen (leeres Netz). Der Cache ist begrenzt und wird bei Überschreitung
geleert; `clearGlyphCache()`/`setGlyphCacheLimit()` steuern das explizit.

```cpp
const sgl::GlyphMesh& mesh = font.cachedGlyphMesh(U'A', sgl::MeshQuality::High);
```

Nicht-Render-Pfade (Build-Skripte, einmalige Konvertierung) können weiterhin
`glyphMesh()` nutzen und bekommen ein frisches Netz (ohne Cache).

## Fehler

Ladefehler werfen `MeshFontError` mit kontextbezogener Meldung (Datei,
Ursache). Für den Spielbetrieb sind die Convenience-Funktionen `FromFile()`
bequem; wenn nötig, mit `try {} catch {}` umgeben.
