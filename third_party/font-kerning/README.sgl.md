# GPOS/Kerning (extracted)

The GPOS/'kern' parser in `src/gl/GposKerning.c` is adapted from
[ttf2mesh](https://github.com/fsenok/ttf2mesh) 1.6 by Sergey Fetisov.

- License: MIT, see `LICENSE-ttf2mesh.txt`.
- Only the kerning-table reader was extracted; ttf2mesh's TTF parser,
  tessellator and mesh code are not part of libSGL anymore.
- FreeType is the only font engine; this file only reads the `GPOS` and
  `kern` tables from the raw TTF/OTF bytes.
