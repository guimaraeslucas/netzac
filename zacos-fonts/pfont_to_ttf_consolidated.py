#!/usr/bin/env python3
"""
Convert ZacOS 9 .pfont files (100, 125, 150 and 175) to TrueType.

- The "TOP" of each glyph is already relative to that file's baseline, so the
  bitmaps are positioned without adding the baseline again.
- Each file has its own nominal design size (design_size x scale). One source
  pixel becomes units_per_em / (design_size x scale) units, so at the file's
  native ppem one bitmap pixel is exactly one screen pixel.
- --prefer native (default) uses the smallest scale that has the glyph, which
  keeps the font pixel-exact at the design size (12 px for System). Larger
  files only fill missing glyphs (accents, for example).
  --prefer highest always uses the largest scale (175 > 150 > 125 > 100),
  favoring detail at large sizes.
- Glyphs from 150/175 get slightly rounded corners; 100/125 stay square
  (--round / --no-round force one of the two behaviors).
- --smooth reduces the pixelated look without changing the design: it applies
  a quadratic B-spline with moderate strength (blend 0.25) to the contours,
  using the largest available resolution as the base. --smooth-style fillet
  only rounds corners (more conservative); --smooth-style spline
  --smooth-blend 0.5 reproduces the classic B-spline.
- --per-source also writes an exact .ttf for each input .pfont at that file's
  native ppem.
- Every run writes three files, all named from the .pfont "font" line as
  in build_ttf.py: the consolidated output (a .ttc by default), plus
  <name>-Regular.ttf and <name>-Italic.ttf. The italic is synthesized as in
  build_ttf.py: half a pixel of slant per pixel above the baseline. --italic
  applies the italic style to a .ttf consolidated output.
"""

from __future__ import annotations

import argparse
import math
import re
import unicodedata
from dataclasses import dataclass, field
from pathlib import Path
from typing import Callable, Dict, List, Optional, Tuple

from fontTools.agl import UV2AGL
from fontTools.fontBuilder import FontBuilder
from fontTools.misc.roundTools import otRound
from fontTools.misc.timeTools import timestampFromString
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib import TTCollection, TTFont, newTable

VERSION = "1.000"
BUILD_DATE = "Tue Oct 20 12:00:00 2026"


@dataclass
class GlyphDef:
    codepoint: Optional[int]
    glyph_name: str
    advance: int
    top: int
    rows: List[str] = field(default_factory=list)


@dataclass
class PfontDef:
    source_path: Path
    scale_rank: int
    scale: float = 1.0
    family_name: str = "ZacOS 9"
    height: int = 16
    baseline: int = 12
    cap: int = 9
    xheight: int = 6
    accent_gap: int = 1
    glyphs: List[GlyphDef] = field(default_factory=list)
    marks: Dict[str, List[str]] = field(default_factory=dict)


MARKS = {
    "0300": "grave",
    "0301": "acute",
    "0302": "circumflex",
    "0303": "tilde",
    "0308": "diaeresis",
    "030A": "ring",
    "0327": "cedilla",
}


@dataclass
class CandidateGlyph:
    glyph: GlyphDef
    pfont: PfontDef
    rank_key: Tuple[int, int, int]
    is_high_res: bool


def resolve_token(token: str) -> Tuple[Optional[int], str]:
    """Resolve a .pfont character token to (codepoint, glyph_name).

    Uses the same glyph names as the ZacOS build_ttf.py (AGL/uniXXXX), so the
    consolidated font stays compatible with the other faces.
    """

    def name_for(cp: int) -> str:
        return UV2AGL.get(cp, f"uni{cp:04X}")

    if token == "space":
        return 0x0020, "space"

    m = re.fullmatch(r"U\+([0-9A-Fa-f]{4,6})", token)
    if m:
        cp = int(m.group(1), 16)
        return cp, name_for(cp)

    if len(token) == 1:
        cp = ord(token)
        return cp, name_for(cp)

    safe = re.sub(r"[^A-Za-z0-9_]", "_", token)
    return None, f"g_{safe}"


def detect_scale_info(path: Path) -> Tuple[str, int, bool]:
    """
    Return (tag, numeric_rank, is_high_res).
    - 175 -> rank 175, rounded by default
    - 150 -> rank 150, rounded by default
    - 125 -> rank 125, not rounded by default
    - 100 / base -> rank 100, not rounded by default
    """
    name = path.stem.lower()
    for tag, rank, high_res in (
        ("175", 175, True),
        ("150", 150, True),
        ("125", 125, False),
    ):
        if name.endswith(f"-{tag}") or f"-{tag}-" in name or name.endswith(f"_{tag}"):
            return tag, rank, high_res
    return "100", 100, False


