"""Stage 7: draw the middle of Astaroth as background, ready-shifted for every X offset.

Astaroth is 64 px wide, so he alone fills the eight sprites a scanline can show. The
middle of his body needs only black, blue, white and skin, which is one background
palette. This tool writes, for each pose, facing and X offset inside a 16 px
attribute block, the 16x16 blocks to draw as background and the sprite pieces they
replace (src/revg-astaroth-bg.inc, used by the s7b_* routines in revg-objects.inc).

It reads src/revg-sprite-data.inc and src/revg-section6-bg.inc. It also frees background
palette 3 in the latter: only the carpet (tiles $8C/$8D) uses it, so the carpet moves to
palette 1 and its bright red ($16) becomes dark red ($06). Doing so twice is harmless.
Run it again after convert-revg-sprites.py or convert-revg-bg.py.
"""
import re
import sys
from pathlib import Path

SRC = Path(__file__).resolve().parent.parent / "src"
POSES = [["rf_54C8", "rf_54EC", "rf_5512"], ["rf_54DA"], ["rf_54FE"]]
BG_PALETTE = [0x0F, 0x22, 0x20, 0x37]
NEAREST = {0x17: 0x0F, 0x16: 0x0F, 0x27: 0x37}  # under a sprite; seen only if it drops out
TOLERANCE = 4                   # pixels of throne a 16x16 block may cover with black
FIRST_TILE = 0x9E               # $25-$9D hold the throne room
MAX_BLOCKS = 12                 # per buffer: two buffers of 48 tiles up to $FD
# Free space the sets may use, by linker segment: (bank, bytes).
ROOM = {"BANK0": (0, 7000), "BANK1": (1, 6700), "BANK4": (4, 6200),
        "BANK16": (16, 5800), "BANK17": (17, 4800), "BANK8": (8, 4700)}


def read_bytes(text):
    return [int(v, 16) for line in re.findall(r"^\s*\.byte (.*)$", text, re.M)
            for v in re.findall(r"\$([0-9A-F]{2})\b", line.split(";")[0])]


def load_sprites():
    text = (SRC / "revg-sprite-data.inc").read_text(encoding="utf-8")
    ids = {n: int(v, 16) for n, v in re.findall(r"^(rf_\w+) = \$([0-9A-F]+)", text, re.M)}
    pal = read_bytes(re.search(r"\.macro revg_spr_palette_bytes(.*?)\.endmacro", text, re.S)[1])
    tile_bank = int(re.search(r"^revg_spr_tile_bank = (\d+)", text, re.M)[1])
    meta_bank = int(re.search(r"^revg_spr_meta_bank = (\d+)", text, re.M)[1])
    # The built ROM holds the same tables without having to parse the bank macros.
    rom = (SRC.parent / "build" / "vrc7a-test-512k.nes").read_bytes()[16:]
    return ids, [pal[i:i + 4] for i in range(0, 16, 4)], rom, tile_bank, meta_bank


