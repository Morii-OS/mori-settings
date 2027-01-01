#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Mori OS
# SPDX-License-Identifier: BSD-3-Clause
"""The Settings sidebar is one set of glyphs: one grid, one weight, one ink.

`src/images/sidebar/dark/` holds the pictures the sidebar's rows are drawn from. They came
from several icon sets and from four releases of hand editing, and by 1.4.2 they were 39
files that were not one set:

  - five different canvases: 13 files on a 16-unit grid, 18 on a 24-unit grid, 3 on a
    28-unit grid, one on a 20.7-unit rectangle the editor had cropped, and 4 that declared
    no viewBox at all - so the same 16 px tile was filled to a different depth by every
    third row;
  - four stroke weights: 1.65, 1.5, 2 and 0.7 units, none of them chosen, all of them
    drawn at whatever weight the file arrived with;
  - editor leftovers: `sodipodi:` and `rdf:` blocks, `style` attributes, `stroke-width`
    with no stroke anywhere near it.

This script makes them one set from the drawings that are already there, on the grid the
sidebar draws them onto:

  one canvas   16 units square, `width`, `height` and a matching `viewBox`, because
               `RowIcon` draws every glyph into a 16 x 16 tile;
  one weight   a real stroke is 1.5 units on that grid;
  one ink      white. `RowIcon` tints the sidebar white, so a file that names any other
               colour is saying something nobody will draw;
  no leftovers no editor metadata, no stroke-width without a stroke, no style block.

`--write` rewrites the tree; `--check` is what CI runs and fails on any of the rules above;
`--sheet` renders the set to a PNG so a person can look at it.

Runs with no build tree and no display.
"""

from __future__ import annotations

import argparse
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
GLYPHS = ROOT / "src" / "images" / "sidebar" / "dark"

GRID = 16.0
WEIGHT = 1.5
INK = "#FFFFFF"

SVG_NS = "http://www.w3.org/2000/svg"

DROP_ELEMENTS = {"title", "desc", "metadata", "namedview", "license", "comment"}
DROP_ATTRIBUTES = {
    "id", "class", "style", "version", "enable-background", "docname", "space", "baseProfile",
    "overflow", "xml:space", "inkscape:label",
    # What an editor or a download left behind: `color` is the colour a symbol was copied at,
    # `p-id` is an icon site's own bookkeeping. Neither draws anything.
    "color", "p-id",
}

# The order attributes are written in: where a shape is and how big, then where it is put,
# then what it is drawn with. Anything else follows in its own name's order.
GEOMETRY_ATTRIBUTES = ("id", "x", "y", "width", "height", "rx", "ry", "cx", "cy", "r", "x1", "y1",
                       "x2", "y2", "fx", "fy", "offset", "d", "points", "viewBox", "transform",
                       "mask", "clip-path", "maskUnits", "clipPathUnits", "fill-rule", "clip-rule")
PAINT_ATTRIBUTES = ("fill", "stroke", "stroke-width", "stroke-linecap", "stroke-linejoin", "stop-color",
                    "stop-opacity", "fill-opacity", "stroke-opacity", "opacity")


def local(tag: str) -> str:
    return tag.split("}")[-1]


def number(value: str | None) -> float:
    """A length in a file: `16`, `16px`, `16.933` - the unit is the grid's, not ours."""
    if not value:
        return 0.0
    text = value.strip()
    end = 0
    while end < len(text) and (text[end].isdigit() or text[end] in ".-+eE"):
        end += 1
    return float(text[:end]) if end else 0.0


def attribute(element: ET.Element, key: str) -> str | None:
    for k, v in element.attrib.items():
        if k.split("}")[-1] == key:
            return v
    return None


def set_attribute(element: ET.Element, key: str, value: str) -> None:
    drop_attribute(element, key)
    element.set(key, value)


def drop_attribute(element: ET.Element, key: str) -> None:
    for k in list(element.attrib):
        if k.split("}")[-1] == key:
            del element.attrib[k]


def transform_scale(element: ET.Element) -> float:
    """What a `transform` multiplies the drawing by. Only `scale` changes a stroke."""
    factor = 1.0
    for part in (attribute(element, "transform") or "").split(")"):
        name, _, args = part.partition("(")
        if name.strip() == "scale":
            numbers = [float(v) for v in args.replace(",", " ").split()]
            if numbers:
                factor *= numbers[0]
    return factor


