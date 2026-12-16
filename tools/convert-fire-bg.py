"""Stage 4: prepare src/revg-section3-bg.inc for fire pillars drawn as background.

The pillars (kind ok_fire) stand still, and all but the first (X 1520) fill whole 16 px
attribute blocks, so src/revg-fire.inc can draw them with name table writes. From camera
column FIRST_CAMERA on they need their own tiles and a background palette. This tool:

- frees background palette 3 after the zone swap (grey stone moves to palette 0, where
  its dark grey $2D becomes $00) and gives it the flames' colours;
- adds the flame tiles to the upload lists and moves the section's other tiles out of
  their CHR slots while they are resident;
- writes the s4f_* tables for revg-fire.inc into the map bank.

Running it twice is harmless. Run it again after convert-revg-bg.py (--section 3),
convert-revg-spawns.py or convert-revg-sprites.py; it reads the flames from the built
ROM, so build first and once more afterwards.
"""
import re
import sys
from pathlib import Path

SRC = Path(__file__).resolve().parent.parent / "src"
PATH = SRC / "revg-section3-bg.inc"
FIRST_SLOT, SLOTS, MARGIN, VIEW = 0x25, 219, 2, 17
ZONE = 96                       # zone 2 starts at this column
FIRST_CAMERA = 98               # flames are background from this camera column (revg-fire.inc)
FLAME_COLOURS = [0x0F, 0x16, 0x27]      # sprite palette 1
FLAME_PALETTE = [0x0F, 0x17, 0x16, 0x27]      # $17: the wall behind the tall flames' tips
LEVELS = [("rf_55EC", 32, 16), ("rf_5602", 40, 24), ("rf_5631", 48, 32)]  # Y, half height
FLAME_ID = 0x8000
PER_COLUMN = 2                  # flame tiles queued per camera column
BEGIN, END = "; >>> convert-fire-bg.py\n", "; <<< convert-fire-bg.py\n"


def values(text):
    return [int(v, 16) for line in text.splitlines() if line.strip().startswith(".byte")
            for v in re.findall(r"\$([0-9A-F]{2})\b", line.split(";")[0])]


def rows_of(data, width=32):
    return "".join("    .byte " + ", ".join(f"${v:02X}" for v in data[i:i + width]) + "\n"
                   for i in range(0, len(data), width))


def flames():
    """-> {(level, mirror): {(y, x): colour index 2-3}} around the object's centre."""
    text = (SRC / "revg-sprite-data.inc").read_text(encoding="utf-8")
    ids = {n: int(v, 16) for n, v in re.findall(r"^(rf_\w+) = \$([0-9A-F]+)", text, re.M)}
    tile_bank = int(re.search(r"^revg_spr_tile_bank = (\d+)", text, re.M)[1])
    meta_bank = int(re.search(r"^revg_spr_meta_bank = (\d+)", text, re.M)[1])
    rom = (SRC.parent / "build" / "vrc7a-test-512k.nes").read_bytes()[16:]
    out = {}
    for level, (name, _, half) in enumerate(LEVELS, 1):
        at = (meta_bank + (ids[name] >> 13)) * 0x2000 + (ids[name] & 0x1FFF)
        pixels = {}
        for i in range(rom[at + 3]):
            top, left, tile, attr = rom[at + 4 + 4 * i:at + 8 + 4 * i]
            top, left = (top ^ 0x80) - 0x80, (left ^ 0x80) - 0x80
            assert attr & 3 == 1, "the flames' palette changed"
            src = tile_bank * 0x2000 + (tile | (attr >> 2 & 7) << 8) * 32
            for y in range(16):
                row = src + (y & 7) + (16 if y > 7 else 0)
                for x in range(8):
                    v = (rom[row] >> (7 - x) & 1) | (rom[row + 8] >> (7 - x) & 1) << 1
                    if v:
                        key = (top + (15 - y if attr & 0x80 else y), left + (7 - x if attr & 0x40 else x))
                        pixels.setdefault(key, v)
        assert all(-half <= y < half and -8 <= x < 8 for y, x in pixels), name
        out[level, 0] = pixels
        out[level, 1] = {(y, -1 - x): v for (y, x), v in pixels.items()}
    return out