def pose_pieces(name, data):
    """The record's pieces: (row 0-3, column 0-7, {(y, x): colour}) in body pixels."""
    ids, palettes, rom, tile_bank, meta_bank = data
    at = (meta_bank + (ids[name] >> 13)) * 0x2000 + (ids[name] & 0x1FFF)
    pieces = []
    for i in range(rom[at + 3]):
        top, left, tile, attr = rom[at + 4 + 4 * i:at + 8 + 4 * i]
        top = (top ^ 0x80) - 0x80 + 32
        left = (left ^ 0x80) - 0x80 + 32
        assert top % 16 == 0 and left % 8 == 0 and 0 <= top < 64 and 0 <= left < 64, name
        src = tile_bank * 0x2000 + (tile | (attr >> 2 & 7) << 8) * 32
        pixels = {}
        for y in range(16):
            row = src + (y & 7) + (16 if y > 7 else 0)
            for x in range(8):
                v = (rom[row] >> (7 - x) & 1) | (rom[row + 8] >> (7 - x) & 1) << 1
                if v:
                    px = 7 - x if attr & 0x40 else x
                    py = 15 - y if attr & 0x80 else y
                    pixels[top + py, left + px] = palettes[attr & 3][v]
        pieces.append((top // 16, left // 8, pixels))
    return pieces


def build_set(pieces, offset):
    """offset: body X of the first 16 px screen block that starts inside the body."""
    body = {}
    for _, _, px in pieces:
        body.update(px)
    masks, drop, blocks = [], set(), []
    for row in range(4):
        best = None
        for mask in range(16):
            xs = [offset + 16 * k for k in range(4) if mask >> k & 1]
            if any(x + 16 > 64 for x in xs):
                continue
            if any(sum((row * 16 + y, x + i) not in body for y in range(16) for i in range(16))
                   > TOLERANCE for x in xs):
                continue
            cover = {x + i for x in xs for i in range(16)}
            gone = {i for i, (r, _, px) in enumerate(pieces) if r == row and
                    sum(x not in cover or c not in BG_PALETTE for (_, x), c in px.items())
                    <= TOLERANCE // 2}
            key = (-len(gone), len(xs))
            if best is None or key < best[0]:
                best = (key, mask, gone, xs)
        _, mask, gone, xs = best
        masks.append(mask)
        drop |= gone
        blocks += [(row, x) for x in xs]
        # The blocks at the body's two ends must stay throne: the window only redraws
        # the five blocks from the one the body starts in.
        assert not (offset == 0 and mask & 1) and not (offset == 0 and mask & 8), "edge block"
    data = []
    for row, left in blocks:
        for ty, tx in ((0, 0), (0, 8), (8, 0), (8, 8)):
            planes = [[], []]
            for y in range(8):
                bits = [0, 0]
                for x in range(8):
                    c = body.get((row * 16 + ty + y, left + tx + x), 0x0F)
                    v = BG_PALETTE.index(NEAREST.get(c, c))
                    bits[0] |= (v & 1) << (7 - x)
                    bits[1] |= (v >> 1) << (7 - x)
                planes[0].append(bits[0])
                planes[1].append(bits[1])
            data += planes[0] + planes[1]
    return masks, drop, len(blocks), data


def patch_throne():
    """Free background palette 3 and return the throne's rows 16-23 and attributes."""
    path = SRC / "revg-section6-bg.inc"
    text = path.read_text(encoding="utf-8")
    first = int(re.search(r"^revg7_bg_first_slot = \$(\w+)", text, re.M)[1], 16)

    def label(name):
        m = re.search(rf"^{name}:\n((?:    \.byte .*\n)+)", text, re.M)
        return m, read_bytes(m[1])

    def replace(name, values, width):
        nonlocal text
        m, _ = label(name)
        lines = "".join("    .byte " + ", ".join(f"${v:02X}" for v in values[i:i + width]) + "\n"
                        for i in range(0, len(values), width))
        text = text[:m.start(1)] + lines + text[m.end(1):]

    palette = label("revg7_bg_palette")[1]
    replace("revg7_bg_palette", palette[:12] + BG_PALETTE, 16)
    for r in range(7):
        row = label(f"revg7_bg_attr_row{r}")[1]
        fixed = [sum((1 if v >> s & 3 == 3 else v >> s & 3) << s for s in (0, 2, 4, 6)) for v in row]
        if fixed != row:
            replace(f"revg7_bg_attr_row{r}", fixed, 8)
    patterns = label("revg7_bg_patterns")[1]
    for tile in (0x8C, 0x8D):
        at = (tile - first) * 16
        for y in range(8):          # colour 3 -> colour 1
            patterns[at + 8 + y] &= ~patterns[at + y] & 0xFF
    replace("revg7_bg_patterns", patterns, 32)
    path.write_text(text, encoding="utf-8", newline="\n")

    corner = {k: label(f"revg7_bg_mt_{k}")[1] for k in ("tl", "tr", "bl", "br")}
    rows = []
    for r in range(6, 10):          # map row 2 is screen row 4: rows 16-23 are map rows 6-9
        cells = label(f"revg7_bg_map_row{r}")[1]
        rows.append([v for c in cells for v in (corner["tl"][c], corner["tr"][c])])
        rows.append([v for c in cells for v in (corner["bl"][c], corner["br"][c])])
    return rows, text


def main():
    data = load_sprites()
    sets = []
    for names in POSES:
        pieces = pose_pieces(names[0], data)
        for other in names[1:]:
            assert pose_pieces(other, data) == pieces, f"{other} differs from {names[0]}"
        for mirror in (0, 1):
            turned = [(r, 7 - c, {(y, 63 - x): v for (y, x), v in px.items()})
                      for r, c, px in pieces] if mirror else pieces
            for offset in range(16):
                sets.append(build_set(turned, offset))
    assert max(s[2] for s in sets) <= MAX_BLOCKS, "a set does not fit a buffer"
    rows, _ = patch_throne()

    out = ["; Generated by tools/convert-astaroth-bg.py: Astaroth's middle as background (Stage 7).",
           f"; {len(sets)} sets (3 poses x 2 facings x 16 offsets), up to {max(s[2] for s in sets)} blocks each.",
           f"s7b_first_tile = ${FIRST_TILE:02X}",
           f"s7b_buffer_tiles = {MAX_BLOCKS * 4}", "",
           "; A set: which of the four 16 px blocks from the first whole one are background, for",
           "; body rows 0-1 and 2-3 (4 bits each), the block count, the sprite pieces they",
           "; replace (bit 0 of the first byte: piece 0), then 4 tiles per block."]
    left = {k: v[1] for k, v in ROOM.items()}
    total = 0
    for i, (masks, drop, count, tiles) in enumerate(sets):
        body = [masks[0] | masks[1] << 4, masks[2] | masks[3] << 4, count]
        body += [sum((8 * b + n in drop) << n for n in range(8)) for b in range(4)] + tiles
        segment = next((k for k in left if left[k] >= len(body)), None)
        assert segment, "no room left for the sets"
        left[segment] -= len(body)
        total += len(body)
        out += [f'.segment "{segment}"', f"s7b_set_{i}:"]
        out += ["    .byte " + ", ".join(f"${v:02X}" for v in body[j:j + 32]) for j in range(0, len(body), 32)]
        sets[i] = ROOM[segment][0]
    out += ['.segment "BANK7"', "; Sets are read through the $8000 window, wherever their bank is linked.", "s7b_set_bank:"]
    out += ["    .byte " + ", ".join(str(b) for b in sets[j:j + 16]) for j in range(0, len(sets), 16)]
    for part, op in (("lo", "<"), ("hi", ">")):
        out.append(f"s7b_set_{part}:")
        out += ["    .byte " + ", ".join(f"{op}((s7b_set_{n} & $1FFF) | $8000)" for n in range(j, j + 8))
                for j in range(0, len(sets), 8)]
    out.append("s7b_throne:                     ; name table rows 16-23")
    out += ["    .byte " + ", ".join(f"${v:02X}" for v in r) for r in rows]
    (SRC / "revg-astaroth-bg.inc").write_text("\n".join(out) + "\n", encoding="utf-8", newline="\n")
    print(f"{len(sets)} sets, {total} bytes; left {left}")


if __name__ == "__main__":
    sys.exit(main())