def own_wrapper(root: ET.Element) -> float | None:
    """The scale group this script wrote itself, when a file is already its own output.

    Without this, regenerating a tree it had written would read the drawing back at the
    canvas it declares and wrap it in nothing at all, drawing the glyph bigger every time
    the script ran.
    """
    children = [c for c in root if local(c.tag) not in DROP_ELEMENTS and local(c.tag) != "defs"]
    if len(children) != 1 or local(children[0].tag) != "g":
        return None
    if any(attribute(children[0], key) for key in ("fill", "stroke", "opacity", "mask", "clip-path")):
        return None
    transform = (attribute(children[0], "transform") or "").strip()
    if not transform.startswith("scale("):
        return None
    numbers = [float(v) for v in transform[len("scale("):].rstrip(")").replace(",", " ").split()]
    if len(numbers) != 1 or numbers[0] <= 0 or abs(numbers[0] - 1.0) < 1e-9:
        return None
    return numbers[0]


def source_canvas(root: ET.Element) -> tuple[float, float, float]:
    """The canvas a file is drawn on, and the scale that puts its drawing on the 16-unit grid."""
    wrapped = own_wrapper(root)
    if wrapped:
        return number(attribute(root, "width")), number(attribute(root, "height")), wrapped
    view = attribute(root, "viewBox")
    if view:
        parts = [float(p) for p in view.replace(",", " ").split()]
        draw_width, draw_height = parts[2], parts[3]
    else:
        draw_width = number(attribute(root, "width")) or GRID
        draw_height = number(attribute(root, "height")) or GRID
    # The scale is rounded before anything is derived from it: it goes into the file as a
    # `scale()` string, and a stroke-width worked out from a double the file cannot spell
    # would come back a digit different next time the script ran.
    scale = round(GRID / draw_height, 6)
    return draw_width * scale, draw_height * scale, scale


def normalize(text: str, ink: str) -> str:
    """The file's own drawing, on the grid, in one ink."""
    root = ET.fromstring(text)
    _, _, scale = source_canvas(root)
    wrapped = own_wrapper(root)

    # Anything the drawing reaches back for has to survive; the rest of the defs is the
    # editor's, and a mask's colours are luminance rather than ink.
    referenced = set()

    def collect(element: ET.Element) -> None:
        for key, value in element.attrib.items():
            if "url(#" in value:
                referenced.add(value.split("url(#")[1].split(")")[0])
        for child in list(element):
            if local(child.tag) in DROP_ELEMENTS:
                element.remove(child)
                continue
            collect(child)

    collect(root)
    kept: list[ET.Element] = []
    for child in list(root):
        if local(child.tag) == "defs":
            kept += [c for c in child if local(c.tag) != "style" and attribute(c, "id") in referenced]
            root.remove(child)

    def paint(element: ET.Element, stroke: str | None, width: str | None, inside_mask: bool) -> None:
        tag = local(element.tag)
        for key in DROP_ATTRIBUTES:
            drop_attribute(element, key)
        for key in list(element.attrib):
            if ":" in key.split("}")[-1]:
                del element.attrib[key]
        masked = inside_mask or tag in ("mask", "clipPath")
        own_stroke = attribute(element, "stroke")
        inherited_stroke = own_stroke if own_stroke else stroke
        inherited_width = attribute(element, "stroke-width") or width
        if not masked:
            for key in ("fill", "stroke", "stop-color", "flood-color", "lighting-color"):
                value = attribute(element, key)
                if value is None or value.strip().lower() == "none":
                    continue
                set_attribute(element, key, ink)
            # A glyph that took its colour from a style block it no longer carries would be
            # drawn in the renderer's default, which is black on a dark sidebar. Only a shape
            # that nothing strokes - here or above it - is filled by default: an outline that
            # inherits its stroke from a group is a drawing, and filling it turns it into a
            # blob.
            stroked = bool(inherited_stroke) and inherited_stroke.strip().lower() != "none"
            if tag in ("path", "rect", "circle", "ellipse", "polygon", "polyline", "line"):
                if not stroked and attribute(element, "fill") is None and attribute(element, "stroke") is None:
                    set_attribute(element, "fill", ink)
        # The weight is the grid's, not the file's: what inherits it gets it written on it,
        # and a stroke-width with no stroke anywhere goes with the editor that left it.
        if inherited_width is not None:
            drop_attribute(element, "stroke-width")
            if inherited_stroke and inherited_stroke.strip().lower() != "none":
                element.set("stroke-width", f"{float(WEIGHT / scale):g}")
        for key in ("stroke-linecap", "stroke-linejoin"):
            if inherited_stroke and inherited_stroke.strip().lower() != "none" and attribute(element, key) is None:
                element.set(key, "round")
        for child in list(element):
            paint(child, inherited_stroke, inherited_width, masked)

    for key in DROP_ATTRIBUTES:
        drop_attribute(root, key)
    for key in list(root.attrib):
        if key != "xmlns" and key.split("}")[-1] not in ("width", "height", "viewBox"):
            del root.attrib[key]
    for child in list(root):
        if local(child.tag) in DROP_ELEMENTS or local(child.tag) == "defs":
            root.remove(child)

    body = list(root)
    if wrapped and len(body) == 1 and local(body[0].tag) == "g":
        # The file is this script's own output: the drawing is inside its scale group, and
        # it goes back out through the same door.
        body = list(body[0])
    for child in list(root):
        root.remove(child)
    for child in body:
        paint(child, None, None, False)

    out = ET.Element("svg")
    out.set("width", f"{GRID:g}")
    out.set("height", f"{GRID:g}")
    out.set("viewBox", f"0 0 {GRID:g} {GRID:g}")
    out.set("xmlns", SVG_NS)
    for child in kept:
        ET.SubElement(out, "defs").append(child)
    # The drawing only needs a group of its own when it is drawn at a scale.
    holder = out
    if abs(scale - 1.0) >= 1e-9:
        holder = ET.SubElement(out, "g")
        holder.set("transform", f"scale({scale:.6f})")
    for child in body:
        holder.append(child)
    return serialize(out)


