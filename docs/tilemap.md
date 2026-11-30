# sgl · Tilemap

Runtime für Tiled-Karten. Unterstützt **TMJ** (JSON) und **TMX** (XML) mit
Tile-Layern, Tilesets, Animationen und Objekt-Layern.

## Laden

```cpp
auto loaded = sgl::Tilemap::LoadFromFile("levels/level1.tmj");
if (!loaded) {
    throw std::runtime_error(loaded.error().what());
}
sgl::Tilemap map = std::move(*loaded);
```

Alternativ aus Speicher:

```cpp
auto loaded = sgl::Tilemap::LoadFromMemory(text, "levels/level1.tmj");
```

Der übergebene Pfad dient als Basis für relative Tileset-Bilder.

## Zeichnen

```cpp
sgl::BeginBatch2d(&batch);
map.draw(timeSeconds, sgl::WHITE);
sgl::EndBatch2d();

sgl::BeginRender2d(&batch, camera.viewMatrix(viewportSize));
sgl::EndRender2d();
```

Das Tileset-Bild wird beim Laden als CPU-`Image` gelesen. Die GPU-Textur wird
beim ersten `draw()` im aktiven GL-Kontext erzeugt.

## Unterstützter Umfang

- Tile-Layer mit TMJ-`data`-Array
- TMX-Tile-Layer mit `encoding="csv"`
- Inline-Tilesets
- Externe Tilesets (`.tsj` / `.tsx`)
- `margin` / `spacing` / `columns`
- Tile-Animationen (`tiles[].animation` bzw. `<tile><animation>`)
- Sichtbarkeit, Opacity, `offsetx` / `offsety`
- Objekt-Layer mit Name, Typ/Klasse, Position, Größe und GID

Nicht unterstützt:

- unendliche Karten (`infinite`)
- Tiled-Image-Collection-Tilesets (mehrere Einzelbilder pro Tileset)
- Tile-Flip-Flags werden beim Zeichnen ignoriert (GID-Flags werden maskiert)

## API

```cpp
map.getWidth();
map.getHeight();
map.getTileWidth();
map.getTileHeight();
map.getLayers();
map.getObjects();
map.getTilesets();
```

`Tileset::sourceRect(localId, time)` berechnet den Ausschnitt inklusive
Animation. `TileAnimation::tileAt(time)` wählt den aktuellen Frame.

## Beispiel

`examples/game/ui_tilemap_demo.cpp`

- lädt `examples/game/resources/ui_tilemap.tmj`
- rendert die Karte mit Kamera-Zoom
- zeigt HUD/Widgets über `Ui2d`
- animiert Tiles
