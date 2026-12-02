// ─────────────────────────────────────────────────────────────────────────────
// msdf_2d_example – lädt eine gebackene MSDF-Schrift (.sglfont) und schreibt
// Lorem-Ipsum-Text damit auf den Bildschirm.
//
// Die Schrift wurde vorab erzeugt mit:
//
//   sgl_fontgen DejaVuSans.ttf -o DejaVuSans-32-msdf.sglfont
//       --mode msdf --size 32 --spread 4 --family "DejaVu Sans"
//
//   ./sgl_example_msdffont2d
//   ./sgl_example_msdffont2d --font pfad/zur/schrift.sglfont
//   ./sgl_example_msdffont2d --frame bild.png
// ─────────────────────────────────────────────────────────────────────────────

#include "AtlasFontExample.hpp"

int main(int argc, char** argv) {
    return fontdemo::RunAtlasDemo(
        argc, argv, argv[0],
        fontdemo::ResourcePath("DejaVuSans-32-msdf.sglfont"), "MSDF");
}
