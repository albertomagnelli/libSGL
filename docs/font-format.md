# SGL-Fontformat (`.sglfont`)

Ein gemeinsames Binärformat für Bitmap-, SDF-, MSDF- und Mesh-Schriften.
Die Datei enthält die Schriftmetriken, die Glyphentabelle, Kerning-Paare und
entweder ein eingebettetes PNG oder gebackene Glyphennetze.

Die Endung ist nur Konvention. `Font::Load` und `Font3d::FromFile` erkennen das
Format an der Magic. Das ältere Textformat (`.font` plus separates PNG) bleibt
unverändert lesbar.

## Tool

```bash
cmake --build build --target sgl_fontgen

./build/tools/fontgen/sgl_fontgen DejaVuSans.ttf \
    -o DejaVuSans.sglfont \
    --mode sdf --size 32 --spread 4

./build/tools/fontgen/sgl_fontgen DejaVuSans.ttf \
    -o DejaVuMesh.sglfont \
    --mode mesh --depth 0.1 --quality normal
```

Modi:

| Modus | Inhalt |
|---|---|
| `bitmap` | Graustufenatlas als PNG |
| `sdf` | Distanzfeld als Graustufen-PNG |
| `msdf` | RGB-Distanzfeld als PNG |
| `mesh` | extrudierte Glyphennetze |

Weitere Optionen:

- `--charset default|ascii|latin1|all|<datei>`
- `--codepoints 0x20-0x7E,0xA0-0xFF,U+20AC`
- `--family <name>`
- `--preview <png>` (nur Atlas-Modi)

## Laden

```cpp
// Bitmap/SDF/MSDF
const sgl::Font font = sgl::Font::Load("DejaVuSans.sglfont");

// Mesh
const sgl::Font3d meshFont = sgl::Font3d::FromFile("DejaVuMesh.sglfont");
```

`Font::Load` erkennt beide Formate automatisch. Eine Mesh-Datei mit `Font::Load`
zu laden ist ein Fehler und liefert eine klare Meldung.

## Aufbau

Alle Ganzzahlen und Fließkommazahlen sind Little-Endian. `f32` ist IEEE-754
binary32. Die Strukturen werden elementweise geschrieben; Padding oder
Compiler-ABI spielen keine Rolle.

### Header (80 Bytes)

| Offset | Typ | Feld |
|---:|---|---|
| 0 | `u8[8]` | Magic `53 47 4C 46 4F 4E 54 00` (`"SGLFONT\0"`) |
| 8 | `u32` | Version, aktuell `1` |
| 12 | `u32` | Header-Größe, aktuell `80` |
| 16 | `u32` | Kind: `0` Bitmap, `1` SDF, `2` MSDF, `3` Mesh |
| 20 | `u32` | Flags, aktuell `0` |
| 24 | `u32` | Glyphenanzahl |
| 28 | `u32` | Kerning-Paare |
| 32 | `u32` | Fallback-Codepoint, `0xFFFFFFFF` = keiner |
| 36 | `u32` | `unitsPerEm` der Quelle, `0` = unbekannt |
| 40 | `u32` | Länge des Family-Namens in Bytes |
| 44 | `u32` | Länge des Payloads in Bytes |
| 48 | `f32` | `emSize` |
| 52 | `f32` | `ascent` |
| 56 | `f32` | `descent` |
| 60 | `f32` | `lineHeight` |
| 64 | `f32` | `spread` (SDF/MSDF) |
| 68 | `u32[3]` | reserviert, `0` |

Danach folgt der Family-Name als UTF-8 (ohne Nullterminator).

### Glyph-Tabelle

Je Glyphe 32 Bytes:

| Typ | Feld |
|---|---|
| `u32` | Codepoint |
| `f32` | Atlas-X |
| `f32` | Atlas-Y |
| `f32` | Atlas-Breite |
| `f32` | Atlas-Höhe |
| `f32` | Bearing-X |
| `f32` | Bearing-Y |
| `f32` | Advance |

Bei Mesh-Schriften sind die Atlas- und Bearing-Felder `0`; der Advance bleibt
erhalten.

### Kerning-Tabelle

Je Paar 12 Bytes:

| Typ | Feld |
|---|---|
| `u32` | linker Codepoint |
| `u32` | rechter Codepoint |
| `f32` | Anpassung des Vorschubs |

### Payload

**Bitmap/SDF/MSDF:** ein PNG-Bild. Die erwartete Kanalzahl ergibt sich aus dem
Kind: Graustufen für Bitmap/SDF, RGB für MSDF. Der Loader erzwingt dieses
Format beim Dekodieren.

**Mesh:** für jede Glyphe in derselben Reihenfolge wie die Glyph-Tabelle:

| Typ | Feld |
|---|---|
| `u32` | Codepoint (muss zum Glypheneintrag passen) |
| `u32` | Vertexanzahl `V` |
| `u32` | Indexanzahl `I` |
| `f32` | gebackene Extrusionstiefe in EM |
| `f32[3V]` | Positionen |
| `f32[3V]` | Normalen |
| `u32[I]` | Dreiecksindizes, `I` ist ein Vielfaches von 3 |

Positionen und Normalen liegen in EM-Einheiten; die Grundlinie ist `y = 0`.
`glyphMesh3d(codepoint, depth, quality)` skaliert die Z-Koordinaten auf eine
andere Tiefe. Qualität und Grundtiefe werden beim Generieren festgelegt.

## Validierung

Der Loader prüft unter anderem:

- Magic, Version und Header-Größe
- Längenbedingungen für Family, Glyphen, Kerning und Payload
- endliche Metriken und Glyphenwerte
- Atlas-Rechtecke innerhalb des dekodierten Bildes
- Mesh-Indizes innerhalb der Vertexliste und `indexCount % 3 == 0`

Fehler werden als `FontError` bzw. `MeshFontError` gemeldet.
