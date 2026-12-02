# FreeType (vendored)

FreeType 2.13.x, the single font engine used by libSGL.

- Upstream: https://github.com/freetype/freetype
- License: FreeType License (FTL) or GPLv2; see `LICENSE.TXT`.
- Vendored subset: `include/`, `src/`, `builds/`, `CMakeLists.txt`, `modules.cfg`.
  Documentation, tests and subprojects are omitted.

Compiled directly into `sgl` (see `cmake/sgl_sources.cmake`) with only the
TrueType/CFF/SFNT/Smooth/Raster/Autofit modules. External dependencies (zlib,
bzip2, png, harfbuzz, brotli, hvf) and the SDF/SVG drivers are disabled in the
vendored `ftoption.h`/`ftmodule.h`.

Used by `src/gl/FreeTypeFace.*`, `src/gl/Font.cpp`, `src/gl/MeshFont.cpp` and
`third_party/msdfgen/ext/import-font.cpp`.
