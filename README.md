# sgl – eine moderne C++23-Alternative zu GLFW 3.4

[![CI](https://github.com/albertomagnelli/libSGL/actions/workflows/ci.yml/badge.svg)](https://github.com/albertomagnelli/libSGL/actions/workflows/ci.yml)

`sgl` ist eine eigenständige, plattformübergreifende Bibliothek für Fenster,
OpenGL-Kontexte, Eingabe, Monitore und Joysticks. Die API ist modernes C++23
mit RAII, `std::expected`, `std::function`, `std::span` und `std::string_view`.
Es gibt **keine** GLFW-kompatible C-Schnittstelle und keine Laufzeitabhängigkeit
von GLFW.

## Game Engine in 10 Zeilen

```cpp
#include <sgl/engine.hpp>

int main() {
    auto app = sgl::App::Create({.window = {.width = 800, .height = 600, .title = "Game"},
                                 .useScene = true});
    if (!app) return 1;
    app.value()->onRender = [](sgl::Scene&, sgl::engine::FrameGraph& graph) {
        sgl::BeginBatch2d();
        sgl::DrawRectangle({300, 250, 200, 120}, sgl::WHITE);
        sgl::EndBatch2d();
        graph.submit2d(sgl::GetDefaultBatch2d());
    };
    app.value()->run();
}
```

Mehr zu Fenstern, Scene/flecs, Events, Physik und Assets:
[`docs/engine/quickstart.md`](docs/engine/quickstart.md).

## Single-Window- und ECS-Renderarchitektur

Die Zielarchitektur für Spiele und Beispiele ist: genau ein Fenster, genau ein
OpenGL-Kontext, ein globales Fenster-Handle und eine zentrale Input-Quelle.

```cpp
auto main = sgl::CreateMainWindow(1280, 720, "Game");
sgl::Window* window = *main;

sgl::Scene scene("Game");
sgl::engine::FrameGraph graph;

sgl::engine::RegisterInputSystem(scene.world, scene);
sgl::engine::RegisterRenderSystem(scene.world, scene, graph);
```

`sgl::engine::InputSystem` liest Rohinput aus dem Hauptfenster und schreibt den
ECS-Singleton `sgl::engine::InputState`. Gameplay-Systeme lesen nur diesen
Zustand und rufen nicht verstreut `IsKeyDown()` oder `GetMouseDelta()` auf.
ECS-Komponenten enthalten weiterhin keine VAOs, VBOs, FBOs oder rohen
GL-Handles.

Der `RenderSystem` nutzt intern ein `ExtractSystem`. Dieses übersetzt
`MeshRenderer`/`Transform` in `RenderInstanceRecord`, trennt statische und
dynamische Instanzen, verwaltet Instanz-Slots über eine Free-List und baut
Draw-Gruppen nach Mesh/Material. Statische Records werden nur bei `RenderDirty`
oder Strukturänderung neu aufgebaut; dynamische Records entstehen pro Frame.

Statische 2D-Formen können mit `sgl::StaticBatch2d` einmal gebaut und dann pro
Frame als `Batch2d` eingereicht werden; der `RenderSystem` besitzt dafür einen
eigenen Bau (`renderSystem.staticBatch2d()`). Große Flächen entstehen daraus aus
einem einzigen Bau: `addTilemap()` legt einen Kachelplan (Textur, Rastermaße,
Kacheln) an, `addRaster()` setzt CPU-Pixel als Rechtecke, wobei identische Farben
einer Zeile zusammengefasst werden. Beide bauen ihre Geometrie über dieselben
Mesh-Builder wie der 3D-Pfad (`sgl::BuildTilemapMesh()`, `sgl::BuildRasterMesh()`);
`addMesh()` nimmt zusätzlich ein beliebiges gebackenes `sgl::Mesh` auf, und
`sgl::DrawMesh2d()` zeichnet es direkt in einen `Batch2d`. Auch die statische
3D-Szene läuft
persistent: `renderSystem.staticBatch3d()` wird nur bei Änderung einer statischen
Instanz oder der Kamera neu gebaut (`renderSystem.staticBatchRebuilds()` zählt
die Rebuilds), dynamische Instanzen entstehen pro Frame neu. Statischer 3D-Text
wird als `sgl::engine::Text3d` gesetzt; der `RenderSystem` cacht das erzeugte
Mesh intern in `sgl::TextMeshCache3d` und zeichnet es als normales 3D-Mesh.
Einheitsprimitive ohne eigenes Mesh-Asset stehen als `sgl::engine::PrimitiveRenderer`
bereit; `sgl::GetPrimitiveMesh3d()` liefert dafür pro Typ und Segmentzahl ein
stabiles CPU-Mesh aus dem Primitive-Cache.

Für Diagnose zeigt `sgl::FormatRender3dStats(sgl::GetLastRender3dStats())`
Draw-Calls, Instanzen, Geometrie-Pool-Rebuilds, Cache-Hits, Pool-Revision,
Pool-Anhängungen und -Updates, Pool-Verdrängungen (`evict=`), allokierte Pool-Bytes (`poolBytes=`), Material-Uploads, Instanz-Uploads, Instanz-Slot-Uploads (`slotUpload=`), Batch-Layout-
und Frame-Layout-Rebuilds/-Cache-Hits als kompakte HUD-Zeile. Ein Rebind zaehlt, wenn ein GPU-Eintrag dank seiner
Asset-ID auf ein neues Objekt umziehen konnte, ohne Daten neu hochzuladen. Für Detailansichten
liefern `sgl::GetRender3dMeshCacheInfo()` und `sgl::GetRender3dMaterialCacheInfo()`
die einzelnen Cache-Einträge (Revision, `baseVertex`, Bounds, Asset-ID,
Material-ID, letzte Verwendung, Anzahl gültiger Maps) – ohne GL-Handles preiszugeben.
`sgl::GetRender3dDrawRanges()` zeigt zusätzlich, worauf die Draw-Gruppen des letzten
Frames abgebildet wurden: Index-Range, Vertex-Range und Instanzbereich pro Gruppe,
dazu der Draw-Modus (`DrawRangeInfo3d::drawMode`: `Triangles` oder `Lines`) und ob
die Gruppe in die Schattenpässe gezeichnet wird (`DrawRangeInfo3d::castsShadow`,
folgt dem Material).

Der Geometrie-Pool wächst inkrementell: neue Meshes werden in freien Pufferbereich
angehängt, geänderte Meshes nur in ihrer eigenen Range neu geladen, und die Range
eines lebenden Meshes (`baseVertex`, `firstIndex`) bleibt stabil. Zieht ein Mesh-
oder Materialobjekt um, findet der Asset-ID-Index den bestehenden Eintrag wieder,
sodass Range und GPU-Material ohne neuen Upload erhalten bleiben. Ein Mesh, das in
einem Frame fehlt, bleibt `Render3dSettings::meshGraceFrames` Frames lang erhalten
(Standard 120, `0` entfernt sofort) und wird erst danach freigegeben; die
Karenzzeit verhindert, dass kurze Szenenwechsel die Ranges ständig neu aufbauen.
`Render3dSettings::maxPoolMeshes` begrenzt zusätzlich die Anzahl der Ranges
(Standard `0` = unbegrenzt): Überschüssige Einträge weichen in der Reihenfolge
ihrer letzten Verwendung, Einträge des aktuellen Frames bleiben erhalten.
`Render3dSettings::maxPoolBytes` begrenzt die GPU-Bytes des Pools; das Wachstum
der Puffer bleibt bei der Grenze stehen, toter Raum wird durch einen kompakten
Neuaufbau zurückgewonnen (`poolBytes=` in der HUD-Zeile). Zusätzlich verdichtet
`Render3dSettings::poolCompactionFrames` den Pool zu einem gesetzten Zeitpunkt
(Standard 240 Frames, `0` = nur bei Fragmentierung oder Bytegrenze): Die Bilanz
wird pro Puffer in Bytes gewichtet – ein Vertex-Puffer mit deutlich toten Bytes
entscheidet allein, ein dichter Index-Puffer überdeckt ihn nicht und umgekehrt;
unter 16 KiB toten Bytes pro Puffer bleibt der Pool unangetastet. Verdichtet wird
kompakt in einem Neuaufbau, und die Pufferkapazität gibt den nicht mehr
gebrauchten Bereich zurück (`compact=`).
Ebenso begrenzt
`Render3dSettings::maxInstanceBytes` die GPU-Bytes der persistenten
Instanzpuffer (Matrizen und Kommandos zusammen); die Kapazität weicht der Grenze,
sobald die Frame-Daten sie nicht mehr braucht, und überschreitet sie nur
vorübergehend, wenn ein Frame mehr Instanzen verlangt (`instBytes=`).
Das Frame-Layout
(Sortierung, Draw-Gruppen, indirekte Kommandos, Instanzmatrizen) wird nur neu
gebaut, wenn Batches, Mesh-Daten oder Materialien sich ändern. Weil die
Instanzdaten zusätzlich in persistenten SSBOs liegen, entfällt bei einer
unveränderten Szene auch der Instanz-Upload. Ändert sich nur eine Instanzmatrix,
lädt der Renderer nur diese nach: `Batch3d::setInstanceTransform(index, matrix)`
setzt sie, der Vergleich mit dem CPU-Spiegel der persistenten Puffer lädt die
geänderten Matrizen in zusammenhängenden Läufen nach (`slotUpload=`). Ein Frame
ohne eingereichte Batches meldet eigene null-Werte, nicht die des vorherigen
Frames.

Die Draw-Reihenfolge kommt aus der Extraktion: `ExtractSystem` vergibt pro
Mesh-/Material-Kombination eine stabile Gruppennummer (`groupIndexFor()`), die
`Batch3d::addInstance(mesh, transform, material, meshId, materialId, group)` bis in
den Renderer trägt. `sgl::engine::kNoDrawGroup` und `sgl::kNoDrawGroup3d` sind
derselbe Sentinel für Instanzen ohne Hinweis. Der Renderer folgt den Hinweisen,
statt hint-belegte Instanzen nach Objektadresse zu sortieren; Instanzen ohne
Hinweis (direkt eingereichte Batches, 3D-Text) zeichnen danach. Eine neue Gruppe
verschiebt keine bestehende, und `sgl::GetRender3dDrawRanges()` ordnet jede
Engine-Gruppe ihrem GPU-Bereich zu (`DrawRangeInfo3d::group`). Jede Gruppe kennt
zudem ihren Inhalt: `sgl::RenderContentKind` (`Primitive`, `Shape`, `MeshAsset`,
`Text`, `Textured`, `Line`) steckt in `DrawGroup::kind` der Engine und in
`DrawRangeInfo3d::contentKind` des Renderers. `Textured` kennzeichnet eine
texturierte Kachelebene, `Line` eine Linienliste: der Renderer zeichnet solche
Gruppen mit `GL_LINES` statt `GL_TRIANGLES`. `Text3d` mit
`sgl::engine::StaticRender` läuft wie eine statische Mesh-Instanz über den
persistenten Batch, Texte ohne Marker über den dynamischen.

Der 2D-Renderer hält pro `Batch2d` eigene GPU-Puffer (VAO/VBO/EBO) und lädt nur
dann neu hoch, wenn sich der Inhalt des Batches ändert; ein identisch neu gebauter
Batch trifft den Cache. `sgl::FormatRender2dStats(sgl::GetLastRender2dStats())`
zeigt Draw-Calls, Uploads, Cache-Treffer und die Aufteilung der Kommandos und
Draw-Batches nach `Shape`, `Line`, `Textured` und `Text`
(`shapeCommands`, `lineCommands`, `texturedCommands`, `textCommands`,
`shapeBatches`, `lineBatches`, `texturedBatches`, `textBatches`).
Statische 2D-Formen sind zusätzlich
als 3D-Mesh verfügbar: `sgl::BuildRectangleMesh()`, `sgl::BuildCircleMesh()`,
`sgl::BuildEllipseMesh()`, `sgl::BuildPolygonMesh()` (mit Löchern) und
`sgl::BuildSplineMesh()` (Bézier oder Catmull-Rom als Streifen mit Dicke) liefern
ein normales `sgl::Mesh` in der Ebene `z = 0`, das über den Geometrie-Pool einmal
hochgeladen und über Instanzen vervielfältigt wird. `sgl::ShapeDescription`
beschreibt eine Form rein auf der CPU; `sgl::BuildShapeMesh3d()` baut sie, und
`sgl::ShapeMeshCache3d` hält identische Beschreibungen als identisches Mesh. Als
ECS-Komponente steht dafür `sgl::engine::ShapeRenderer` bereit
(`ShapeRenderer::rectangle(...)`, `circle(...)`, `ellipse(...)`, `polygon(...)`,
`spline(...)`, `line(...)`, `polyline(...)`, `splineStroke(...)`,
`tilemap(...)`, `raster(...)`): der
`ExtractSystem` holt das Mesh aus dem Form-Cache, die Komponente selbst enthält
weder Mesh noch GL-Handle. Ein Kachelplan ist eine Ebene aus einem Mesh:
`sgl::MakeShapeTiles(origin, tileSize, columns, rows, sources, textureSize)`
übersetzt ihn in `sgl::ShapeTile`-Einträge mit normalisierten UVs und optionalem
Tint, `sgl::BuildTilemapMesh()` baut daraus ein Mesh mit eigenen UVs pro Kachel,
und `ShapeRenderer::tilemap(tiles, material)` instanziiert es - die Albedo-Textur
kommt aus dem Material, die Ebene ist eine Pool-Range und wird über Instanzen
vervielfältigt. Ein Farb-Raster ist ebenfalls ein persistentes Mesh:
`sgl::BuildRasterMesh()` fasst gleiche Farben einer Zeile zusammen und legt sie
als Vertex-Farben ab, `ShapeRenderer::raster(...)` instanziiert es ohne Textur.
`sgl::StaticBatch2d::addTilemap()` und `addRaster()` nutzen dieselben Builder für
die 2D-Ebene.

Linien haben einen eigenen Stil: `sgl::LineStyle` (Breite, `LineCap`, `LineJoin`,
`miterLimit`, `dashed`, `dashLength`, `gapLength`, `antialias`) ist über
`sgl/Render2d.hpp`, `sgl/StaticBatch2d.hpp` und `sgl/ShapeMeshes.hpp` erreichbar
und als Überladung neben jeder `f32 thickness`-Variante von `DrawLine`,
`DrawPolyline`, `DrawBezierSpline`, `DrawCatmullRomSpline` und den
Outline-Zeichenfunktionen vorhanden. Breite ≤ 1 bleibt `GL_LINES` ohne Cap und
Join; ab Breite > 1 wird der Zug als Dreiecksstreifen expandiert, mit Miter-,
Bevel- oder Round-Join, Butt-, Square- oder Round-Cap und Strichmuster nach
Bogenlänge. Dicke 2D-Linien glättet der Fragment-Shader standardmäßig über die
interpolierte Querkoordinate (`LineStyle::antialias`, MSAA-unabhängig);
`antialias = false` liefert harte Kanten. Dünne Linien und statische
3D-Linienmeshes nutzen weiterhin MSAA. Dieselbe Tessellation
(`sgl::detail::TessellateStroke`) nutzen die
statischen Linien-Meshes `sgl::BuildLineMesh()`, `sgl::BuildPolylineMesh()` und
`sgl::BuildSplineStrokeMesh()`, die Linien zu persistentem 3D-Mesh machen. Im
3D-Pfad braucht eine dünne Linie kein schmales Maschenband: `sgl::BuildLineSegmentsMesh()`
und `sgl::BuildPolylineSegmentsMesh()` liefern eine Linienliste (ein Vertex pro
Punkt, zwei Indizes pro Segment), `sgl::BuildShapeMesh3d()` wählt sie automatisch,
sobald die Breite ≤ 1 ist, und `RenderContentKind::Line` sorgt dafür, dass der
Renderer sie mit `GL_LINES` zeichnet. Feinere Linien als eine Bildschirmzeile sind
auch im 3D-Pfad eine Stilfrage, keine Geometriefrage.

Beispiele:

- `examples/2d/2d_ecs.cpp` – 2D-Szene mit statischem `StaticBatch2d`-Hintergrund,
  HUD, `InputSystem`, `RenderSystem`, `FrameGraph` und Render-Metriken.
- `examples/3d/3d_ecs.cpp` – 3D-Szene mit statischem Boden, statischen Formen
  (Kreise, Spline-Band) und Level-Linien (Polylinie, gestrichelte Leitlinien,
  Spline-Linienzug), `Text3d`-3D-Text, Spieler, vielen Cube-Instanzen,
  Kamera-/Spieler-Systemen, HUD und Render-Metriken.
- `examples/game/shader_background_demo.cpp` – animierter Vollbild-Hintergrund
  aus einem frei definierbaren Fragment-Shader
  (`examples/game/resources/shaders/aurora.frag`) mit Hot-Reload, HUD und
  Pause.

Der aktuelle Umsetzungsstand und die offenen GPU-/Extract-Aufgaben stehen in
[`plaene/rendering-architecture-implementation-notes.md`](plaene/rendering-architecture-implementation-notes.md).

Der OpenGL-Loader in `include/sgl/GL.hpp` / `src/gl/GL.cpp` verwendet `sgl::GetProcAddress()` und
lädt einen OpenGL-4.6-Core-Kontext. In Debug-Builds wird automatisch ein Debug-Kontext angefordert
und der OpenGL-Debug-Callback installiert; Meldungen erscheinen über den sgl-Logger. In Release-
Builds ist beides standardmäßig aus. `gl::EnableDebugOutput()` kann es auch dort aktivieren.

## Namenskonventionen

- Klassenmember-Methoden: `camelCase`, z. B. `Window::getSize()`, `Material::setAlbedo()`
- Freie Funktionen: `PascalCase`, z. B. `sgl::Init()`, `sgl::GetTime()`
- Statische Klassenmethoden: `PascalCase`, z. B. `Window::Create()`, `ImageIO::Load()`
- Typen und Klassen: `PascalCase`, z. B. `Window`, `ImageFormat`
- Namespaces: `lower_case`, z. B. `sgl`, `sgl::gl`
- Membervariablen: `m_camelCase`
- Getter: `getX()` bzw. `isX()`/`hasX()`; Setter: `setX()`
- Reine Datentypen und Aggregates (`WindowHints`, `VideoMode`, `GammaRamp`,
  `GamepadState`, `Color`, `Rectangle`, `TextureOptions`, `FramebufferOptions`,
  `NoiseConfig`, `FontMetrics`, `Glyph`, `ModelNode`, `ModelSkin`,
  `AnimationSampler`, `AnimationChannel`, `AnimationFrame`, `Animation`,
  `GlyphMesh`) haben öffentliche Felder ohne Präfix. Klassen mit eigenem
  Zustand (z. B. `Image`, `Mesh`, `Model`) kapseln ihn hinter Getter/Settern.

Die Regeln sind in `.clang-tidy` hinterlegt (`readability-identifier-naming`)
und lassen sich damit prüfen. `.clang-format` beschreibt den Formatierstil.
Vendorte Fremdbibliotheken (`cgltf_*`, `ufbx_*`, `tinyobj*`, `mapbox*`,
`ma_*`, `qoa_*`, `jar_xm_*`) behalten ihre Originalnamen.

## Funktionsumfang

- Fensterverwaltung: Erstellen, Größe, Position, Titel, Sichtbarkeit,
  Dekoration, Vollbild, Icons, Opazität, Größenlimits, Seitenverhältnis
- Raylib-ähnliche freie Fensterfunktionen (`CreateWindow(width, height, title,
  samples = 4)`, `InitWindow`, `SetWindowTitle`, `SetWindowSize`, `SwapBuffers`,
  `ToggleFullscreen`, `WindowShouldClose`, `SetCloseKey`, `GetScreenWidth`,
  `GetMonitorCount`, …), die auf `g_actualWindow` bzw. dem aktuellen
  GL-Kontext arbeiten.
  `CreateWindow` aktiviert per Default 4x-MSAA (`samples = 0` schaltet es ab);
  die tatsächliche Sample-Zahl liefert `getAttrib(WindowAttrib::Samples)`.
  `CreateWindow`, `InitWindow` und `Window::Create` machen den Kontext sofort
  aktuell und laden die OpenGL-Funktionszeiger. Unter Windows hebt `Window.hpp`
  das `windows.h`-Makro `CreateWindow` auf; die Win32-API bleibt über
  `CreateWindowA/W` erreichbar.
- OpenGL-Kontexte: GLX/EGL (X11), EGL (Wayland), WGL (Win32), NSOpenGL (macOS),
  OSMesa (optional, Null-Plattform)
- Eingabe: Tastatur, Maus, Scrollen, Zeicheneingabe, IME, Rohmausbewegung
  (X11/Win32), Sticky Keys/Buttons, Cursor-Modi
- Globaler Eingabezustand wie in raylib: `sgl::g_inputStats` wird in
  `PollEvents()`/`WaitEvents()` aus dem fokussierten Fenster
  `sgl::g_actualWindow` aktualisiert. Abfragen über `IsKeyDown()`,
  `IsKeyPressed()`, `GetKeyPressed()`, `GetCharPressed()`,
  `IsMouseButtonPressed()`, `GetMouseDelta()`, `IsGamepadButtonDown()` usw.
- Monitore: Aufzählung, Video-Modi, Workarea, physische Größe, DPI-Skalierung,
  Gamma-Rampen, Hotplug-Benachrichtigung
- Zwischenablage und Drag & Drop
- Joysticks/Gamepads inkl. Hotplug, Achsen, Buttons, Hats, GUIDs und
  Gamepad-Mapping auf Basis der eingebetteten SDL_GameControllerDB
  (Linux evdev, Windows XInput, macOS IOKit HID)
- Bildverarbeitung: PNG/JPG/BMP/TGA laden und speichern, Spiegeln, Drehen,
  Skalieren, Formatkonvertierung (`sgl::Image`); Datei-I/O über `sgl::ImageIO`.
  In-Place-Generatoren: mehrstufige `GenImageGradient*`, `GenImageWhiteNoise`,
  `GenImagePerlinNoise`, `GenImageCellular`.
- 2D-Sprites: Textur, Atlas-Ausschnitt, Tint, Flip, Rotation und pixelgenaue
  Kollision (`sgl::Sprite`); Zeichnen gebatcht über `DrawSprite`/`DrawTexture`
  in `Render2d`; animierte Atlanten mit benannten Animationen, Tempo und
  Kollision pro Rahmen (`sgl::AnimatedSprite`)
- 2D-Rendering: gebatchte Rechtecke (auch mit runden Ecken), Kreise, Ellipsen,
  Dreiecke, Linien und (konkave) Polygone in Pixelkoordinaten. Sammlung und
  Rendering sind getrennt (`Batch2d`, `Render2d`, `BeginBatch2d`/`EndBatch2d`,
  `BeginRender2d`/`EndRender2d`); die Tiefe ergibt sich automatisch aus der
  Zeichenreihenfolge, gezeichnet wird mit `glMultiDrawElements`. Text zeichnet
  `DrawText` als Bitmap-/SDF-/MSDF-`Font` (Default ist ein 12-px-Bitmap-Font),
  auch gemischt mit Formen im selben Batch. Splines:
  `DrawBezierSpline` (kubisch, Kontrollpunkte ausserhalb der Kurve) und
  `DrawCatmullRomSpline` (alle Punkte liegen auf der Kurve), Linienstärke
  jeweils default 1.0. Texturen und Sprites kommen mit Quelle, Tint, Ursprung
  und Rotation über `DrawTexture(...)` bzw. `DrawSprite(...)` in denselben
  Batch. `BeginRender2d`/`Render2d::begin` akzeptieren optional eine homogene
  2D-Matrix (Default Einheitsmatrix); `Translation2d`, `Rotation2d` und
  `Scaling2d` bauen die Transformationen.
- 3D-Rendering: gebatcht über `Batch3d`/`Render3d` mit
  `BeginBatch3d`/`EndBatch3d` und `BeginRender3d`/`EndRender3d`. Forward
  (Default) und Deferred, Flat-/Phong-/PBR-Shading, eine
  Schatten-Richtungslichtquelle mit Simple- oder 4-Kaskaden-Shadowmapping
  (beide mit 2048er Maps), bis zu 16 zusätzliche Punkt-/Spot-/Richtungslichter,
  CPU-/GPU-Frustumculling über Compute + SSBOs, Bindless-Texturen mit
  Materialgruppen-Fallback sowie prozedurale Primitive (Plane, Cube, Box,
  Tetraeder, Sphere, Cone, Cylinder, Pyramid, Torus, Knot) in Color- und
  Material-Varianten. 3D-Text kommt über `DrawText(const Font3d&, ...)` dazu.
- Kollisionsformen: Deckungsmasken aus dem Alphakanal mit Rotation und
  pixelgenauen Überschneidungstests (`sgl::CollisionShape`)
- Physik-Basis: 2D-/3D-AABB, Kreis/Sphere/Capsule, Raycasts, Swept-AABB,
  Move-and-Slide und DebugDraw (`sgl::Physics2d`, `sgl::Physics3d`,
  `sgl::DebugDraw`, siehe [docs/physics.md](docs/physics.md))
- Scene/Engine: `sgl::scene::Scene` auf Basis von **flecs v4.2** (Entities,
  `ChildOf`-Hierarchie, Queries, Fixed-/Variable-/Render-Pipelines, Meta);
  `App` treibt die Pipelines, `AppState` bleibt der Lifecycle.
- Framebuffer: Farb-/Tiefe-/Stencil-Anhänge, MRT, MSAA und Blit/Resolve
  (`sgl::Framebuffer`)
- Audio: WAV/FLAC/MP3/OGG/QOA dekodieren, WAV/QOA schreiben, Effekte mit
  mehreren Stimmen, gestreamte Musik und eigene PCM-Ströme; XM-Module werden
  für `Music` nach PCM gerendert (`sgl::Wave`, `sgl::Sound`, `sgl::Music`,
  `sgl::AudioStream`). `AudioStream` wird per `UpdateAudioStream`/`push` selbst
  gefüllt; Callback-Streaming (Raylib `SetAudioStreamCallback`) gibt es nicht.
- Schriften: Bitmap-/SDF-/MSDF-Glyphenatlas, eingebettete DejaVu-Standardschrift,
  Bitmap-/SDF-/MSDF-Atlas direkt aus TrueType (`Font::LoadBitmap`,
  `Font::LoadBitmapFromMemory`, `Font::LoadSdf`, `Font::LoadSdfFromMemory`,
  `Font::LoadMsdf`, `Font::LoadMsdfFromMemory`, `Font::LoadDefaultSdf`,
  `Font::LoadDefaultMsdf`), `pixelSize` als EM-Größe wie bei `Font3d`,
  automatischer SDF/MSDF-Spread, opt-in Pixel-Snapping und Mipmaps für
  Bitmap-Atlanten, UTF-8, GPOS-/kern-Kerning und Textvermessung (`sgl::Font`).
  Das binäre `.sglfont`-Format bettet PNG bzw. Glyphennetze ein und wird von
  `Font::Load` automatisch erkannt (`Font::saveBinary`).
- Mesh-Schriften: extrudierte 3D-Glyphennetze aus TrueType/OpenType-Dateien
  (`sgl::Font3d`), optional als gebackene `.sglfont`-Datei
  (`Font3d::saveBinary`, `Font3d::FromFile`). Der Generator
  `sgl_fontgen` liegt unter `tools/fontgen`; Format und CLI stehen in
  [docs/font-format.md](docs/font-format.md).
- Shader: GLSL-Programme aus Dateien/Quelltext, Includes, Stufen, Uniform-Cache,
  ScopedBind und Fehlerdiagnose (`sgl::Shader`)
- Texturen: `sgl::Texture2d` und `sgl::CubeMap` über Direct State Access
- Farben: RGB/HSV/HSL/HWB/CMYK, Hex, Mischen, Helligkeit und Alpha-Operationen
  (`sgl::Color`)
- Geometrie: `sgl::Rectangle` mit Kollision, Schnittmengen und Rotation
- PBR-Materialien: Albedo, Metallic, Roughness, AO, Normal, Height und Emissive
  als `sgl::Image`-Maps, inkl. 1x1-Bildern für konstante Werte (`sgl::Material`)
- Modelle: glTF/GLB, FBX und OBJ laden mit Meshes, Materialien, Nodes und
  (bei glTF/FBX) Skins und Animationen ohne OpenGL-Bindung (`sgl::Model`,
  `sgl::ModelIO`, `sgl::ModelAnimationIO`). OBJ unterstuetzt MTL-Materialien,
  Texturmaps, Smoothing-Gruppen und Triangulierung; Animationen gibt es dort
  nicht.
- Noise: Perlin-/Simplex-Rauschtexturen per Compute-Shader, 1D/2D/3D
  (`sgl::Noise`)
- Zeit, Ereignisschleife, `postEmptyEvent`, Fehler-Callbacks
- Leveleditor: Java-25-/JavaFX-25-Anwendung mit FXML, CDI (Weld SE),
  andockbaren und schwebenden Panels, Projektverwaltung, Kachel-/Objekt-Layer,
  Entities mit Attributen, Undo/Redo, Kachelanimationen, Tiled-Import/Export
  (TMJ/TMX, Templates, Wang-Metadaten) und Playtest-Vorschau
  (`tools/leveleditor`, siehe [Editor-README](tools/leveleditor/README.md))
- Native Zugriffe für X11, Wayland, Win32, Cocoa, EGL und OSMesa
- Spiel-Basis: `App`/`AppState` mit Fixed-Timestep-Hauptschleife,
  `Camera2d`/`Camera2dController` (Follow, Shake) und
  `Camera3dController` (Orbit/FirstPerson), siehe `docs/app.md` und
  `docs/camera.md`
- Ressourcen: `ResourceManager`/`ResourceCache<T>` mit stabilen Handles,
  Manifest (JSON), asynchronem CPU-Laden und Hot Reload über Datei-Timestamps
  (`sgl::Resources`, siehe [docs/resources.md](docs/resources.md))
- UI/HUD: `TextLayout` mit Umbruch/Alignment und `Ui2d` mit Panel, Label,
  Button, Checkbox, Slider und ProgressBar, siehe [docs/ui.md](docs/ui.md)
- Tilemaps: TMJ/TMX-Runtime mit Tilesets, Tile-Animationen und Objekt-Layern,
  siehe [docs/tilemap.md](docs/tilemap.md)
- Rendering-Diagnose: zentraler `GLState`-Cache, `Render2dStats`/`Render3dStats`,
  GPU-Timer (`GpuTimer`) und Debug-Labels (`GpuDebugScope`), siehe
  [docs/glstate.md](docs/glstate.md) und
  [docs/render-stats.md](docs/render-stats.md)
- Post-Processing: `PostPipeline` mit Tonemapping, Bloom, Vignette und CRT,
  optional direkt in `Render3d` aktivierbar, siehe
  [docs/post-process.md](docs/post-process.md)
- Shader-Hintergrund: `ShaderBackground` zeichnet einen frei definierten
  Fragment-Shader als Vollbild-Hintergrund, direkt oder über
  `Render3dSettings::shaderBackground`/`FrameGraph`, inkl. Hot-Reload, siehe
  [docs/shader-background.md](docs/shader-background.md)
- Audio: Bus-Lautstärken, Musik-Crossfade, Voice-Pool und räumliche Mischung
  über `AudioMixer`, `MusicCrossfade`, `SoundPool` und `ComputeSpatialMix`,
  siehe [docs/audio-mixer.md](docs/audio-mixer.md)

## Abhängigkeiten

| Abhängigkeit | Verwendung | Status im Referenzsystem |
|---|---|---|
| GLM | `include/sgl/Types.hpp` | Systempaket |
| X11, XRandR, Xinerama, Xcursor, Xi, Xext | X11-Backend | Systempaket |
| GLX / libGL | X11-Kontexte | Systempaket |
| Wayland-Client, Wayland-EGL, Wayland-Cursor, xkbcommon | Wayland-Backend | Systempaket |
| EGL | Wayland- und X11-EGL-Kontexte | Systempaket |
| wayland-protocols + wayland-scanner | Protokollcode | Systempaket |
| OSMesa | optionales OSMesa-Backend | optional |
| Catch2 3.7.1 | Tests | unter `third_party/catch2` vendort |
| SDL_GameControllerDB | Gamepad-Mapping | unter `third_party/gamecontrollerdb` vendort (zlib) |
| stb_image, stb_image_write | Bildladen/-schreiben | unter `third_party/stb` vendort (Public Domain/MIT) |
| FreeType | einzige TrueType/OpenType-Engine, Hinting, Rasterung, Outlines | unter `third_party/freetype` vendort (FTL/GPLv2), direkt in `sgl` kompiliert |
| msdfgen 1.13.1 | MSDF-Glyphenatlas | unter `third_party/msdfgen` vendort (MIT), Core direkt in `sgl` kompiliert |
| ttf2mesh (nur GPOS-Kerning) | GPOS-/kern-Parser | nach `src/gl/GposKerning.c` extrahiert (MIT), Lizenz unter `third_party/font-kerning` |
| miniaudio 0.11 | Audio-Backend (WAV/FLAC/MP3) | unter `third_party/audio` vendort, direkt in `sgl` kompiliert |
| stb_vorbis 1.24 | Ogg-Vorbis für miniaudio | unter `third_party/audio` vendort (Public Domain), direkt in `sgl` kompiliert |
| qoa.h | QOA-Decoder/Encoder | unter `third_party/audio` vendort (MIT), direkt in `sgl` kompiliert |
| jar_xm.h | XM-Modul-Player | unter `third_party/audio` vendort (WTFPL v2), direkt in `sgl` kompiliert |
| cgltf 1.15 | glTF-/GLB-Loader | unter `third_party/model` vendort (MIT), direkt in `sgl` kompiliert |
| ufbx | FBX-Loader | unter `third_party/model` vendort (MIT), direkt in `sgl` kompiliert |
| tinyobjloader 2.0.0rc13 | OBJ-/MTL-Loader | unter `third_party/model` vendort (MIT), direkt in `sgl` kompiliert |
| mapbox/earcut.hpp | robuste Polygon-Triangulierung fuer OBJ | unter `third_party/model/mapbox` vendort (ISC) |
| DejaVu Sans (Teilmenge) | eingebettete Standardschrift | Daten in `src/gl/DefaultFont.cpp` |
| JavaFX 25 | UI des Leveleditors | Maven-Abhängigkeit (GPLv2+CE) |
| Weld SE 6 | CDI-Container des Leveleditors | Maven-Abhängigkeit (Apache 2) |
| Jackson 2 | JSON/TMJ im Leveleditor | Maven-Abhängigkeit (Apache 2) |
| JUnit 5 | Java-Tests | Maven-Abhängigkeit (EPL 2) |

## Bauen

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
./build/examples/gl_loader/sgl_example_gl_loader
```

Der Leveleditor wird separat mit Maven gebaut (siehe unten).

Optionen:

```cmake
-DSGL_BACKEND_X11=ON
-DSGL_BACKEND_WAYLAND=ON
-DSGL_BACKEND_WIN32=ON
-DSGL_BACKEND_COCOA=ON
-DSGL_BACKEND_OSMESA=ON
-DSGL_BUILD_TESTS=ON
-DSGL_BUILD_EXAMPLES=ON
-DSGL_BUILD_TOOLS=ON          # Command-Line-Tools (sgl_fontgen)
-DSGL_BUILD_SHARED=OFF        # sgl als Shared Library bauen
-DSGL_INSTALL=ON              # Install-/find_package-Regeln erzeugen
-DSGL_SANITIZE=""             # z. B. "address,undefined" (GCC/Clang)
-DSGL_HEADLESS_RENDER_TESTS=OFF  # Headless-Render-Smoke-Tests in CTest
```

Die Bibliotheksversion steht zentral in `project(sgl VERSION …)` und wird als
`sgl/Version.hpp` erzeugt (`SGL_VERSION_MAJOR`, `SGL_VERSION_MINOR`,
`SGL_VERSION_PATCH`, `SGL_VERSION_STRING`). `sgl::GetVersion()` und
`sgl::GetVersionString()` verwenden diese Werte.

## Installation und Einbindung

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
cmake --install build --prefix /usr/local   # oder ein eigenes Prefix
```

Danach lässt sich `sgl` in einem anderen Projekt über `find_package` verwenden:

```cmake
find_package(sgl 0.1 CONFIG REQUIRED)
target_link_libraries(mein_programm PRIVATE sgl::sgl)
```

Alternativ genügt `add_subdirectory(pfad/zu/sgl)` und
`target_link_libraries(mein_programm PRIVATE sgl::sgl)`.

## Fenster-Beispiele

Unter `examples/window/` liegen ausführbare Beispiele für Cursor, rahmenlose
Fenster, Icons, Vollbild-Umschaltung, Fensterattribute, Eingabe, Zwischenablage,
Drag & Drop, Monitore und Joysticks:

```bash
cmake -S . -B build -G Ninja -DSGL_BUILD_EXAMPLES=ON
cmake --build build
./build/examples/window/sgl_example_cursor
./build/examples/window/sgl_example_frameless
./build/examples/window/sgl_example_fullscreen
```

Die vollständige Liste und Tastenkürzel stehen in
[`examples/window/README.md`](examples/window/README.md).

Der eigenständige OpenGL-Loader-Demo aus dem Minimalbeispiel liegt unter
`examples/gl_loader/` und heißt `sgl_example_gl_loader`.

Unter `examples/font/` liegen Beispiele für Bitmap-, SDF-, MSDF- und
Mesh-Schriften aus `.sglfont`-Dateien sowie die älteren 3D-Mesh-Beispiele.
Alle lassen sich im Fenstermodus oder headless als PNG rendern:

```bash
./build/examples/font/sgl_example_bitmapfont2d
./build/examples/font/sgl_example_sdffont2d
./build/examples/font/sgl_example_msdffont2d
./build/examples/font/sgl_example_meshfont3d_baked
./build/examples/font/sgl_example_meshfont3d_baked --frame /tmp/meshfont.png
```

Details: [`examples/font/README.md`](examples/font/README.md).

Binäre Schriften lassen sich mit `sgl_fontgen` aus TTF/OTF erzeugen:

```bash
cmake --build build --target sgl_fontgen
./build/tools/fontgen/sgl_fontgen DejaVuSans.ttf \
    -o DejaVuSans.sglfont --mode msdf --size 32
./build/tools/fontgen/sgl_fontgen DejaVuSans.ttf \
    -o DejaVuMesh.sglfont --mode mesh --depth 0.1
```

Format und alle Optionen: [`docs/font-format.md`](docs/font-format.md).

Unter `examples/2d/` zeigt `sgl_example_2d_scratch` gebatchte Formen und Text im
selben Batch. `DrawText` ohne Font nutzt den Default-Bitmap-`Font` (12 px), der
beim ersten `Window::Create` aus den eingebetteten TTF-Daten geladen wird;
`DrawText(font, ...)` zeichnet explizit einen Bitmap-, SDF- oder MSDF-`Font`.

```bash
./build/examples/2d/sgl_example_2d_scratch
```

Unter `examples/3d/` zeigt `sgl_example_3d_scratch` eine prozedurale 3D-Szene
mit allen Primitiven, 16 Lichtern, Schatten, Forward/Deferred, Flat/Phong/PBR,
MSAA sowie CPU-/GPU-Culling. Steuerung: Maus orbiten/zoomen, `1`/`2`/`3`
Shading, `F`/`D` Renderpfad, `S` Schatten, `C` Culling, `B` Bindless,
`M` MSAA, `+`/`-` Exposure.

Für einen schnellen Schatten-Test gibt es `sgl_example_3d_shadow` mit
flachem Boden, einem Würfel und einfachem Shadowmapping; `--frame` rendert ein
einzelnes PNG.

`sgl_example_3d_primitives` stellt alle prozeduralen Primitive nebeneinander
oder einzeln dar (`all`, `cube`, `sphere`, ... als Argument) und eignet sich zum
Prüfen der Geometrie. `sgl_example_3d_point_lights` zeigt acht farbige
Punktlichter ohne Directional Light, inklusive Cube-Shadow-Maps pro Licht.

```bash
./build/examples/3d/sgl_example_3d_scratch
./build/examples/3d/sgl_example_3d_scratch --frame /tmp/scratch.png
./build/examples/3d/sgl_example_3d_shadow
./build/examples/3d/sgl_example_3d_shadow --frame /tmp/shadow.png
./build/examples/3d/sgl_example_3d_primitives all --frame /tmp/primitives.png
./build/examples/3d/sgl_example_3d_point_lights --frame /tmp/point_lights.png
./build/examples/sky/sgl_example_sky_dome --frame /tmp/sky_dome.png
./build/examples/sky/sgl_example_sky_box --frame /tmp/sky_box.png
```

Unter `examples/sky/` zeigen `sgl_example_sky_dome` und
`sgl_example_sky_box` den prozeduralen Himmel bzw. eine Cube-Map-Skybox hinter
einer 3D-Szene. Beide werden über `Render3dSettings::skyDome`/`skybox` in das
HDR-Ziel gezeichnet und mit Forward/Deferred kombiniert.

Mehrere Batches lassen sich in einem Frame kombinieren. Bei 3D teilen sie
sich Tiefe, Schatten und Lichter; bei 2D liegt jeder weitere Batch über dem
vorherigen:

```cpp
// 3D
BeginFrame3d(settings);
SubmitBatch3d(groundBatch);
SubmitBatch3d(cubeBatch);
EndFrame3d();

// 2D
BeginRender2d(&background); EndRender2d();
BeginRender2d(&overlay);    EndRender2d();
```

Unter `examples/model/` zeigt `sgl_example_model_viewer` zwei glTF-Modelle,
`zombie.fbx` und `FuturisticGirl.obj` mit ihren Materialien; alle rotieren um
die Y-Achse. `zombie.fbx` verwendet die Animation aus `walk.fbx`, das OBJ-Modell
hat keine Animation und wird nur gedreht:

```bash
./build/examples/model/sgl_example_model_viewer
./build/examples/model/sgl_example_model_viewer --frame /tmp/model.png --time 0.5
```

Details: [`examples/model/README.md`](examples/model/README.md).


## Leveleditor

Unter `tools/leveleditor` liegt der 2D-Leveleditor als **Java-25-Anwendung**
mit **JavaFX 25**, **FXML** und **CDI (Weld SE)**. Er ersetzt den früheren
C++-Editor; die C++-Bibliothek `sgl` bleibt unabhängig davon bestehen.

![Leveleditor](tools/leveleditor/docs/screenshot.png)

```bash
cd tools/leveleditor
mvn -q javafx:run
# Demo-Projekt:
mvn -q javafx:run -Djavafx.args="--demo"
# Headless-Screenshot:
mvn -q javafx:run -Djavafx.args="--demo --frame target/editor.png"
```

Funktionen: Projektverwaltung mit mehreren Levels, Kachel- und Objektebenen,
Tileset-Import, Stift/Rechteck/Linie/Füllen/Pipette, Entities mit typisierten
Attributen, Inspector, Undo/Redo, Autosave, Kachelanimationen, Playtest (`F5`),
Tiled-Import/-Export (`.tmj`/`.tmx`, CSV/Base64/zlib/gzip, Templates,
Wang-Metadaten) sowie **andockbare und schwebende Panels**. Tabs lassen sich
zwischen linkem, rechtem und unterem Dock verschieben oder per Doppelklick in
ein eigenes Fenster lösen; das Layout wird in `.sgl/layout.json` gespeichert.

Details, Tastenkürzel und Projektformat:
[`tools/leveleditor/README.md`](tools/leveleditor/README.md).

## Fehlerbehandlung

Es gibt zwei Stile, die bewusst getrennt sind:

- **Fenster-, Init- und Modell-API:** `std::expected` – z. B. `sgl::Init()`,
  `sgl::Window::Create()`, `sgl::ModelIO::Load()`. Fehler werden ohne Ausnahme
  zurückgegeben.
- **Bild-API:** `sgl::ImageIO::Load()`, `Save()`, `Encode()` und
  `LoadFromMemory()` werfen `sgl::ImageError`. Für Code ohne Ausnahmen stehen
  die Varianten `TryLoad()`, `TryLoadFromMemory()`, `TrySave()`, `TryEncode()`
  und `TrySaveToMemory()` zur Verfügung, die `std::expected` zurückgeben.

```cpp
auto result = sgl::ImageIO::TryLoad("assets/tex/dirt.png");
if (!result) {
    SLOGE("Bild: %s", result.error().what());
} else {
    sgl::Texture2d texture = sgl::Texture2d::FromImage(*result);
}
```

## Logging

`include/sgl/Log.hpp` stellt einen leichtgewichtigen Logger mit farbigen Ausgaben bereit:

```cpp
#include <sgl/Log.hpp>

// Brace-Syntax (std::format)
SLOGI("Fenster erstellt: {}x{}", 800, 600);

// Legacy-printf-Syntax bleibt vollstaendig kompatibel
SLOGI("Fenster erstellt: %dx%d", 800, 600);

SLOGD << "Renderer: " << "Mesa";
```

Format:

```text
[2026-11-27 14:05:23.123] [INFO ] [Window.cpp:42] Fenster erstellt: 800x600
```

Reihenfolge: Datum/Uhrzeit, Log-Level, Datei:Zeile, Nachricht. Die Farben
hängen vom Level ab. Mit der Umgebungsvariable `NO_COLOR` lassen sich die
ANSI-Farben abschalten. Das Standard-Maximallevel ist `INFO`; über
`sgl::Logger::SetMaxLogLevel()` und `sgl::Logger::SetOutputStream()` lässt sich
das Verhalten anpassen.

## Minimalbeispiel

```cpp
#include <sgl/sgl.hpp>

int main() {
    if (auto result = sgl::Init(); !result) {
        return 1;
    }

    sgl::WindowHints hints;
    hints.width = 1280;
    hints.height = 720;
    hints.title = "sgl";
    hints.contextVersionMajor = 4;
    hints.contextVersionMinor = 6;
    hints.contextProfile = sgl::ContextProfile::Core;
    hints.contextForwardCompat = true;

    auto windowResult = sgl::Window::Create(hints);
    if (!windowResult) {
        sgl::Terminate();
        return 1;
    }
    auto window = std::move(*windowResult);

    window->makeContextCurrent();
    window->setSwapInterval(1);
    window->setKeyCallback([](sgl::Key key, sgl::i32, sgl::KeyAction action, sgl::Modifiers) {
        if (key == sgl::Key::Escape && action == sgl::KeyAction::Press) {
            // ...
        }
    });

    while (!window->isCloseRequested()) {
        window->swapBuffers();
        sgl::PollEvents();
    }

    window.reset();
    sgl::Terminate();
}
```

## Achsen-Konvention

Joystick- und Gamepad-Y-Achsen verhalten sich auf allen Plattformen gleich:
**negativ = oben, positiv = unten**. Das entspricht der GLFW/SDL-Konvention.
X-Achsen sind positiv nach rechts. Trigger liegen im Bereich `-1 … +1`.
Die Reihenfolge der Rohachsen und Rohbuttons ist wie bei GLFW
plattformspezifisch; `GamepadState` ist plattformübergreifend normiert.

Gamepad-Namen, Achsen- und Button-Zuordnungen stammen aus der vendorten
SDL_GameControllerDB. Eigene Mappings können zur Laufzeit über
`sgl::UpdateGamepadMappings()` ergänzt werden. Die Suche versucht zuerst die
exakte GUID und fällt bei Firmware-/Versionsvarianten auf die GUID ohne
Versionsteil zurück, sofern der Treffer eindeutig ist.

Unter Linux erscheinen nur Geräte mit echten Joystick-/Gamepad-Tasten als
Joystick; Tastaturen, Mäuse und reine Achsgeräte werden ignoriert.
Joystick-IDs bleiben stabil, solange das Gerät verbunden ist. Der höchste
gültige Index ist `sgl::JoystickLast`.

Kalibrierung wird plattformspezifisch aus den Treiberdaten abgeleitet:
`EVIOCGABS` unter Linux, logische Min/Max plus Auto-Kalibrierung unter macOS
und die festen XInput-Bereiche unter Windows.

## Plattformhinweise

- **X11** ist die Referenzplattform und wird lokal vollständig gebaut und
  getestet.
- **Wayland** wird gebaut; Laufzeittests benötigen einen Compositor
  (z. B. Weston). Pointer-Lock, Rohmausbewegung und Fensterpositionierung sind
  durch Wayland nicht verfügbar und werden als `FeatureUnavailable` gemeldet.
- **Windows** und **macOS** werden in der CI gebaut und die Testsuite läuft
  dort ebenfalls; Laufzeittests mit echter GPU und Treibern stehen noch aus.
- **macOS** unterstützt maximal OpenGL 4.1. Ein 4.6-Kontext schlägt dort
  erwartungsgemäß mit `VersionUnavailable` fehl.
- `sgl::Texture2d` und `sgl::Framebuffer` nutzen Direct State Access und
  benötigen OpenGL 4.5; auf macOS 4.1 stehen sie daher nicht zur Verfügung.
  Der Java-Leveleditor ist davon unabhängig (JavaFX).
- **EGL** wird für Wayland und optional für X11 verwendet; X11 kann auch GLX,
  Win32 nutzt WGL, macOS NSOpenGL.
- **OSMesa** wird nur gebaut, wenn `libosmesa` per pkg-config gefunden wird.

## Tests

Die Catch2-Tests decken Fehlerbehandlung, Hints, Zeit, Null-Plattform,
Initialisierungsfehler, Bild-, Font-, Shader-/Textur-, Audio-, Modell- und
Geometrie-API ab; bei gesetztem `DISPLAY` kommen X11-Fenster und Monitore
hinzu. Die Java-Editor-Tests laufen separat über Maven (`mvn test`).

```bash
ctest --test-dir build --output-on-failure
```

Mit `-DSGL_HEADLESS_RENDER_TESTS=ON` werden zusätzlich drei Smoke-Tests
registriert: Font-2D, Font-3D und der Model-Viewer rendern headless als PNG.
Sie benötigen eine funktionierende EGL-/OSMesa- bzw. Xvfb-Umgebung.

Unter `.github/workflows/ci.yml` laufen Build, Tests, Sanitizer, clang-tidy
und die Headless-Renders auf Linux; Windows (WGL) und macOS (Cocoa) werden
ebenfalls gebaut und getestet. Der separate Workflow
`.github/workflows/java-editor.yml` baut und testet den Java-Editor und
erzeugt unter Xvfb einen Screenshot.

## Lizenzhinweise

Catch2 steht unter BSL-1.0, GLM unter MIT, SDL_GameControllerDB unter zlib.
Die Lizenztexte liegen unter `third_party/catch2/LICENSE.txt` bzw.
`third_party/gamecontrollerdb/LICENSE.txt`; GLM wird über das Systempaket
bezogen. Der Java-Editor nutzt JavaFX (GPLv2+CE), Weld SE (Apache 2),
Jackson (Apache 2) und JUnit 5 (EPL 2); die Abhängigkeiten werden über Maven
bezogen.