def compose_accents(pfont: PfontDef) -> None:
    """Compose accented Latin glyphs (0xC0..0x17F) from base glyphs and marks."""
    by_cp: Dict[int, GlyphDef] = {
        g.codepoint: g for g in pfont.glyphs if g.codepoint is not None
    }
    gap = pfont.accent_gap
    for cp in range(0xC0, 0x180):
        if cp in by_cp:
            continue
        parts = unicodedata.decomposition(chr(cp)).split()
        if len(parts) != 2 or parts[1] not in MARKS or MARKS[parts[1]] not in pfont.marks:
            continue
        base_cp = int(parts[0], 16)
        if base_cp == ord("i"):
            base_cp = 0x0131  # dotless i
        base = by_cp.get(base_cp)
        if not base:
            continue
        mark = pfont.marks[MARKS[parts[1]]]
        mw, mh = len(mark[0]), len(mark)
        ink_cols = [x for r in base.rows for x, c in enumerate(r) if c == "#"]
        if not ink_cols:
            continue
        ink_min, ink_max = min(ink_cols), max(ink_cols)
        pad = max(0, mw - (ink_max - ink_min + 1))
        lp, rp = pad // 2, pad - pad // 2
        padded_rows = ["." * lp + r + "." * rp for r in base.rows]
        padded_adv = base.advance + pad
        ink_cols = [x for r in padded_rows for x, c in enumerate(r) if c == "#"]
        ink_min, ink_max = min(ink_cols), max(ink_cols)
        mx = (ink_min + ink_max + 1 - mw) // 2
        mx = max(0, min(mx, padded_adv - mw))
        rows = {base.top + i: list(r) for i, r in enumerate(padded_rows)}
        bottom = base.top + len(padded_rows) - 1
        if MARKS[parts[1]] == "cedilla":
            y0 = max(1, bottom + 1)
        else:
            y0 = base.top - gap - mh
        for i, r in enumerate(mark):
            y = y0 + i
            row = rows.setdefault(y, ["."] * padded_adv)
            for j, c in enumerate(r):
                if c == "#":
                    row[mx + j] = "#"
        top = min(rows)
        if top < -pfont.baseline or max(rows) > pfont.height - pfont.baseline - 1:
            continue
        out = ["".join(rows.get(y, ["."] * padded_adv)) for y in range(top, max(rows) + 1)]
        _, gname = resolve_token(f"U+{cp:04X}")
        composed = GlyphDef(
            codepoint=cp,
            glyph_name=gname,
            advance=padded_adv,
            top=top,
            rows=out,
        )
        pfont.glyphs.append(composed)
        by_cp[cp] = composed


def parse_pfont(path: Path) -> PfontDef:
    """Parse a .pfont file.

    Format: "char C ADVANCE TOP", where TOP is the bitmap row relative to the
    baseline (0 is the row immediately above it) and the following rows go
    down from TOP. Comment lines start with ';'.
    """
    _, rank, _ = detect_scale_info(path)
    pfont = PfontDef(source_path=path, scale_rank=rank, scale=rank / 100.0)
    current: Optional[GlyphDef] = None
    current_mark: Optional[str] = None

    for raw_line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        line = raw_line.rstrip("\r\n")
        if not line.strip() or line.lstrip().startswith(";"):
            continue

        if set(line).issubset({"#", "."}):
            if current is not None:
                current.rows.append(line)
            elif current_mark is not None:
                pfont.marks.setdefault(current_mark, []).append(line)
            continue

        parts = line.split()
        cmd = parts[0]
        current = None
        current_mark = None

        if cmd == "font" and len(parts) >= 2:
            pfont.family_name = " ".join(parts[1:])
        elif cmd == "height" and len(parts) >= 2:
            pfont.height = int(parts[1])
        elif cmd == "baseline" and len(parts) >= 2:
            pfont.baseline = int(parts[1])
        elif cmd == "cap" and len(parts) >= 2:
            pfont.cap = int(parts[1])
        elif cmd == "xheight" and len(parts) >= 2:
            pfont.xheight = int(parts[1])
        elif cmd == "accent-gap" and len(parts) >= 2:
            pfont.accent_gap = int(parts[1])
        elif cmd == "mark" and len(parts) >= 2:
            current_mark = parts[1]
            pfont.marks[current_mark] = []
        elif cmd == "char" and len(parts) >= 4:
            token = parts[1]
            advance = int(parts[2])
            top = int(parts[3])
            cp, gname = resolve_token(token)
            current = GlyphDef(
                codepoint=cp,
                glyph_name=gname,
                advance=advance,
                top=top,
                rows=[],
            )
            pfont.glyphs.append(current)

    compose_accents(pfont)
    return pfont


def family_name_from_pfonts(pfonts: List[PfontDef]) -> str:
    """Return the base family name from the lowest-scale source.

    The .pfont "font" line holds the real font name (for example
    "ZacOS 9 System"). Scaled drafts append a scale suffix such as "1.75x",
    which is stripped so the family reads like build_ttf.py does.
    """
    base = min(pfonts, key=lambda p: p.scale_rank)
    name = re.sub(r"\s+\d+(?:\.\d+)?x$", "", base.family_name).strip()
    return name or "ZacOS 9"


def build_grid(glyph: GlyphDef) -> List[List[bool]]:
    """Convert the '#' and '.' rows into a boolean matrix [row][col]."""
    max_cols = max([glyph.advance, 1] + [len(r) for r in glyph.rows])
    grid: List[List[bool]] = []
    for r in glyph.rows:
        row_bools = [(ch == "#") for ch in r.ljust(max_cols, ".")]
        grid.append(row_bools)
    return grid