def attribute_order(key: str) -> tuple[int, str]:
    if key in GEOMETRY_ATTRIBUTES:
        return (0, GEOMETRY_ATTRIBUTES.index(key))
    if key in PAINT_ATTRIBUTES:
        return (1, PAINT_ATTRIBUTES.index(key))
    return (2, key)


def serialize(element: ET.Element, depth: int = 0) -> str:
    """Deterministic two-space XML: a regenerated file must differ only where it changed."""
    tag = local(element.tag)
    attrs = "".join(f' {key}="{value}"' for key, value in sorted(element.attrib.items(),
                                                                 key=lambda item: attribute_order(local(item[0]))))
    children = list(element)
    if not children:
        return f'{"  " * depth}<{tag}{attrs}/>\n'
    inner = "".join(serialize(child, depth + 1) for child in children)
    return f'{"  " * depth}<{tag}{attrs}>\n{inner}{"  " * depth}</{tag}>\n'


# ---------------------------------------------------------------- the check

def canvas(text: str) -> tuple[float, float, float, float]:
    root = ET.fromstring(text)
    width = number(attribute(root, "width"))
    height = number(attribute(root, "height"))
    view = attribute(root, "viewBox")
    if not view:
        return width, height, 0, 0
    parts = [float(p) for p in view.replace(",", " ").split()]
    return width, height, parts[2], parts[3]


def colours(text: str) -> set[str]:
    root = ET.fromstring(text)
    found: set[str] = set()

    def walk(node: ET.Element, masked: bool) -> None:
        for child in node:
            masked = masked or local(child.tag) in ("mask", "clipPath")
            if not masked:
                for key in ("fill", "stroke", "stop-color"):
                    value = attribute(child, key)
                    if value and value.strip().lower() not in ("none", "currentColor"):
                        found.add(value.strip().upper())
            walk(child, masked)

    walk(root, False)
    return found


def strokes(text: str) -> list[float]:
    """Every stroke weight that is really painted, in grid units; -1 is a weight with no stroke."""
    root = ET.fromstring(text)
    _, _, _, view_height = canvas(text)
    to_grid = view_height / GRID if view_height else 1.0
    out: list[float] = []

    def walk(node: ET.Element, stroke: str | None, weight: float | None, factor: float) -> None:
        for child in node:
            if local(child.tag) in ("defs", "mask", "clipPath"):
                continue  # a mask's weight is luminance, the same exemption as its colour
            own = attribute(child, "stroke")
            if own is not None and own.strip().lower() == "none":
                stroke, weight = None, None
            elif own:
                stroke = own
            given = attribute(child, "stroke-width")
            if given is not None:
                weight = float(given)
                if not stroke:
                    out.append(-1.0)
            factor *= transform_scale(child)
            if stroke and weight:
                out.append(weight * factor * to_grid)
            walk(child, stroke, weight, factor)

    walk(root, None, None, 1.0)
    return out


def leftovers(text: str) -> list[str]:
    """What the editor left that is not part of the drawing."""
    root = ET.fromstring(text)
    found = []

    def walk(node: ET.Element) -> None:
        for child in node:
            tag = local(child.tag)
            if tag in DROP_ELEMENTS or tag == "style":
                found.append(tag)
                continue
            for key in child.attrib:
                name = key.split("}")[-1]
                if name in DROP_ATTRIBUTES - {"id"} or ":" in key and not key.startswith("xmlns"):
                    found.append(name)
            walk(child)

    walk(root)
    return sorted(set(found))


