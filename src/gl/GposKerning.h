#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Parses GPOS 'kern' feature lookups (PairPos format 1/2, extension lookups)
// and falls back to the legacy 'kern' table. Returns glyph-pair adjustments
// in font units.
typedef struct GposKerning GposKerning;

GposKerning* GposKerning_Create(const uint8_t* font, int size, int numGlyphs);
void GposKerning_Destroy(GposKerning* kerning);
int GposKerning_Lookup(const GposKerning* kerning, int leftGlyph, int rightGlyph);

#ifdef __cplusplus
}
#endif