def trace_ink_contours(grid: List[List[bool]]) -> List[List[Tuple[int, int]]]:
    """Trace the ink edge as closed contours of (row, column) vertices.

    Every edge separates an ink cell from an empty one and is walked with the
    ink on the right. Adjacent rows and columns therefore become a single
    contour with no internal edges - those internal edges were what created
    seams when ppem was fractional. Holes automatically come out with the
    opposite orientation, ready for TrueType's non-zero rule.
    """
    rows = len(grid)
    cols = len(grid[0]) if rows else 0

    def ink(r: int, c: int) -> bool:
        return 0 <= r < rows and 0 <= c < cols and grid[r][c]

    edges: Dict[Tuple[int, int], List[Tuple[int, int]]] = {}

    def add(start: Tuple[int, int], end: Tuple[int, int]) -> None:
        edges.setdefault(start, []).append(end)

    for r in range(rows):
        for c in range(cols):
            if not grid[r][c]:
                continue
            if not ink(r - 1, c):
                add((r, c), (r, c + 1))          # top: west -> east
            if not ink(r, c + 1):
                add((r, c + 1), (r + 1, c + 1))  # right: north -> south
            if not ink(r + 1, c):
                add((r + 1, c + 1), (r + 1, c))  # bottom: east -> west
            if not ink(r, c - 1):
                add((r + 1, c), (r, c))          # left: south -> north

    def turn_rank(
        start: Tuple[int, int],
        vertex: Tuple[int, int],
        end: Tuple[int, int],
    ) -> int:
        incoming = (vertex[0] - start[0], vertex[1] - start[1])
        outgoing = (end[0] - vertex[0], end[1] - vertex[1])
        right = (incoming[1], -incoming[0])
        left = (-right[0], -right[1])
        if outgoing == right:
            return 0  # right: keep the same component
        if outgoing == incoming:
            return 1  # straight
        if outgoing == left:
            return 2  # left
        return 3      # U-turn

    contours: List[List[Tuple[int, int]]] = []
    for start_vertex in list(edges):
        while edges.get(start_vertex):
            start = start_vertex
            cur = edges[start].pop()
            loop = [start, cur]
            prev = start
            while cur != start:
                options = edges.get(cur)
                if not options:
                    break
                nxt = min(options, key=lambda v: turn_rank(prev, cur, v))
                options.remove(nxt)
                loop.append(nxt)
                prev, cur = cur, nxt
            if loop and loop[-1] == start:
                loop.pop()
            if len(loop) >= 4:
                contours.append(loop)
    return contours


def simplify_contour(
    loop: List[Tuple[int, int]],
) -> List[Tuple[int, int]]:
    """Remove vertices that sit in the middle of a straight segment."""
    points = list(loop)
    changed = True
    while changed and len(points) > 3:
        changed = False
        kept: List[Tuple[int, int]] = []
        count = len(points)
        for i, cur in enumerate(points):
            prev = points[i - 1]
            nxt = points[(i + 1) % count]
            v1 = (cur[0] - prev[0], cur[1] - prev[1])
            v2 = (nxt[0] - cur[0], nxt[1] - cur[1])
            straight = v1[0] * v2[1] - v1[1] * v2[0] == 0
            forward = v1[0] * v2[0] + v1[1] * v2[1] > 0
            if straight and forward:
                changed = True
                continue
            kept.append(cur)
        points = kept
    return points


def emit_contour(
    pen: TTGlyphPen,
    loop: List[Tuple[int, int]],
    vertex_to_xy: Callable[[Tuple[int, int]], Tuple[float, float]],
    radius: float,
) -> None:
    """Emit a closed contour, rounding corners when radius > 0."""
    points = [vertex_to_xy(vertex) for vertex in loop]
    count = len(points)

    if radius <= 0.0:
        pen.moveTo(points[0])
        for point in points[1:]:
            pen.lineTo(point)
        pen.closePath()
        return

    starts: List[Tuple[float, float]] = []
    ends: List[Tuple[float, float]] = []
    rounded: List[bool] = []
    for i, cur in enumerate(points):
        prev = points[i - 1]
        nxt = points[(i + 1) % count]
        v1 = (cur[0] - prev[0], cur[1] - prev[1])
        v2 = (nxt[0] - cur[0], nxt[1] - cur[1])
        len1 = math.hypot(v1[0], v1[1])
        len2 = math.hypot(v2[0], v2[1])
        cross = v1[0] * v2[1] - v1[1] * v2[0]
        if cross == 0.0 or len1 == 0.0 or len2 == 0.0:
            starts.append(cur)
            ends.append(cur)
            rounded.append(False)
            continue
        r = min(radius, len1 / 2.0, len2 / 2.0)
        u1 = (v1[0] / len1, v1[1] / len1)
        u2 = (v2[0] / len2, v2[1] / len2)
        starts.append((cur[0] - u1[0] * r, cur[1] - u1[1] * r))
        ends.append((cur[0] + u2[0] * r, cur[1] + u2[1] * r))
        rounded.append(r > 0.0)

    pen.moveTo(ends[-1])
    for i in range(count):
        if rounded[i]:
            pen.lineTo(starts[i])
            pen.qCurveTo(points[i], ends[i])
        else:
            pen.lineTo(points[i])
    pen.closePath()


