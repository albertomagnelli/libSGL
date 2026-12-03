# Font-Beispiele

Die Beispiele nutzen `sgl::Font`, `sgl::Font3d`, `sgl::Shader` und
`sgl::Window`. `Font3d` erzeugt extrudierte 3D-Glyphennetze aus
TrueType-/OpenType-Schriften; `Font` lädt Bitmap-, SDF- und MSDF-Schriften
aus `.sglfont`-Dateien mit eingebettetem Atlas.

## Bauen und starten

```bash
./build/examples/font/sgl_example_meshfont3d
./build/examples/font/sgl_example_meshfont3d --frame /tmp/font3d.png 1280 720
./build/examples/font/sgl_example_bitmapfont2d
./build/examples/font/sgl_example_sdffont2d
./build/examples/font/sgl_example_msdffont2d
./build/examples/font/sgl_example_meshfont3d_baked
./build/examples/font/sgl_example_bitmapfont2d --frame /tmp/bitmapfont.png
./build/examples/font/sgl_example_sdffont2d --frame /tmp/sdffont.png
./build/examples/font/sgl_example_msdffont2d --frame /tmp/msdffont.png
./build/examples/font/sgl_example_meshfont3d_baked --frame /tmp/meshfont.png
```

## Beispiele

| Datei | Target | Inhalt |
|---|---|---|
| `bitmap_2d_example.cpp` | `sgl_example_bitmapfont2d` | lädt `resources/DejaVuSans-15.sglfont` und zeichnet Lorem Ipsum |
| `sdf_2d_example.cpp` | `sgl_example_sdffont2d` | lädt `resources/DejaVuSans-32-sdf.sglfont` (skalierbar) |
| `msdf_2d_example.cpp` | `sgl_example_msdffont2d` | lädt `resources/DejaVuSans-32-msdf.sglfont` (skalierbar) |
| `mesh_3d_example.cpp` | `sgl_example_meshfont3d_baked` | lädt `resources/DejaVuSans-mesh.sglfont` und rendert Lorem Ipsum als 3D-Glyphen |
| `meshfont_3d_example.cpp` | `sgl_example_meshfont3d` | 3D-Text aus einer System-TTF |
| `meshfont_3d_single_example.cpp` | `sgl_example_meshfont3d_single` | einzelne extrudierte Glyphe |

Alle Atlas-Beispiele verstehen `--font <datei>` und `--frame <png>`.

## Schriften neu erzeugen

Die eingecheckten Dateien unter `resources/` stammen aus DejaVu Sans.

```bash
FONT=/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf

./build/tools/fontgen/sgl_fontgen "$FONT" \
    -o examples/font/resources/DejaVuSans-15.sglfont \
    --mode bitmap --size 15 --family "DejaVu Sans"

./build/tools/fontgen/sgl_fontgen "$FONT" \
    -o examples/font/resources/DejaVuSans-32-sdf.sglfont \
    --mode sdf --size 32 --spread 4 --family "DejaVu Sans"

./build/tools/fontgen/sgl_fontgen "$FONT" \
    -o examples/font/resources/DejaVuSans-32-msdf.sglfont \
    --mode msdf --size 32 --spread 4 --family "DejaVu Sans"

./build/tools/fontgen/sgl_fontgen "$FONT" \
    -o examples/font/resources/DejaVuSans-mesh.sglfont \
    --mode mesh --depth 0.1 --quality normal --charset ascii --family "DejaVu Sans"
```

Bitmap/SDF/MSDF enthalten ASCII + Latin-1 (191 Glyphen). Die Mesh-Datei ist
auf ASCII beschränkt (95 Glyphen) und damit deutlich kleiner. Die Beispiele
laden die Dateien über `Font::Load` bzw. `Font3d::FromFile`; der Pfad lässt
sich mit `--font <datei>` überschreiben.

## Performance bei Mesh-Text

`DrawText()` setzt das komplette Text-Mesh bei jedem Aufruf neu aus den
Glyphen-Meshes zusammen. Bei größeren Texten sind das schnell mehrere hundert
tausend Vertices pro Frame. Für statischen Text, der sich nur per
Model-Matrix bewegt, lohnt es sich, das Mesh einmalig zu bauen und
wiederverwenden:

```cpp
const Mesh text = BuildTextMesh(font, text, size, depth);
// im Render-Loop:
DrawMesh(text, modelMatrix, textMaterial);
```

Genau das macht `mesh_3d_example.cpp`: Das Mesh entsteht einmal nach dem Laden,
pro Frame ändert sich nur die Rotation. Im Debug-Build sank die Frame-Zeit
damit von ca. 190 ms auf ca. 16 ms (der verbleibende Anteil ist die
Render-Pipeline selbst).
