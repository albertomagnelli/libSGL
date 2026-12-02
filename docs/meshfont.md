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

## Cache

`cachedGlyphMesh3d(codepoint, depth, quality)` liefert eine stabile Referenz
auf das gecachte Netz. `clearGlyphCache()` leert den Cache,
`setGlyphCacheLimit()` begrenzt ihn.

## Hinweise

- Reine CFF-/OTF-Schriften werden von FreeType unterstützt.
- `MeshQuality` steuert die Anzahl der Segmente pro Kurve.
- Für 2D-Text werden Bitmap-/SDF-/MSDF-`Font`-Atlanten verwendet, nicht
  `Font3d`.
