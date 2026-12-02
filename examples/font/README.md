# Font-Beispiele

Die Beispiele nutzen `sgl::Font3d`, `sgl::Shader` und `sgl::Window`.
`Font3d` erzeugt extrudierte 3D-Glyphennetze aus TrueType-/OpenType-Schriften;
die Konturen kommen von FreeType, die Triangulation von earcut.

## Bauen und starten

```bash
./build/examples/font/sgl_example_meshfont3d
./build/examples/font/sgl_example_meshfont3d --frame /tmp/font3d.png 1280 720
```

## Beispiele

| Datei | Target | Inhalt |
|---|---|---|
| `meshfont_3d_example.cpp` | `sgl_example_meshfont3d` | 3D-Text in einer Szene |
| `meshfont_3d_single_example.cpp` | `sgl_example_meshfont3d_single` | einzelne extrudierte Glyphe |
