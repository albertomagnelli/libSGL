#!/usr/bin/env python3
"""Regeneriert src/common/GamepadMappingsGenerated.cpp aus der vendorten
SDL_GameControllerDB-Textdatei.

Aufruf:
    python3 tools/update_gamepad_db.py
    python3 tools/update_gamepad_db.py --check

--check schreibt nichts und liefert Exit-Code 1, wenn die eingecheckte
C++-Datei nicht zum Textfile passt.
"""

from __future__ import annotations

import argparse
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
SOURCE = ROOT / "third_party" / "gamecontrollerdb" / "gamecontrollerdb.txt"
TARGET = ROOT / "src" / "common" / "GamepadMappingsGenerated.cpp"

HEADER = """#include "GamepadMapping.hpp"

namespace sgl::detail {

// Generated from third_party/gamecontrollerdb/gamecontrollerdb.txt
// Source: https://github.com/mdqinc/SDL_GameControllerDB (zlib license)
const char* const kGameControllerDbLines[] = {
"""

FOOTER = """    nullptr,
};

} // namespace sgl::detail
"""


def escape_cpp(line: str) -> str:
    return line.replace("\\", "\\\\").replace('"', '\\"')


def render(lines: list[str]) -> str:
    result = [HEADER]
    for line in lines:
        result.append(f'    "{escape_cpp(line)}",\n')
    result.append(FOOTER)
    return "".join(result)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--check",
        action="store_true",
        help="nur prüfen, ob die generierte Datei aktuell ist",
    )
    args = parser.parse_args()

    if not SOURCE.is_file():
        print(f"Quelldatei fehlt: {SOURCE}", file=sys.stderr)
        return 1

    lines = SOURCE.read_text(encoding="utf-8").splitlines()
    generated = render(lines)

    if args.check:
        current = TARGET.read_text(encoding="utf-8") if TARGET.is_file() else ""
        if current != generated:
            print(
                f"{TARGET} ist nicht aktuell. "
                f"Bitte 'python3 tools/update_gamepad_db.py' ausführen.",
                file=sys.stderr,
            )
            return 1
        print(f"{TARGET} ist aktuell.")
        return 0

    TARGET.write_text(generated, encoding="utf-8")
    print(f"{TARGET} wurde regeneriert.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