def emit_smooth_contour(
    pen: TTGlyphPen,
    loop: List[Tuple[int, int]],
    vertex_to_xy: Callable[[Tuple[int, int]], Tuple[float, float]],
    blend: float = 0.5,
) -> None:
    """Emit the contour as a closed quadratic B-spline (real curves).

    blend controls the strength: 0.5 puts the on-curve points at the middle
    of each edge (maximum smoothing, classic B-spline); smaller values bring
    the curve closer to the original vertices and preserve more of the design.
    """
    points = [vertex_to_xy(vertex) for vertex in loop]
    count = len(points)
    if count < 3:
        return

    blend = max(0.05, min(blend, 0.5))

    def on_edge(
        a: Tuple[float, float],
        b: Tuple[float, float],
    ) -> Tuple[float, float]:
        return (
            a[0] + (b[0] - a[0]) * blend,
            a[1] + (b[1] - a[1]) * blend,
        )

    on_curve = [on_edge(points[i], points[(i + 1) % count]) for i in range(count)]
    pen.moveTo(on_curve[-1])
    for i in range(count):
        pen.qCurveTo(points[i], on_curve[i])
    pen.closePath()


def collapse_staircases(
    loop: List[Tuple[int, int]],
    max_step: int = 2,
    min_steps: int = 2,
) -> List[Tuple[int, int]]:
    """Replace runs of 1-pixel stairs with a straight diagonal.

    Only monotonic staircases are affected (east/south/east/south...). The
    ends of the run stay put; only the inner steps become one diagonal, so
    long straight edges, simple corners and original proportions remain.
    """
    count = len(loop)
    if count < 4:
        return loop

    def step_of(
        a: Tuple[int, int],
        b: Tuple[int, int],
    ) -> Optional[Tuple[int, int]]:
        dr, dc = b[0] - a[0], b[1] - a[1]
        if abs(dr) + abs(dc) == 0 or abs(dr) + abs(dc) > max_step:
            return None
        return (
            0 if dr == 0 else (1 if dr > 0 else -1),
            0 if dc == 0 else (1 if dc > 0 else -1),
        )

    out: List[Tuple[int, int]] = []
    i = 0
    while i < count:
        start = loop[i]
        dirs: List[Tuple[int, int]] = []
        j = i
        while j < count:
            direction = step_of(loop[j], loop[(j + 1) % count])
            if direction is None:
                break
            if dirs:
                prev = dirs[-1]
                if direction == prev or direction == (-prev[0], -prev[1]):
                    break
                if len(dirs) >= 2 and direction != dirs[-2]:
                    break
            dirs.append(direction)
            j += 1

        if len(dirs) >= min_steps:
            out.append(start)
            out.append(loop[j % count])
            i = j
        else:
            out.append(start)
            i += 1

    cleaned: List[Tuple[int, int]] = []
    for point in out:
        if not cleaned or cleaned[-1] != point:
            cleaned.append(point)
    return cleaned


def rectangle(
    pen: TTGlyphPen,
    x0: float,
    x1: float,
    y0: float,
    y1: float,
    hole: bool = False,
) -> None:
    """Draw a rectangle: clockwise for an outer contour, counter-clockwise for a hole."""
    points = [(x0, y0), (x0, y1), (x1, y1), (x1, y0)]
    if hole:
        points.reverse()
    pen.moveTo(points[0])
    for point in points[1:]:
        pen.lineTo(point)
    pen.closePath()


def emit_scaled_glyph_outlines(
    pen: TTGlyphPen,
    candidate: CandidateGlyph,
    px_units: float,
    round_corners: bool,
    round_ratio: float,
    smooth: bool = False,
    smooth_style: str = "spline",
    smooth_radius: float = 0.5,
    smooth_blend: float = 0.25,
    italic: bool = False,
) -> None:
    """
    Convert the candidate glyph pixels into closed TrueType contours.

    The .pfont "top" is already relative to that file's baseline, so the
    baseline is not added again. A grid vertex (row, col) maps to
    x = col * px and y = -(top + row) + 1, so bitmap row r occupies
    [-y, -y + 1] source pixels, as in ZacOS build_ttf.py: row 0 sits
    immediately above the baseline.
    """
    grid = build_grid(candidate.glyph)
    if not grid:
        return

    top = candidate.glyph.top

    if italic and not smooth and not round_corners:
        for i, row in enumerate(candidate.glyph.rows):
            y_down = top + i
            dx = (-y_down) // 2 if y_down <= 0 else -((y_down + 1) // 2)
            j = 0
            while j < len(row):
                if row[j] != "#":
                    j += 1
                    continue
                k = j
                while k < len(row) and row[k] == "#":
                    k += 1
                rectangle(
                    pen,
                    (j + dx) * px_units,
                    (k + dx) * px_units,
                    (-y_down) * px_units,
                    (-y_down + 1) * px_units,
                )
                j = k
        return

    def vertex_to_xy(vertex: Tuple[int, int]) -> Tuple[float, float]:
        row, col = vertex
        y_down = top + row
        # Synthesized italic, as in build_ttf.py: half a pixel to the right
        # per pixel above the baseline. The offset is anchored at the
        # baseline: (-y_down + 1) is the vertex height relative to it.
        dx = ((-y_down + 1) / 2.0) if italic else 0.0
        return ((col + dx) * px_units, (-y_down + 1) * px_units)

    radius = (px_units * round_ratio) if round_corners else 0.0
    smooth_radius_units = px_units * smooth_radius
    for loop in trace_ink_contours(grid):
        loop = simplify_contour(loop)
        if len(loop) < 3:
            continue
        loop.reverse()  # TrueType: outer contour clockwise
        if smooth and smooth_style == "spline":
            emit_smooth_contour(pen, loop, vertex_to_xy, smooth_blend)
            continue
        if smooth:
            loop = collapse_staircases(loop)
            loop = simplify_contour(loop)
            if len(loop) < 3:
                continue
        emit_contour(
            pen,
            loop,
            vertex_to_xy,
            smooth_radius_units if smooth else radius,
        )


