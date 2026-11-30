# sgl · Resources

Zentraler, cachender Zugriff auf Assets. `ResourceManager` und
`ResourceCache<T>` ersetzen verstreute `ImageIO::Load`, `ModelIO::Load`,
`Font2d::FromFile` usw. durch stabile Handles und einen gemeinsamen Cache.

## ResourceId / ResourceHandle

```cpp
const sgl::ResourceId id = sgl::ResourceId::FromPath("tex/player.png");
sgl::ResourceHandle<sgl::Image> image = manager.loadImage("tex/player.png").value();

if (image) {
    const sgl::Image& cpuImage = *image;
}
```

Gleicher Pfad → gleiche ResourceId → gleicher gecachter `shared_ptr`.
Explizite IDs sind über `ResourceId::FromString("player")` möglich.

## ResourceCache

```cpp
sgl::ResourceCache<sgl::Image> cache;
const auto loaded = cache.load(id, "player.png", loader);
const auto again  = cache.load(id, "player.png", loader); // Cache-Hit
```

Enthalten:

- `load`, `adopt`, `find`, `contains`, `remove`, `clear`, `size`
- `reload` für eine Ressource
- `reloadChanged` für alle Dateien mit geändertem Timestamp
- `hasChanged` / `pathOf`

Hot Reload ersetzt den Cache-Eintrag; bereits ausgegebene Handles behalten
ihre alte Ressource, bis sie freigegeben werden.

## ResourceManager

```cpp
sgl::ResourceManager manager("assets");
const auto textureHandle = manager.loadImage("tex/player.png");
const auto modelHandle   = manager.loadModel("models/hero.glb");
const auto fontHandle    = manager.loadFont2d("fonts/ui.ttf");
const auto soundHandle   = manager.loadSound("audio/coin.wav");
```

Verfügbare Kategorien:

- `images()`
- `models()`
- `fonts()` (Bitmap-/SDF-Font)
- `fonts2d()` / `fonts3d()` (MeshFonts)
- `sounds()`
- `shaders()`

Relative Pfade werden gegen den konfigurierten Root aufgelöst.
GPU-Ressourcen wie `Texture2d` werden weiterhin im Render-Thread aus dem
geladenen `Image` erzeugt.

## Manifest

```json
{
    "root": "assets",
    "images": {
        "player": "tex/player.png"
    },
    "models": {
        "hero": "models/hero.glb"
    },
    "fonts2d": {
        "ui": "fonts/ui.ttf"
    },
    "sounds": {
        "coin": "audio/coin.wav"
    }
}
```

```cpp
const auto manifest = manager.loadManifest("assets/assets.json");
if (manifest) {
    manager.setRoot(manifest->root);
    for (const sgl::ResourceEntry& entry : manifest->entries) {
        // entry.id, entry.kind, entry.path
    }
}
```

Unterstützte Kategorien: `images`/`textures`, `models`, `fonts`, `fonts2d`/
`font2d`, `fonts3d`/`font3d`, `sounds`, `shaders`.
Doppelte IDs werden als `DuplicateId` abgewiesen.

## Asynchrones Laden

```cpp
sgl::AsyncResource<sgl::Image> async =
    manager.loadImageAsync(sgl::ResourceId::FromString("big"), "tex/big.png");

// pro Frame:
if (async.poll()) {
    if (async.isReady()) {
        auto image = async.takeResult();
        if (image) {
            // GPU-Upload bewusst im Render-Thread:
            sgl::Texture2d texture = sgl::Texture2d::FromImage(*image);
            manager.images().adopt(async.getId(), async.getPath(), std::move(*image));
        }
    }
}
```

`AsyncResource<T>` lädt CPU-Daten in einem Hintergrund-Thread. OpenGL-Aufrufe
bleiben im Haupt-/Render-Thread.

## Beispiel

- `examples/game/resource_demo.cpp`
  - Manifest laden
  - Bild, Modell, Sound und Font über den Manager
  - asynchrones Bildladen + Texture-Upload
  - `R` ruft `reloadChanged()` auf
  - `Space` spielt den Coin-Sound
