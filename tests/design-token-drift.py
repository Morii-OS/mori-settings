#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Mori OS
# SPDX-License-Identifier: BSD-3-Clause
"""Mori Settings rounds its surfaces from the shared scale, checked on every build.

The toolkit's `ui::Theme` owns the corner-radius scale, and its repository checks the
scale itself; the compositor's copy of this check watches the surfaces the shell paints
with its own painter. This one watches Settings, where a surface is not painted but
*assembled* - a Card, a ListRow, a Picture, a Page - so the interesting lines are the ones
that set a corner on a view, and the ones that name a radius at all.

Paint calls are deliberately left alone here. Settings draws a battery chart, a world map
and a row of key caps with a painter, and a 1 px hairline, a dot and a pill the width of a
bar are not surfaces a person compares with the rest of the desktop. A number among those
is geometry; a number on `setCornerRadius` is a design decision made twice.

It checks:

  1. no surface corner in src/ is written as a number - `setCornerRadius(11)` or
     `kPanelRadius = 16` - but comes from `ui::Theme` or `settings::metrics`;
  2. the surfaces listed in SCALE_MAP really do read the token they are meant to, so a
     card cannot quietly stop agreeing with the shell's cards;
  3. when the toolkit's sources are next door, as they are in Mori's component build,
     the scale named here is the scale the toolkit defines.

Exceptions carry their reason and are checked to still be needed, so the list shrinks as
the code is tidied instead of describing a drift that is no longer there.

Runs with no display, no Qt and no build tree.
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "src"
# Mori's component build checks the toolkit out beside this repository.
TOOLKIT_THEME = ROOT.parent / "mori-toolkit" / "src" / "ui" / "theme.h"

# The scale, as the toolkit defines it; check 3 proves it against the header when the
# header can be read.
SCALE = {
    "smallRadius": 8,
    "mediumRadius": 10,
    "bigRadius": 12,
    "hugeRadius": 14,
    "windowRadius": 14,
    "panelRadius": 16,
}

# Every surface in Settings that has a corner, and the token it takes.
SCALE_MAP = [
    ("src/widgets/card.cpp", r"theme\.bigRadius",
     "a card here is a card in the Control Center: one step, one meaning"),
    ("src/widgets/listrow.cpp", r"theme\.bigRadius",
     "a row takes its card's corner so the first and last are round with it"),
    ("src/widgets/imageselectionitem.cpp", r"Theme::current\(\)\.bigRadius",
     "a picture choice is a small card"),
    ("src/widgets/standardbutton.cpp", r"theme\.mediumRadius",
     "a pushable control, as every button on the desktop"),
    ("src/window/page.cpp", r"Theme::current\(\)\.windowRadius",
     "a page is the bottom of the settings window, so it is the window's corner"),
    ("src/window/settingswindow.cpp", r"theme\.windowRadius",
     "the window's own corners"),
    ("src/window/sidebar.cpp", r"theme\.mediumRadius",
     "a selected row in the sidebar is a control's plate"),
    ("src/pages/wallpaper/wallpapergrid.cpp", r"theme\.bigRadius",
     "the wallpaper thumbnails are cards"),
    ("src/pages/keyboard/layoutpage.cpp", r"Theme::current\(\)\.bigRadius",
     "a list of choices is a card"),
    ("src/pages/language/pickerdialog.cpp", r"Theme::current\(\)\.bigRadius",
     "the picker's list is a card inside a dialog"),
    ("src/pages/datetime/timezonedialog.cpp", r"theme\.windowRadius",
     "a dialog is a window, and its results list is cut to match"),
    ("src/pages/shortcuts/shortcuteditdialog.cpp", r"theme\.bigRadius",
     "the pressed key sequence sits on a card"),
    ("src/pages/menubar/menubarpage.cpp", r"Theme::current\(\)\.smallRadius",
     "the preview of a bar item is what the shell actually draws, which is smallRadius"),
]

# Radii that are not a surface's corner. `kMaxCornerRadius` is the top of the slider a
# person drags in Settings ▸ Menu; `kUnsetCornerRadius` is "no choice yet".
NON_CORNER = re.compile(r"(?i)(shadow|blur|occlusion|arrow|tip|base|magnet|magnification|spread|max|min|sigma|raster|handle|key|slot|unset|dash|ripple|reach|clock)")

# A surface corner this repository still owns as a number: (path, name, value) -> why.
# Checked to still exist, so the list only ever gets shorter.
ALLOWED: dict[tuple[str, str, float], str] = {
    # The key caps in the shortcut editor are 22 px tall and drawn as a row of physical
    # caps; their rounding is the cap's own geometry, smaller than any step of the scale.
    ("src/pages/shortcuts/shortcutkeys.cpp", "kCapRadius", 6):
        "a drawn key cap's own geometry, not a surface corner",
}

# Setting a corner on a view: the line where a surface's radius is decided.
SURFACE_SETTER = re.compile(
    r"\bset(?:Bottom)?CornerRadius\(\s*(?!0\b|0\.0|-0\b)(-?[0-9]+(?:\.[0-9]+)?)")
SURFACE_CLIP = re.compile(r"\bsetChildClipRadius\(\s*(?!0\b|0\.0)(-?[0-9]+(?:\.[0-9]+)?)")
ASSIGN = re.compile(r"\b([A-Za-z_][A-Za-z_0-9]*[Rr]adius)\s*=\s*(?!0\b|0\.0)(-?[0-9]+(?:\.[0-9]+)?)")


def read(path: Path) -> list[str]:
    return path.read_text(encoding="utf-8", errors="replace").splitlines()


def check_map(errors: list[str]) -> None:
    for rel, pattern, why in SCALE_MAP:
        path = ROOT / rel
        if not path.exists():
            errors.append(f"{rel}: the file the scale map names is not there ({why})")
            continue
        if not re.search(pattern, path.read_text(encoding="utf-8", errors="replace")):
            errors.append(f"{rel}: no longer reads the token the scale map promises "
                          f"(/«{pattern}»/) - {why}")


def check_toolkit(errors: list[str]) -> None:
    if not TOOLKIT_THEME.exists():
        print("note: the toolkit's sources are not next to this repository; the scale is "
              "checked against the table in this script only")
        return
    found: dict[str, float] = {}
    for line in read(TOOLKIT_THEME):
        match = re.match(r"\s*double\s+([A-Za-z_][A-Za-z_0-9]*)\s*=\s*([0-9]+(?:\.[0-9]+)?)\s*;", line)
        if match and match.group(1) in SCALE:
            found[match.group(1)] = float(match.group(2))
    for name, want in SCALE.items():
        got = found.get(name)
        if got is None:
            errors.append(f"{TOOLKIT_THEME.name}: token {name} is gone; Settings still expects it")
        elif got != want:
            errors.append(f"{TOOLKIT_THEME.name}: {name} is {got:g}, which is not what this "
                          f"repository was measured against ({want:g})")


def check_literals(errors: list[str]) -> None:
    matched: set[tuple[str, str, float]] = set()
    for path in sorted(SRC.rglob("*")):
        if path.suffix not in {".cpp", ".h"}:
            continue
        rel = str(path.relative_to(ROOT))
        for number, line in enumerate(read(path), 1):
            if line.strip().startswith(("//", "*", "/*")):
                continue
            for pattern in (SURFACE_SETTER, SURFACE_CLIP):
                for match in pattern.finditer(line):
                    errors.append(f"{rel}:{number}: a surface's corner is written as a number "
                                  f"({match.group(1)}); take it from ui::Theme")
            for match in ASSIGN.finditer(line):
                name, value = match.group(1), float(match.group(2))
                if value < 0 or NON_CORNER.search(name):
                    continue
                key = (rel, name, value)
                if key in ALLOWED:
                    matched.add(key)
                    continue
                errors.append(f"{rel}:{number}: {name} = {value:g} is a radius written as a number; "
                              f"take it from ui::Theme, or record the exception and say why")
    for key in sorted(set(ALLOWED) - matched):
        errors.append(f"{key[0]}: the recorded exception {key[1]} = {key[2]:g} matches nothing any "
                      f"more ({ALLOWED[key]})")


def main() -> int:
    errors: list[str] = []
    check_map(errors)
    check_toolkit(errors)
    check_literals(errors)

    print("Settings' surfaces, and the token each takes:")
    for rel, _, _ in SCALE_MAP:
        print(f"  {rel}")
    if errors:
        print()
        for error in errors:
            print(f"FAIL {error}")
        return 1
    print("ok: every surface corner comes from the shared scale")
    return 0


if __name__ == "__main__":
    sys.exit(main())