def select_best_glyphs(
    pfonts: List[PfontDef],
    explicit_round: Optional[bool],
    prefer: str = "native",
) -> Dict[Tuple[int, object], CandidateGlyph]:
    """
    Choose a single bitmap for each codepoint (or glyph name without a
    codepoint) among all provided .pfont files.

    - prefer="native": use the smallest scale that has the glyph (the 12 px
      design, for example), so the consolidated font is pixel-exact at the
      design size. Larger files only fill missing glyphs (accents, for
      example).
    - prefer="highest": always use the largest available scale, as in the
      original idea, favoring detail at large sizes.
    """
    best: Dict[Tuple[int, object], CandidateGlyph] = {}

    for pf in pfonts:
        _, _, default_high_res = detect_scale_info(pf.source_path)
        for g in pf.glyphs:
            if g.codepoint is not None:
                key: Tuple[int, object] = (0, g.codepoint)
            else:
                key = (1, g.glyph_name)

            grid_h = len(g.rows)
            grid_w = max([g.advance, 1] + [len(r) for r in g.rows])
            area = grid_h * grid_w

            if explicit_round is not None:
                is_round = explicit_round
            else:
                is_round = default_high_res

            if prefer == "native":
                rank_key: Tuple[int, int, int] = (-pf.scale_rank, area, grid_h)
            else:
                rank_key = (pf.scale_rank, area, grid_h)

            cand = CandidateGlyph(
                glyph=g,
                pfont=pf,
                rank_key=rank_key,
                is_high_res=is_round,
            )

            existing = best.get(key)
            if existing is None or cand.rank_key > existing.rank_key:
                best[key] = cand

    return best


