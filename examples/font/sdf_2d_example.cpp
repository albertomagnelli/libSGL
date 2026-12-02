// ─────────────────────────────────────────────────────────────────────────────
// sdf_2d_example – lädt eine gebackene SDF-Schrift (.sglfont) und schreibt
// Lorem-Ipsum-Text damit auf den Bildschirm.
//
// Die Schrift wurde vorab erzeugt mit:
//
//   sgl_fontgen DejaVuSans.ttf -o DejaVuSans-32-sdf.sglfont
//       --mode sdf --size 32 --spread 4 --family "DejaVu Sans"
//
//   ./sgl_example_sdffont2d
//   ./sgl_example_sdffont2d --font pfad/zur/schrift.sglfont
//   ./sgl_example_sdffont2d --frame bild.png
// ─────────────────────────────────────────────────────────────────────────────

#include "AtlasFontExample.hpp"

int main(int argc, char** argv) {
    return fontdemo::RunAtlasDemo(
        argc, argv, argv[0],
        fontdemo::ResourcePath("DejaVuSans-32-sdf.sglfont"), "SDF");
}