def check() -> list[str]:
    problems = []
    files = sorted(GLYPHS.glob("*.svg"))
    if not files:
        return [f"{GLYPHS}: no glyphs at all"]
    for path in files:
        text = path.read_text()
        where = f"sidebar/{path.name[:-4]}"
        extra = {c for c in colours(text) if c != INK}
        if extra:
            problems.append(f"{where}: not monochrome, it paints {sorted(extra)}")
        weight = strokes(text)
        dead = [w for w in weight if w < 0]
        if dead:
            problems.append(f"{where}: {len(dead)} stroke-width with no stroke")
        off = sorted({round(w, 3) for w in weight if w >= 0 and abs(w - WEIGHT) > 0.01})
        if off:
            problems.append(f"{where}: strokes of {off} on a grid drawn at {WEIGHT:g} - a heavier "
                            f"or lighter glyph is a different set")
        width, height, view_width, view_height = canvas(text)
        if not width or not height:
            problems.append(f"{where}: declares no canvas")
        elif (view_width, view_height) != (width, height):
            problems.append(f"{where}: viewBox says {view_width}x{view_height}, the canvas says "
                            f"{width}x{height}")
        elif (width, height) != (GRID, GRID):
            problems.append(f"{where}: {width:g}x{height:g} on a tile that is {GRID:g} square - the "
                            f"same row would be filled to a different depth")
        left = leftovers(text)
        if left:
            problems.append(f"{where}: {left}")
        if normalize(text, INK) != text:
            problems.append(f"{where}: is not what scripts/sidebar-icons.py writes - run --write")
    return problems


def sheet(path: Path) -> None:
    """Render every glyph, so the set can be looked at as one thing."""
    import tempfile

    rows = []
    with tempfile.TemporaryDirectory() as tmp:
        tile = Path(tmp) / "tile.svg"
        for source in sorted(GLYPHS.glob("*.svg")):
            tile.write_text(source.read_text())
            png = Path(tmp) / f"{source.name}.png"
            subprocess.run(["rsvg-convert", "-w", "48", "-h", "48", "-b", "#2B2F36", str(tile),
                            "-o", str(png)], check=True)
            rows.append((source.name[:-4], png))
        from PIL import Image, ImageDraw

        columns = 8
        cell = 64
        label_h = 12
        rows_count = (len(rows) + columns - 1) // columns
        image = Image.new("RGB", (columns * cell, rows_count * (cell + label_h)), (43, 47, 54))
        draw = ImageDraw.Draw(image)
        for index, (name, png) in enumerate(rows):
            glyph = Image.open(png).convert("RGBA")
            x = (index % columns) * cell
            y = (index // columns) * (cell + label_h)
            image.paste(glyph, (x + (cell - glyph.width) // 2, y + (cell - glyph.height) // 2), glyph)
            draw.text((x + 2, y + cell - 2), name[:22], fill=(200, 200, 200))
        image.save(path)
        print(f"{len(rows)} glyphs -> {path}")


def regenerate(write: bool) -> list[str]:
    """Rewrite every glyph from its own drawing. Returns what moved.

    Every file is read before anything is written, so a run never feeds the script its own
    output.
    """
    wanted: list[tuple[Path, str]] = []
    for path in sorted(GLYPHS.glob("*.svg")):
        text = path.read_text()
        out = normalize(text, INK)
        if out != text:
            wanted.append((path, out))
    if write:
        for path, out in wanted:
            path.write_text(out)
    return [str(path.relative_to(GLYPHS)) for path, _ in wanted]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--write", action="store_true", help="rewrite the tree")
    parser.add_argument("--check", action="store_true", help="fail if the tree has drifted")
    parser.add_argument("--sheet", type=Path, help="render the set to a PNG")
    args = parser.parse_args()

    if args.sheet:
        sheet(args.sheet)
        return 0
    if args.check:
        problems = check()
        for problem in problems:
            print(f"not one set: {problem}")
        if problems:
            print(f"\n{len(problems)} problems; run scripts/sidebar-icons.py --write")
            return 1
        print("the sidebar's glyphs are one set: one canvas, one weight, one ink")
        return 0

    changed = regenerate(args.write)
    if not args.write:
        print(f"{len(changed)} files would change; pass --write")
        for name in changed[:20]:
            print(f"  {name}")
        return 0
    for name in changed:
        print(f"wrote {name}")
    print(f"{len(changed)} files rewritten")
    return 0


if __name__ == "__main__":
    sys.exit(main())