def build_font(
    pfonts: List[PfontDef],
    family_name: str,
    explicit_round: Optional[bool],
    units_per_em: int,
    round_ratio: float = 0.25,
    design_size: float = 12.0,
    prefer: str = "native",
    smooth: bool = False,
    smooth_style: str = "spline",
    smooth_radius: float = 0.5,
    smooth_blend: float = 0.25,
    italic: bool = False,
) -> Tuple[TTFont, Dict[str, int]]:
    """Build one TrueType face from one or more .pfont files.

    Each source has its own nominal design size (design_size x scale). One
    bitmap pixel becomes units_per_em / (design_size x scale) units, so at
    each file's native ppem one source pixel is exactly one screen pixel.

    Returns the font and how many glyphs came from each source file.
    """
    best_glyphs = select_best_glyphs(pfonts, explicit_round, prefer)

    # Line metrics: use the native file when prefer="native" so ascent/descent
    # stay exact on the pixel grid (e.g. 900 upem for Views, 1200 for System).
    if prefer == "native":
        ref_pf = min(pfonts, key=lambda p: (p.scale_rank, p.height))
    else:
        ref_pf = max(pfonts, key=lambda p: (p.scale_rank, p.height))
    ref_height = max(ref_pf.height, 1)
    ref_baseline = ref_pf.baseline
    ref_cap = ref_pf.cap
    ref_xheight = ref_pf.xheight
    ref_px = units_per_em / (design_size * max(ref_pf.scale, 0.01))
    cap_upm = otRound(ref_cap * ref_px)

    # "space" is required in the cmap; synthesize one if no file has it.
    space_key: Tuple[int, object] = (0, 0x0020)
    if space_key not in best_glyphs and (1, "space") not in best_glyphs:
        adv_src = max(1, otRound((units_per_em / 4) / ref_px))
        best_glyphs[space_key] = CandidateGlyph(
            glyph=GlyphDef(
                codepoint=0x0020,
                glyph_name="space",
                advance=adv_src,
                top=0,
                rows=[],
            ),
            pfont=ref_pf,
            rank_key=(0, 0, 0),
            is_high_res=False,
        )

    cmap: Dict[int, str] = {}
    glyph_order = [".notdef"]
    char_strings: Dict[str, object] = {}
    metrics: Dict[str, Tuple[int, int]] = {}
    origin_counts: Dict[str, int] = {}

    # .notdef: hollow box with a one-source-pixel stroke.
    stroke = max(1, otRound(ref_px))
    adv_notdef = otRound(7 * ref_px)
    notdef_pen = TTGlyphPen(None)
    rectangle(notdef_pen, round(1 * ref_px), round(6 * ref_px), 0, cap_upm)
    rectangle(
        notdef_pen,
        round(2 * ref_px),
        round(5 * ref_px),
        stroke,
        max(stroke, cap_upm - stroke),
        hole=True,
    )
    char_strings[".notdef"] = notdef_pen.glyph()
    metrics[".notdef"] = (adv_notdef, stroke)

    glyph_y_max = 0
    glyph_y_min = 0

    for key in sorted(best_glyphs):
        cand = best_glyphs[key]
        g = cand.glyph
        gname = g.glyph_name
        if gname in char_strings:
            continue

        px_units = units_per_em / (design_size * max(cand.pfont.scale, 0.01))
        pen = TTGlyphPen(None)
        emit_scaled_glyph_outlines(
            pen=pen,
            candidate=cand,
            px_units=px_units,
            round_corners=cand.is_high_res,
            round_ratio=round_ratio,
            smooth=smooth,
            smooth_style=smooth_style,
            smooth_radius=smooth_radius,
            smooth_blend=smooth_blend,
            italic=italic,
        )
        glyph_obj = pen.glyph()
        char_strings[gname] = glyph_obj

        advance = otRound(max(g.advance, 0) * px_units)
        coords = getattr(glyph_obj, "coordinates", None)
        lsb = otRound(min(x for x, _ in coords)) if coords else 0
        metrics[gname] = (max(advance, 0), lsb)

        if g.rows:
            glyph_y_max = max(glyph_y_max, otRound((-g.top + 1) * px_units))
            glyph_y_min = min(
                glyph_y_min,
                otRound(-(g.top + len(g.rows) - 1) * px_units),
            )

        glyph_order.append(gname)
        if g.codepoint is not None and g.codepoint not in cmap:
            cmap[g.codepoint] = gname

        origin = cand.pfont.source_path.name
        origin_counts[origin] = origin_counts.get(origin, 0) + 1

    base_ps_name = re.sub(r"[^A-Za-z0-9-]", "", family_name.replace(" ", ""))
    style = "Italic" if italic else "Regular"
    ps_name = f"{base_ps_name}-{style}"
    # Bitmap row 0 sits just above the baseline; the line box has
    # (baseline + 1) pixels above it and (height - baseline - 1) below.
    # If a glyph exceeds that (an accented glyph from another file, for
    # example), ascent/descent grows so the drawing is never clipped.
    ascender = max(otRound((ref_baseline + 1) * ref_px), glyph_y_max)
    descender = min(
        -otRound((ref_height - ref_baseline - 1) * ref_px),
        glyph_y_min,
    )
    x_height = otRound(ref_xheight * ref_px)

    fb = FontBuilder(units_per_em, isTTF=True)
    fb.setupGlyphOrder(glyph_order)
    fb.setupCharacterMap(cmap)
    fb.setupGlyf(char_strings)
    fb.setupHorizontalMetrics(metrics)
    fb.setupHorizontalHeader(
        ascent=ascender,
        descent=descender,
        lineGap=0,
        caretSlopeRise=2 if italic else 1,
        caretSlopeRun=1 if italic else 0,
    )
    fb.setupNameTable(
        {
            "familyName": family_name,
            "styleName": style,
            "uniqueFontIdentifier": f"{ps_name};{VERSION}",
            "fullName": f"{family_name} {style}" if italic else family_name,
            "psName": ps_name,
            "version": f"Version {VERSION}",
            "copyright": "Copyright 2026 the ZacOS 9 project",
            "manufacturer": "ZacOS 9",
            "description": (
                f"{family_name}: an original pixel font drawn for ZacOS 9, "
                f"made for {design_size:g} px. Built from the .pfont sources "
                "by pfont_to_ttf_consolidated.py."
            ),
            "licenseDescription": "GNU General Public License version 3 or later",
            "licenseInfoURL": "https://www.gnu.org/licenses/gpl-3.0.html",
        }
    )
    fb.setupOS2(
        version=4,
        sTypoAscender=ascender,
        sTypoDescender=descender,
        sTypoLineGap=0,
        usWinAscent=ascender,
        usWinDescent=-descender,
        sxHeight=x_height,
        sCapHeight=cap_upm,
        fsType=0,
        usWeightClass=400,
        usWidthClass=5,
        # USE_TYPO_METRICS, plus REGULAR (6) or ITALIC (0).
        fsSelection=(1 << 7) | ((1 << 0) if italic else (1 << 6)),
        achVendID="ZAC9",
    )
    fb.font["OS/2"].recalcUnicodeRanges(fb.font)
    fb.setupPost(
        italicAngle=-26.565 if italic else 0.0,
        underlinePosition=-max(1, otRound(ref_px)),
        underlineThickness=max(1, otRound(ref_px)),
        isFixedPitch=0,
    )
    stamp = timestampFromString(BUILD_DATE)
    fb.setupHead(
        unitsPerEm=units_per_em,
        created=stamp,
        modified=stamp,
        lowestRecPPEM=max(1, otRound(design_size)),
        flags=(1 << 0) | (1 << 3),
        macStyle=(1 << 1) if italic else 0,
    )
    gasp = newTable("gasp")
    gasp.version = 1
    gasp.gaspRange = {0xFFFF: 0x000A}  # symmetric smoothing; no grid fitting
    fb.font["gasp"] = gasp

    return fb.font, origin_counts


def compile_consolidated_ttf(
    pfonts: List[PfontDef],
    output_ttf: Path,
    family_name: str,
    explicit_round: Optional[bool],
    units_per_em: int,
    round_ratio: float = 0.25,
    design_size: float = 12.0,
    prefer: str = "native",
    smooth: bool = False,
    smooth_style: str = "spline",
    smooth_radius: float = 0.5,
    smooth_blend: float = 0.25,
    italic: bool = False,
) -> Dict[str, int]:
    """Build a single face and write it to output_ttf."""
    font, counts = build_font(
        pfonts=pfonts,
        family_name=family_name,
        explicit_round=explicit_round,
        units_per_em=units_per_em,
        round_ratio=round_ratio,
        design_size=design_size,
        prefer=prefer,
        smooth=smooth,
        smooth_style=smooth_style,
        smooth_radius=smooth_radius,
        smooth_blend=smooth_blend,
        italic=italic,
    )
    output_ttf.parent.mkdir(parents=True, exist_ok=True)
    font.save(str(output_ttf))
    return counts


