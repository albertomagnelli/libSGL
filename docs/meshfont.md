# MeshFont – 3D-Glyphennetze

`Font3d` erzeugt extrudierte Glyphennetze aus TrueType-/OpenType-Schriften.
Die Konturen kommen von FreeType, die Kappen werden mit earcut trianguliert
und die Seitenwände extrudiert.

## Koordinaten

- EM-Einheiten: `1.0` ist die Geviertbreite.
- Grundlinie bei `y = 0`, `y` zeigt nach oben.
- `depth` ist die Gesamttiefe; `z` läuft von `-depth/2` bis `+depth/2`.

## Beispiel

```cpp
const sgl::Font3d font =
    sgl::Font3d::FromFile("DejaVuSans.ttf");

const sgl::GlyphMesh3d mesh =
    font.glyphMesh3d('A', 0.2f, sgl::MeshQuality::High);
```

`GlyphMesh3d` enthält:

- `positions` (EM-Einheiten)
- `normals` je Eckpunkt
- `indices` (Dreiecke, gegen den Uhrzeigersinn)

## Metriken

```cpp
const f32 ascent  = font.getAscent();   // EM
const f32 descent = font.getDescent();  // EM
const f32 width   = font.measure("Hallo", 20.0f);
const f32 kern    = font.kerning('A', 'V'); // EM
```

Kerning kommt aus `GPOS` (Feature `kern`) bzw. der klassischen `kern`-Tabelle.

## Gebackene Mesh-Schriften

`Font3d` kann die Netze in eine `.sglfont`-Datei schreiben. Zur Laufzeit wird
dann weder die TTF-Datei noch FreeType benötigt:

```bash
./build/tools/fontgen/sgl_fontgen DejaVuSans.ttf \
    -o DejaVuMesh.sglfont --mode mesh --depth 0.1 --quality normal
```

```cpp
const sgl::Font3d font = sgl::Font3d::FromFile("DejaVuMesh.sglfont");
```

Die Tiefe und Qualität werden beim Generieren festgeschrieben. Ein späterer
Aufruf mit einer anderen Tiefe skaliert nur die Z-Ausdehnung; `quality` wird
ignoriert. Formatdetails: [font-format.md](font-format.md).

## Cache

`cachedGlyphMesh3d(codepoint, depth, quality)` liefert eine stabile Referenz
auf das gecachte Netz. `clearGlyphCache()` leert den Cache,
`setGlyphCacheLimit()` begrenzt ihn.

## Text-Mesh und Performance

`DrawText(font, text, transform, size, depth, ...)` baut das komplette
Text-Mesh bei jedem Aufruf neu aus den Glyphen-Meshes. Für statischen Text ist
es günstiger, das Mesh einmal zu erzeugen und pro Frame nur mit einer anderen
Model-Matrix zu zeichnen:

```cpp
const sgl::Mesh text =
    sgl::BuildTextMesh(font, "Hallo Welt", size, depth);
// Render-Loop:
sgl::DrawMesh(text, modelMatrix, material);
```

Das Mesh muss lediglich bis zum Ende des Frames am Leben bleiben. Bei einem
größeren Text (ca. 380k Vertices) sank die Frame-Zeit im Debug-Build damit von
rund 190 ms auf 16 ms.

## Hinweise

- Reine CFF-/OTF-Schriften werden von FreeType unterstützt.
- `MeshQuality` steuert die Anzahl der Segmente pro Kurve.
- Für 2D-Text werden Bitmap-/SDF-/MSDF-`Font`-Atlanten verwendet, nicht
  `Font3d`.
