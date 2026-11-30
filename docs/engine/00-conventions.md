# Engine-Konventionen

Verbindlich für neue Module unter `src/engine`, `src/ecs`, `src/scene` und
`include/sgl/{engine,ecs,scene}`.

## Fehler

- **Erzeugen/Laden aus Dateien:** `std::expected<T, E>` und eine `Try…`-Variante.
  Beispiele: `Window::Create`, `ResourceManager::load…`, neue `Scene::TryLoad`.
- **Bestehende Exceptions** (`ImageIO::Load`, `Shader::FromFile`) bleiben als
  Kompatibilitäts-Wrapper erhalten; neue APIs nutzen `expected`.
- **Getter/Setter**, die nicht scheitern können: `T`/`T&`, nie `bool` als
  Fehlersignal.
- Fehler tragen `code`, `message` und, falls sinnvoll, `path`
  (`Error.hpp`, `ResourceErrorCode`).

## Ressourcen und Ownership

- GL-Ressourcen sind move-only, RAII, `isValid()`; kein `new`/`delete` im
  Benutzercode.
- Assets laufen über `ResourceHandle<T>` (intern `shared_ptr`), nicht über rohe
  `GLuint`.
- Entities sind trivial kopierbar: `struct Entity { u32 id; u32 gen; }`.

## Namensregeln (CI: `readability-identifier-naming`)

- Typen: `PascalCase`; freie Funktionen/statische Fabriken: `PascalCase`.
- Instanzmethoden: `camelCase`; Getter `getX()`/`isX()`/`setX()`.
- Felder: `m_camelCase`; Namespaces: `lower_case`.
- Header: `<sgl/...>`; neue Schichten unter `include/sgl/{engine,ecs,scene}`.

## Schichten

```
Layer 0  src/common, src/backend   Window, Input, Time, Log, Error
Layer 1  src/gl                    Image, Texture, Shader, Render2d/3d, Assets
Layer 2  src/{engine,ecs,scene}    ECS, Scene, Systems, FrameGraph
Layer 3  examples/game             Spielcode
```

`src/gl` darf nie von Layer 2 abhängen.

## API-Regeln

- Ein klarer High-Level-Pfad (`Scene` + `System`) und ein expliziter Low-Level-Pfad
  (`Batch2d`/`Batch3d` + `Render2d`/`Render3d`). Kein dritter Weg.
- Keine versteckten Globals in neuem Code; alles hängt an `Window`, `Scene` oder
  `Engine`.
- Builder nur bei mehr als drei Parametern oder Validierung; einfache
  Komponenten bleiben Aggregate (`Transform{.position = …}`).
- Keine Breaking Changes ohne `SGL_ENABLE_LEGACY_*`; freie Raylib-Funktionen
  bleiben als Wrapper.