def compile_consolidated_collection(
    pfonts: List[PfontDef],
    output_ttc: Path,
    family_name: str,
    explicit_round: Optional[bool],
    units_per_em: int,
    round_ratio: float = 0.25,
    design_size: float = 12.0,
    prefer: str = "native",
    smooth: bool = False,
    smooth_style: str = "spline",
    smooth_radius: float = 0.5,
    smooth_blend: float = 0.25,
) -> Dict[str, int]:
    """Build a TrueType Collection holding the Regular and Italic faces."""
    common = dict(
        pfonts=pfonts,
        family_name=family_name,
        explicit_round=explicit_round,
        units_per_em=units_per_em,
        round_ratio=round_ratio,
        design_size=design_size,
        prefer=prefer,
        smooth=smooth,
        smooth_style=smooth_style,
        smooth_radius=smooth_radius,
        smooth_blend=smooth_blend,
    )
    regular, counts = build_font(italic=False, **common)
    italic, _ = build_font(italic=True, **common)
    collection = TTCollection()
    collection.fonts = [regular, italic]
    output_ttc.parent.mkdir(parents=True, exist_ok=True)
    collection.save(str(output_ttc))
    return counts


def compile_single_source_ttf(
    pf: PfontDef,
    output_ttf: Path,
    family_name: str,
    design_size: float,
) -> None:
    """Write an exact .ttf for a single .pfont at that file's native ppem."""
    nominal = design_size * max(pf.scale, 0.01)
    compile_consolidated_ttf(
        pfonts=[pf],
        output_ttf=output_ttf,
        family_name=f"{family_name} {nominal:g}",
        explicit_round=False,
        units_per_em=max(1, otRound(nominal * 100)),
        round_ratio=0.0,
        design_size=design_size,
        prefer="native",
    )