def main():
    text = PATH.read_text(encoding="utf-8")

    def label(name):
        return values(re.search(rf"^{name}:.*\n((?:    \.byte .*\n)+)", text, re.M)[1])

    def replace(name, data):
        nonlocal text
        m = re.search(rf"^{name}:.*\n((?:    \.byte .*\n)+)", text, re.M)
        text = text[:m.start(1)] + rows_of(data) + text[m.end(1):]

    cameras = int(re.search(r"^revg4_bg_camera_columns = (\d+)", text, re.M)[1])
    grid = [label(f"revg4_bg_map_row{r}") for r in range(13)]
    width = len(grid[0])
    corner = [label(f"revg4_bg_mt_{q}") for q in ("tl", "tr", "bl", "br")]
    attrs = [label(f"revg4_bg_attr_row{r}") for r in range(7)]

    # Pattern banks.
    patterns, slots = [], []
    bodies = list(re.finditer(r"(; Bank \d+: tiles )(\d+)-(\d+)(\.\n)(.*?)(    \.res \$E000 - \*, \$FF\n)", text, re.S))
    assert len(bodies) == 2
    for m in bodies:
        n = int(m[3]) - int(m[2]) + 1
        data = values(m[5].split(BEGIN)[0])
        patterns += [bytes(data[15 + 16 * i:31 + 16 * i]) for i in range(n)]
        slots += data[15 + 0x1000:15 + 0x1000 + n]

    extra = {}                                  # tiles an earlier run numbered $8000 on
    m = re.search(r"^s4f_flame_tiles = (\d+)", text, re.M)
    if m:
        data, spots = label("s4f_patterns"), label("s4f_slots")
        for i in range(int(m[1]), len(spots)):
            extra[FLAME_ID | i] = len(patterns)
            patterns.append(bytes(data[16 * i:16 * i + 16]))
            slots.append(spots[i])
    text = re.sub(re.escape(BEGIN) + ".*?" + re.escape(END), "", text, flags=re.S)

    # Replay the upload lists to find which tile each metatile corner means.
    start = [a | b << 8 for a, b in zip(label("revg4_bg_right_start_lo"), label("revg4_bg_right_start_hi"))]
    ids = [a | b << 8 for a, b in zip(label("revg4_bg_right_id_lo"), label("revg4_bg_right_id_hi"))]
    resident, meaning = {}, {}
    for p in range(cameras):
        for t in ids[start[p]:start[p + 1]]:
            t = extra.get(t, t)
            if t < FLAME_ID:
                resident[slots[t]] = t
        for col in range(max(0, p - MARGIN), min(width, p + VIEW + MARGIN)):
            for r in range(13):
                for q in range(4):
                    s = corner[q][grid[r][col]]
                    if s:
                        key = (grid[r][col], q)
                        assert meaning.setdefault(key, resident[s]) == resident[s], key
    metas = []
    for m in range(len(corner[0])):             # copies of a pattern are one tile here
        metas.append(tuple(patterns.index(patterns[meaning[m, q]]) if (m, q) in meaning else -1 for q in range(4)))

    # Free palette 3 in zone 2: 2D/17/00 -> 00/17/00 in palette 0 (10/00/17).
    def palette_at(r, c):
        return attrs[r // 2][c // 2] >> (4 * (r & 1) + 2 * (c & 1)) & 3

    def recolour(t):
        if t < 0:
            return t
        lo, hi = patterns[t][:8], patterns[t][8:]
        a, b = bytearray(8), bytearray(8)
        for y in range(8):
            for x in range(8):
                v = (0, 2, 3, 2)[(lo[y] >> x & 1) | (hi[y] >> x & 1) << 1]
                a[y] |= (v & 1) << x
                b[y] |= (v >> 1) << x
        new = bytes(a + b)
        if new not in patterns:
            patterns.append(new)
        return patterns.index(new)

    moved = 0
    for r in range(13):
        for c in range(ZONE, width):
            if palette_at(r, c) == 3:
                meta = tuple(recolour(t) for t in metas[grid[r][c]])
                if meta not in metas:
                    metas.append(meta)
                grid[r][c] = metas.index(meta)
                attrs[r // 2][c // 2] &= ~(3 << (4 * (r & 1) + 2 * (c & 1)))
                moved += 1
    assert len(metas) <= 256, "too many metatiles"
    zone2 = label("revg4_bg_palette_forest")
    replace("revg4_bg_palette_forest", zone2[:4] + FLAME_PALETTE)

    # The grey copies can overfill a window: merge the closest pair in it (as
    # convert-revg-bg.py does: black against a colour counts twice, rare tiles go first).
    def pixels(t):
        lo, hi = patterns[t][:8], patterns[t][8:]
        return [(lo[y] >> x & 1) | (hi[y] >> x & 1) << 1 for y in range(8) for x in range(8)]

    merged = []
    while True:
        usage = {}
        for row in grid:
            for m in row:
                for t in metas[m]:
                    usage[t] = usage.get(t, 0) + 1
        column = [{t for r in range(13) for t in metas[grid[r][c]] if t >= 0} for c in range(width)]
        worst = max((set().union(*column[max(0, q - MARGIN):min(width, q + VIEW + MARGIN)])
                     for q in range(cameras)), key=len)
        if len(worst) <= SLOTS:
            break
        px = {t: pixels(t) for t in worst}
        best = None
        for a in worst:
            for b in worst:
                if a < b:
                    diff = sum((u != v) + ((u == 0) != (v == 0)) for u, v in zip(px[a], px[b]))
                    key = (diff * min(usage[a], usage[b]), a, b)
                    best = min(best, key) if best else key
        _, a, b = best
        keep, drop = (a, b) if usage[a] >= usage[b] else (b, a)
        merged.append(best[0])
        metas = [tuple(keep if t == drop else t for t in m) for m in metas]

    # Drop patterns nothing uses any more, keeping the order of the others.
    used = sorted({t for row in grid for m in row for t in metas[m] if t >= 0})
    renumber = {t: i for i, t in enumerate(used)}
    patterns = [patterns[t] for t in used]
    metas = [tuple(renumber.get(t, -1) for t in m) for m in metas]

    spawn = (SRC / "revg-section3-spawns.inc").read_text(encoding="utf-8")
    kinds = re.search(r"^revg4_fix_kind: \.byte (.*)$", spawn, re.M)[1].split(", ")
    xs = [int(v) for v in re.findall(r"<(\d+)", re.search(r"^revg4_fix_x_lo: \.byte (.*)$", spawn, re.M)[1])]

    # Flame tiles: one name table cell per 8x8 of each level and mirror, $00 = not flame.
    art = flames()
    flame_tiles, cells = [], []
    # Behind the tips of the tall flames (rows 22-23) is the same wall everywhere: keep its
    # light brown around them. Lower down, the gaps stay black.
    zone = label("revg4_bg_palette")[:8] + label("revg4_bg_palette_forest")[:4]
    wall = set()
    for k, x in zip(kinds, xs):
        if k == "ok_fire" and x % 16 == 8:
            pal = zone[4 * palette_at(9, x // 16):][:4]
            wall.add(tuple(tuple(pal[(patterns[t][y] >> (7 - i) & 1) | (patterns[t][y + 8] >> (7 - i) & 1) << 1]
                                 == 0x17 for y in range(8) for i in range(8)) for t in metas[grid[9][x // 16]]))
    assert len(wall) == 1, "the wall behind the tall flames differs"
    wall = wall.pop()
    for level, (_, y, half) in enumerate(LEVELS, 1):
        top = 256 - y - half                    # screen line = name table line
        assert top % 16 == 0 and top + 2 * half == 240
        for mirror in (0, 1):
            for x0 in (-8, 0):
                for row in range(22, 30):
                    if row * 8 < top:
                        cells.append(None)
                        continue
                    planes = [bytearray(8), bytearray(8)]
                    for yy in range(8):
                        for xx in range(8):
                            v = art[level, mirror].get((row * 8 + yy - (256 - y), x0 + xx), 0)
                            v = 0 if v == 1 else v      # black
                            if not art[level, mirror].get((row * 8 + yy - (256 - y), x0 + xx)) and row < 24:
                                v = int(wall[(row - 22) * 2 + (x0 == 0)][yy * 8 + xx])
                            planes[0][yy] |= (v & 1) << (7 - xx)
                            planes[1][yy] |= (v >> 1) << (7 - xx)
                    tile = bytes(planes[0] + planes[1])
                    if tile not in flame_tiles:
                        flame_tiles.append(tile)
                    cells.append(flame_tiles.index(tile))
    count = len(flame_tiles)

    # A tile used again far away becomes a copy with its own number and slot. Every tile is
    # then resident over one unbroken run of camera columns, and giving each the first free
    # slot in order of arrival never needs more slots than the fullest window.
    where = {}
    for c in range(width):
        for r in range(13):
            for t in metas[grid[r][c]]:
                if t >= 0:
                    where.setdefault(t, set()).add(c)
    copy_at = {}                                # (tile, column) -> copy
    copies = []                                 # copy -> (tile, first camera, last camera)
    for t, cols in sorted(where.items()):
        last_col = None
        for c in sorted(cols):
            if last_col is None or c - last_col > VIEW + 2 * MARGIN:
                copies.append([t, max(0, c - VIEW - MARGIN + 1), 0])
            copies[-1][2] = min(cameras - 1, c + MARGIN)
            copy_at[t, c] = len(copies) - 1
            last_col = c
    windows = [{i for i, (_, a, b) in enumerate(copies) if a <= p <= b} for p in range(cameras)]
    last = max(x for k, x in zip(kinds, xs) if k == "ok_fire") // 16 + 1    # past it, all are gone
    n = [0] * cameras
    for q in range(FIRST_CAMERA - 1, -1, -1):       # a few per column on the way there
        n[q] = min(count, SLOTS - len(windows[q])) if q == FIRST_CAMERA - 1 else max(0, n[q + 1] - PER_COLUMN)
    for q in range(FIRST_CAMERA, cameras):          # later, only what the boss arena leaves
        n[q] = count if q <= last else max(0, min(n[q - 1] - PER_COLUMN, SLOTS - len(windows[q])))
    assert n[FIRST_CAMERA - 1] == count
    windows = [w | {FLAME_ID | i for i in range(k)} for w, k in zip(windows, n)]
    print("flames resident from camera column", next(q for q in range(cameras) if n[q]), "full until",
          max(q for q in range(cameras) if n[q] == count), "window up to",
          max(len(w) for w, k in zip(windows, n) if k), "of", SLOTS)
    if max(map(len, windows)) > SLOTS:
        sys.exit("a window is too full")
    runs = {}
    for p, w in enumerate(windows):
        for t in w:
            runs[t] = (runs.get(t, (p, p))[0], p)
    new, busy = {}, [-1] * SLOTS
    for t, (a, b) in sorted(runs.items(), key=lambda v: (v[1], v[0])):
        s = next(s for s in range(SLOTS) if busy[s] < a)
        busy[s], new[t] = b, FIRST_SLOT + s

    # The first 512 fill the two pattern banks; the rest follow the flames.
    normal = min(len(copies), 512)
    number = {i: i if i < normal else FLAME_ID | count + i - normal for i in range(len(copies))}
    number |= {FLAME_ID | i: FLAME_ID | i for i in range(count)}
    cells_of, new_grid = {}, []
    for r in range(13):
        new_grid.append([cells_of.setdefault(tuple(copy_at[t, c] if t >= 0 else -1 for t in metas[grid[r][c]]),
                                             len(cells_of)) for c in range(width)])
    metas, grid = list(cells_of), new_grid
    patterns = [patterns[t] for t, _, _ in copies]
    assert len(metas) <= 256, f"{len(metas)} metatiles"
    print("slots assigned,", len(copies) - len(where), "copies;", moved, "grey cells moved,", count, "flame tiles,",
          len(patterns), "section tiles,", len(metas), "metatiles, merged (pixels x uses)", merged)

    right = [sorted(number[t] for t in windows[0])] + [sorted(number[t] for t in windows[q] - windows[q - 1]) for q in range(1, cameras)]
    back = [[]] + [sorted(number[t] for t in windows[q - 1] - windows[q]) for q in range(1, cameras)]
    for name, lists in (("right", right), ("left", back)):
        flat, starts = [], [0]
        for entries in lists:
            flat += entries
            starts.append(len(flat))
        assert max(map(len, lists[1:])) < 200
        replace(f"revg4_bg_{name}_start_lo", [s & 255 for s in starts])
        replace(f"revg4_bg_{name}_start_hi", [s >> 8 for s in starts])
        replace(f"revg4_bg_{name}_id_lo", [t & 255 for t in flat])
        replace(f"revg4_bg_{name}_id_hi", [t >> 8 for t in flat])
    for r in range(13):
        replace(f"revg4_bg_map_row{r}", grid[r])
    for r in range(7):
        replace(f"revg4_bg_attr_row{r}", attrs[r])
    for q, name in enumerate(("tl", "tr", "bl", "br")):
        replace(f"revg4_bg_mt_{name}", [new[m[q]] if m[q] >= 0 else 0 for m in metas])

    for b, m in reversed(list(enumerate(bodies_again(text)))):
        chunk = list(range(256 * b, min(normal, 256 * b + 256)))
        head = m[5].split("    .byte $FF")[0]       # .org and the bank tag
        body = head + rows_of([0xFF] * 15)
        body += "revg4_bg_patterns:\n" if b == 0 else ""
        body += rows_of([v for t in chunk for v in patterns[t]])
        body += rows_of([0xFF] * (0x1000 - 16 * len(chunk)))
        body += "revg4_bg_slots:\n" if b == 0 else ""
        body += rows_of([new[t] for t in chunk])
        if b == 1:
            body += BEGIN + "s4f_patterns:                   ; flame tiles, then copies: upload id $8000 on\n"
            body += rows_of([v for t in flame_tiles + patterns[normal:] for v in t])
            body += "s4f_slots:\n" + rows_of([new[FLAME_ID | i] for i in range(count)]
                                                  + [new[i] for i in range(normal, len(copies))]) + END
        text = text[:m.start()] + f"{m[1]}{chunk[0]}-{chunk[-1]}{m[4]}{body}{m[6]}" + text[m.end():]

    # Tables for revg-fire.inc, indexed by the pillar's placement number (ob_src).
    assert len(kinds) <= 16
    block = [x // 16 if k == "ok_fire" and x % 16 == 8 else 0 for k, x in zip(kinds, xs)]
    block += [0] * (16 - len(block))
    under, base = [], [[], [], []]
    for b in block:
        for side in (0, 1):
            for row in range(9, 13):            # name table rows 22-29
                for half in (0, 2):
                    t = metas[grid[row][b]][side + half] if b else -1
                    under.append(new[t] if t >= 0 else 0)
        for i in range(3):                      # attribute rows 5-7
            base[i].append(attrs[4 + i][b // 2] if b else 0)
    mate = [next((j for j, o in enumerate(block) if o and b and j != i and o // 2 == b // 2), 0)
            for i, b in enumerate(block)]
    tables = BEGIN + "; Fire pillars as background (revg-fire.inc), by placement number; 0 = stays a sprite.\n"
    for name, data in (("s4f_block", block), ("s4f_mate", mate), ("s4f_attr5", base[0]),
                       ("s4f_attr6", base[1]), ("s4f_attr7", base[2])):
        tables += f"{name}:\n" + rows_of(data)
    tables += "s4f_under:                      ; 16 cells each: two columns of name table rows 22-29\n"
    tables += rows_of(under, 16)
    tables += "s4f_cells:                      ; low, middle and tall, each with its mirror image\n"
    tables += rows_of([new[FLAME_ID | c] if c is not None else 0 for c in cells], 16) + END
    at = text.index("    .res $E000 - *, $FF")
    text = text[:at] + tables + text[at:]
    text = re.sub(r"^s4f_\w+ = .*\n", "", text, flags=re.M)
    text = text.replace("; The data banks, placed", f"s4f_flame_tiles = {count}\ns4f_first_camera = {FIRST_CAMERA}\n; The data banks, placed", 1)
    PATH.write_text(text, encoding="utf-8", newline="\n")


def bodies_again(text):
    return re.finditer(r"(; Bank \d+: tiles )(\d+)-(\d+)(\.\n)(.*?)(    \.res \$E000 - \*, \$FF\n)", text, re.S)


if __name__ == "__main__":
    sys.exit(main())
