# msdfgen (vendored)

Multi-channel signed distance field generator by Viktor Chlumsky.

- Upstream: https://github.com/Chlumsky/msdfgen
- Version: 1.13.1
- License: MIT (see `LICENSE.txt`)
- Vendored: only `msdfgen.h` and `core/`; no FreeType/`ext/`, no standalone tool.

The library is compiled into `libsgl` with `MSDFGEN_PUBLIC=` (see the
top-level `CMakeLists.txt`). Used by `src/gl/Font.cpp` to generate MSDF atlases
from stb_truetype outlines.