def main() -> None:
    parser = argparse.ArgumentParser(
        description=(
            "Convert ZacOS 9 .pfont files to TrueType, preserving each file's "
            "baseline and nominal design size."
        )
    )
    parser.add_argument(
        "inputs",
        nargs="+",
        type=Path,
        help="Input .pfont files (for example base, 125, 150, 175)",
    )
    parser.add_argument(
        "-o",
        "--output",
        type=Path,
        default=None,
        help=(
            "Consolidated output file. A .ttc gets a collection with Regular "
            "and Italic; a .ttf gets a single face. Default: "
            "build/ttf/<font name>.ttc"
        ),
    )
    parser.add_argument(
        "--family-name",
        type=str,
        default=None,
        help=(
            "Deprecated and ignored: the family name always comes from the "
            ".pfont \"font\" line, as in build_ttf.py"
        ),
    )
    parser.add_argument(
        "--design-size",
        type=float,
        default=None,
        help=(
            "Nominal design size in px: 12 for System, 9 for Views "
            "(default: auto-detected from font name, else 12)"
        ),
    )
    parser.add_argument(
        "--upm",
        type=int,
        default=None,
        help=(
            "Units per Em for the consolidated font "
            "(default: design-size x 100, as in ZacOS build_ttf.py)"
        ),
    )
    parser.add_argument(
        "--prefer",
        choices=("native", "highest"),
        default=None,
        help=(
            "native: use the smallest scale that has the glyph, pixel-exact "
            "at the design size; highest: always use the largest scale "
            "(default: native, or highest with --smooth)"
        ),
    )
    parser.add_argument(
        "--round-ratio",
        type=float,
        default=None,
        help=(
            "Corner rounding radius relative to a source pixel "
            "(default: 0.25; not used with --smooth)"
        ),
    )
    parser.add_argument(
        "--smooth",
        action="store_true",
        help=(
            "Reduce the pixelated look without changing the design: "
            "B-spline curves with moderate strength, based on the largest "
            "resolution"
        ),
    )
    parser.add_argument(
        "--smooth-style",
        choices=("spline", "fillet"),
        default="spline",
        help=(
            "spline: B-spline curves with controlled strength (default); "
            "fillet: only small corner fillets, more conservative"
        ),
    )
    parser.add_argument(
        "--smooth-radius",
        type=float,
        default=0.5,
        help=(
            "Fillet radius for --smooth-style fillet, as a fraction of a "
            "source pixel (default: 0.5)"
        ),
    )
    parser.add_argument(
        "--smooth-blend",
        type=float,
        default=0.25,
        help=(
            "Strength for --smooth-style spline: 0.5 is the classic "
            "(aggressive) B-spline; 0.2-0.3 preserves more of the design "
            "(default: 0.25)"
        ),
    )
    parser.add_argument(
        "--per-source",
        type=Path,
        default=None,
        help=(
            "Also write an exact .ttf for each input .pfont into this "
            "directory (named after the scale suffix)"
        ),
    )
    parser.add_argument(
        "--faces-dir",
        type=Path,
        default=None,
        help=(
            "Directory for <name>-Regular.ttf and <name>-Italic.ttf "
            "(default: the consolidated output directory)"
        ),
    )
    parser.add_argument(
        "--italic",
        action="store_true",
        help="Make a .ttf output italic (synthesized); ignored for .ttc",
    )
    round_group = parser.add_mutually_exclusive_group()
    round_group.add_argument(
        "--round",
        dest="force_round",
        action="store_true",
        default=None,
        help="Force rounding on every glyph",
    )
    round_group.add_argument(
        "--no-round",
        dest="force_round",
        action="store_false",
        default=None,
        help="Disable rounding on every glyph",
    )

    args = parser.parse_args()

    if args.smooth and args.force_round is False:
        raise SystemExit("[ERROR] --smooth and --no-round are incompatible.")

    prefer = args.prefer if args.prefer is not None else (
        "highest" if args.smooth else "native"
    )
    if args.round_ratio is not None:
        round_ratio = args.round_ratio
    else:
        round_ratio = 0.5 if args.smooth else 0.25
    explicit_round = args.force_round
    if args.smooth and explicit_round is None:
        explicit_round = True

    loaded_pfonts: List[PfontDef] = []
    for p in args.inputs:
        if not p.exists():
            print(f"[WARNING] Skipping missing file: {p}")
            continue
        loaded_pfonts.append(parse_pfont(p))

    if not loaded_pfonts:
        raise SystemExit("[ERROR] No valid .pfont file was loaded.")

    family_name = family_name_from_pfonts(loaded_pfonts)
    base_name = re.sub(r"[^A-Za-z0-9-]", "", family_name.replace(" ", ""))
    design_size = args.design_size
    if design_size is None:
        if "views" in family_name.lower() or any("views-9" in p.name.lower() for p in args.inputs):
            design_size = 9.0
        else:
            design_size = 12.0
    if args.family_name is not None:
        print(
            "[WARNING] --family-name is deprecated and ignored; using the "
            f".pfont name \"{family_name}\"."
        )

    output = (
        args.output
        if args.output is not None
        else Path("build/ttf") / f"{base_name}.ttc"
    )

    units_per_em = (
        args.upm
        if args.upm is not None
        else max(1, otRound(design_size * 100))
    )

    is_collection = output.suffix.lower() == ".ttc"
    if is_collection:
        if args.italic:
            print("[INFO] --italic is ignored for .ttc output (both faces are included).")
        counts = compile_consolidated_collection(
            pfonts=loaded_pfonts,
            output_ttc=output,
            family_name=family_name,
            explicit_round=explicit_round,
            units_per_em=units_per_em,
            round_ratio=round_ratio,
            design_size=design_size,
            prefer=prefer,
            smooth=args.smooth,
            smooth_style=args.smooth_style,
            smooth_radius=args.smooth_radius,
            smooth_blend=args.smooth_blend,
        )
        print(
            f"[OK] Font collection written to: {output} "
            f"(Regular + Italic, upm={units_per_em})"
        )
    else:
        counts = compile_consolidated_ttf(
            pfonts=loaded_pfonts,
            output_ttf=output,
            family_name=family_name,
            explicit_round=explicit_round,
            units_per_em=units_per_em,
            round_ratio=round_ratio,
            design_size=design_size,
            prefer=prefer,
            smooth=args.smooth,
            smooth_style=args.smooth_style,
            smooth_radius=args.smooth_radius,
            smooth_blend=args.smooth_blend,
            italic=args.italic,
        )
        style = "Italic" if args.italic else "Regular"
        print(f"[OK] {style} font written to: {output} (upm={units_per_em})")

    if args.smooth:
        detail = (
            f"radius {args.smooth_radius:g} px"
            if args.smooth_style == "fillet"
            else f"blend {args.smooth_blend:g}"
        )
        print(
            f"     smooth mode: style {args.smooth_style}, "
            f"{detail}, base {prefer}"
        )
    for name, count in sorted(counts.items()):
        print(f"     {count:3d} glyphs from {name}")

    if args.per_source is not None:
        args.per_source.mkdir(parents=True, exist_ok=True)
        for pf in loaded_pfonts:
            path = args.per_source / f"{base_name}-{pf.scale_rank}.ttf"
            compile_single_source_ttf(
                pf=pf,
                output_ttf=path,
                family_name=family_name,
                design_size=design_size,
            )
            print(f"[OK] Exact font written to: {path}")

    if args.faces_dir is not None:
        faces_dir = args.faces_dir
    else:
        faces_dir = output.parent
    faces_dir.mkdir(parents=True, exist_ok=True)
    for style, italic in (("Regular", False), ("Italic", True)):
        path = faces_dir / f"{base_name}-{style}.ttf"
        compile_consolidated_ttf(
            pfonts=loaded_pfonts,
            output_ttf=path,
            family_name=family_name,
            explicit_round=explicit_round,
            units_per_em=units_per_em,
            round_ratio=round_ratio,
            design_size=design_size,
            prefer=prefer,
            smooth=args.smooth,
            smooth_style=args.smooth_style,
            smooth_radius=args.smooth_radius,
            smooth_blend=args.smooth_blend,
            italic=italic,
        )
        print(f"[OK] {style} face written to: {path}")


if __name__ == "__main__":
    main()