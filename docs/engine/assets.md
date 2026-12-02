# Assets, Manifeste und Szenen

## Verzeichnislayout

Empfohlen (nicht erzwungen):

```
assets/
  images/      PNG/JPG/QOI
  models/      glTF/GLB, FBX, OBJ (+ .mtl)
  shaders/     .vert/.frag/.glsl
  audio/       .wav, .qoa, .xm
  fonts/       .ttf, SDF-/Bitmap-Fonts
  scenes/      *.scene.json
  atlas/       *.atlas.json
```

`ResourceManager::load*()` akzeptiert relative Pfade; sie werden gegen das
Arbeitsverzeichnis bzw. den Manifest-Root aufgelöst.

## Manifest

```json
{
  "root": "assets",
  "images":  { "hero": "images/hero.png" },
  "models":  { "helmet": "models/DamagedHelmet.glb" },
  "shaders": { "pbr": "shaders/pbr.glsl" },
  "sounds":  { "click": "audio/click.wav" },
  "fonts":   { "ui": "fonts/ui.ttf" },
  "fonts3d": { "title": "fonts/DejaVuSans.ttf" }
}
```

- Kategorien: `images`/`textures`, `models`, `fonts`,
  `fonts3d`/`font3d`, `sounds`, `shaders`.
- IDs sind projektweit eindeutig; Duplikate liefern `ResourceErrorCode::DuplicateId`.
- Relative Pfade werden gegen `root` aufgelöst (Default: Verzeichnis des
  Manifests).

```cpp
ResourceManager resources;
auto manifest = resources.loadManifest("assets/manifest.json");
if (!manifest) { /* manifest.error().message */ }
```

## Szenen

`scene::Scene` schreibt/liest ein Kern-JSON mit `name` und `entities`. Für
vollständige Szenen `engine::SceneSerializer` verwenden; es serialisiert
zusätzlich Camera, Light, Sprite-/MeshRenderer, Text2d, Physik-, Audio-,
Partikel- und UI-Komponenten.

Asset-Referenzen werden als Pfade gespeichert. Beim Laden können Resolver die
GPU-Objekte erzeugen:

```cpp
engine::SceneLoadOptions options;
options.loadTexture = [&](std::string_view path) {
    auto image = resources.loadImage(std::string(path)).value();
    return std::make_shared<Texture2d>(Texture2d::FromImage(*image.resource));
};
options.loadMesh = [&](std::string_view path) { /* ... */ };

Scene scene;
engine::SceneSerializer::load(scene, "assets/scenes/level1.scene.json", options);
```

```cpp
scene::Scene scene("Level1");
const Entity entity = scene.createEntity("Player", "player");
entity.ensure<Transform>().position = vec3(0, 1, 0);
auto saved = scene.saveToJson("assets/scenes/level1.scene.json");
auto loaded = scene.loadFromJson("assets/scenes/level1.scene.json");
```

## Entity-Duplizierung

`Scene::duplicate` klont einen Entity-Teilbaum inklusive aller Komponenten und
`ChildOf`-Kinder. Texturen/Meshes/Materialien werden über `shared_ptr` geteilt.
Prefabs gibt es nicht mehr; Duplizierung und (später) flecs-`IsA` decken den
Anwendungsfall ab.

```cpp
const Entity copy = scene.duplicate(rootEntity);
```

## Atlanten

`engine::Atlas` liest Frame-Regionen aus einem JSON-Atlas (Objekt- oder
TexturePacker-Array-Format). `DrawNinePatch()` nutzt dieselben Frames.

```cpp
auto atlas = engine::Atlas::LoadFromFile("assets/atlas/ui.atlas.json");
Rectangle region = atlas->getRegion("panel");
```

## Hot-Reload

`ResourceManager::reloadChanged()` pollt Datei-Timestamps. Shader werden über
`Shader::reload()` neu aufgebaut (ein Pfad für Shader-Hot-Reload). Ein
Plattform-Watcher (`inotify`/`ReadDirectoryChangesW`/`FSEvents`) ist als
optionale Erweiterung vorgesehen, aber nicht Default.
