#!/usr/bin/env python3
"""Convert the Revision G songs to VRC7 sequence data (src/arcade-music-data.inc).

The songs come from the Z80 sound ROM (gg2.bin in reference/makaimurg.zip), played by
the driver model in tools/mame/decode-revg-sound.py, which writes the same YM2203
registers as MAME tick by tick (docs/revision-g-sound-rom-map.md). The arcade songs
use the six FM channels only (the SSG plays the effects), and the VRC7 has six FM
channels too, so each arcade channel becomes one VRC7 channel:

- Key-ons, key-offs and pitches are read from the register writes, at 240 Hz, and
  rounded to 60 Hz frames. A key-on while the key is already on does not restart
  the envelope on the YM2203, so it becomes a legato pitch change.
- A looping song repeats from the first event its channels jump back to ($7F), so
  the loop is the arcade's own. A song sent after a jingle on a higher layer starts
  when the jingle ends, as the Z80 holds the lower layer until then.
- The arcade voices are four-operator OPN voices. The most used voice of a song
  becomes the VRC7 custom patch (carrier and its strongest modulator, with the
  OPN rates halved to the OPLL's 4-bit rates); the others take the closest built-in
  VRC7 patch, transposed by octaves when its carrier multiplier differs. A jingle
  layered over a song has its own custom patch, loaded when it starts and again when
  the song under it takes over.
- The arcade songs have no drums, so neither do these.

The tables go in the driver's bank 8; each song's streams go in one of the data banks,
which the driver maps at $8000 while it plays.

Sequence commands, one stream per FM channel:
  $00 dd       key off, then wait dd frames
  $01-$5F dd   key on note n (MIDI n - 1), then wait dd frames
  $60 dd       wait dd frames
  $61 nn dd    change the pitch to note nn without a new attack, then wait dd frames
  $62 ii       set the instrument and volume ($30+ch) and read the next command
  $63 pp       load custom patch pp into $00-$07 and read the next command
  $FE          end of this channel
  $FF lo hi    jump
"""

import argparse
import hashlib
import importlib.util
import math
from pathlib import Path
from zipfile import ZipFile

GG2_SHA1 = "7ef9ec5c2072e21c787a6bbf700033f50c759c1d"
TICKS_PER_FRAME = 4
NOTE_BASE = -1                 # note byte n is MIDI n - 1 (the songs use MIDI 0-86)
NOTE_MAX = 0x5F
VRC7_HZ = 3579545.0 / 72.0
OPN_FM_HZ = 1500000.0 / 72.0 / 2.0   # 1.5 MHz, prescaler 1/3: f = fnum * this / 2^(20 - block)
MAX_TICKS = 240 * 600
DATA_BANKS = (9, 5, 10, 17)    # $8000 banks for the song streams (src/vrc7a-512k.cfg)
# Bank 10 already holds arcade-gfx-data.inc + tag; Bank 17 starts with arcade-stage6.inc
# (its stage header must stay at $8000, so this file is included after it).
BANK_RESERVED = {9: 1, 5: 1, 10: 0x0AC1, 17: 0x0700}

# (name, sound commands as (tick, command), looping). The order is the song id - 1
# (src/sound-driver.inc).
# The opening demo starts with $36 on 1P START (Arthur & Princess in the graveyard),
# then sends $3C (thunder), $3D (Satan appears), and $3A (kidnapping) at 125, 189, and
# 322 frames (measured with tools/mame/log-revg-sound.lua; total 516 frames).
SONGS = [
    ("title", [(0, 0x36), (125 * 4, 0x3C), (189 * 4, 0x3D), (322 * 4, 0x3A)], False),   # opening demo
    ("stage", [(0, 0x2B)], True),                 # sections 0-1 (graveyard and forest)
    ("boss", [(0, 0x2D)], True),                  # sections 0-1 boss pages
    ("clear", [(0, 0x3B)], False),                # stage clear cadence ($7361)
    ("gameover", [(0, 0x2F)], False),
    ("stage3", [(0, 0x33)], True),                # sections 2-3
    ("stage5", [(0, 0x29)], True),                # sections 4-5
    ("miss", [(0, 0x31)], False),                 # Arthur dies with lives left
    ("key", [(0, 0x3E)], False),                  # key appearance fanfare ($7409)
    ("name_entry", [(0, 0x26)], True),            # high-score name entry theme ($26)
    ("map", [(0, 0x30)], False),                  # Makai progression map / start jingle ($30)
    ("ending", [(0, 0x32)], False),               # Loop 2 true ending theme ($32, 21s)
    ("loop1_end", [(0, 0x1C)], False),            # Loop 1 illusion ending jingle ($1C, 4.6s)
    ("boss34", [(0, 0x34)], True),                # sections 2-3 boss pages
    ("boss56", [(0, 0x2E)], True),                # sections 4-5 boss pages
    ("stage7", [(0, 0x2A)], True),                # section 6 (the last boss room)
]

# Built-in patch, volume and transpose per (song, voice) for the later boss songs, set
# by comparing octave-band levels with MAME recordings of the arcade commands.
BUILTIN_OVERRIDES = {
    ("boss34", 9): (7, 3, 0),
    ("boss56", 8): (7, 2, 12),         # preset 7 sounds an octave low
    ("boss56", 13): (5, 2, 0),
    ("stage7", 8): (7, 3, 12),
    ("stage7", 24): (1, 3, 12),
}
# Custom (lead) patch volume per song, from the same comparison.
LEAD_VOLUME = {"boss34": 2, "stage7": 3}
# Brighter custom lead per song: modulator level steps removed and feedback.
LEAD_BRIGHTEN = {"stage7": (8, 7), "boss34": (-4, None)}
# Extra transposition per (song, channel), from MAME recordings of each channel alone.
# $2A's lead (voice 13) plays on channels 1 and 5; only channel 1 sounds an octave up.
CHANNEL_TRANSPOSE = {("stage7", 1): 12}

# The VRC7 built-in patches (the 2019 die dump, as in Mesen's MesenCore.dll).
VRC7_PATCHES = [
    None,
    bytes.fromhex("03210506e8814227"), bytes.fromhex("1341140dd8f62312"),
    bytes.fromhex("11110808fab22012"), bytes.fromhex("31610c07a8646127"),
    bytes.fromhex("32211e06e1760128"), bytes.fromhex("02010600a3e2f4f4"),
    bytes.fromhex("21611d0782811107"), bytes.fromhex("23212217a2720117"),
    bytes.fromhex("3511250040737201"), bytes.fromhex("b5010f0fa8a55102"),
    bytes.fromhex("17c12407f8f82212"), bytes.fromhex("7123110665741816"),
    bytes.fromhex("0102d305c9950302"), bytes.fromhex("61630c0094c033f6"),
    bytes.fromhex("21720d00c1d55606"),
]
OPLL_MUL = [0.5, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 10, 12, 12, 15, 15]
OPN_MUL = [0.5] + list(range(1, 16))

# OPN operator order in the registers ($30, $34, $38, $3C) is S1, S3, S2, S4.
S1, S3, S2, S4 = 0, 1, 2, 3
# The operators that modulate S4 directly, for each OPN algorithm.
S4_MODULATORS = {0: [S3], 1: [S3], 2: [S1, S3], 3: [S2, S3], 4: [S3], 5: [S1], 6: [], 7: []}
# What feeds each of those modulators (for an estimate of the extra brightness).
UPSTREAM = {0: {S3: [S2]}, 1: {S3: [S1, S2]}, 2: {S3: [S2]}, 3: {S2: [S1]}, 4: {S3: []}, 5: {}}


def load_decoder():
    path = Path(__file__).resolve().parent / "mame" / "decode-revg-sound.py"
    spec = importlib.util.spec_from_file_location("decode_revg_sound", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


# --- voices ---------------------------------------------------------------------

class OpnVoice:
    def __init__(self, data):
        self.ops = []
        for i in range(4):
            dt_mul, tl, ks_ar, dr, sr, sl_rr = (data[r * 4 + i] for r in range(6))
            self.ops.append({
                "mul": dt_mul & 15, "tl": tl & 0x7F, "ks": ks_ar >> 6, "ar": ks_ar & 0x1F,
                "dr": dr & 0x1F, "sr": sr & 0x1F, "sl": sl_rr >> 4, "rr": sl_rr & 15,
            })
        self.fb = data[24] >> 3 & 7
        self.alg = data[24] & 7


def nearest_opll_mul(value):
    return min(range(16), key=lambda i: (abs(math.log2(OPLL_MUL[i] / value)), i))


def opll_operator(op, sustained):
    """(byte $00/$01, AR/DR, SL/RR) of one OPLL operator from an OPN operator."""
    ar = min(15, round(op["ar"] / 2))
    # On OPLL, AR 8-10 takes several frames to reach peak volume, which swallows short
    # 2-frame staccato notes (such as the opening kidnapping arpeggio $3A, voice 8).
    if op["ar"] >= 16:
        ar = max(13, ar)
    dr = min(15, round(op["dr"] / 2))
    rr = op["rr"]
    if not sustained:
        # A percussive OPLL envelope decays with RR after the decay; the OPN decays with
        # its sustain rate SR (twice the OPLL step) and releases with RR.
        rr = max(rr, min(15, round(op["sr"] / 2)))
    flags = (0x20 if sustained else 0) | (0x10 if op["ks"] >= 2 else 0) | nearest_opll_mul(OPN_MUL[op["mul"]])
    return flags, ar << 4 | dr, op["sl"] << 4 | rr


def convert_voice(voice, harmonic=False):
    """An OPLL custom patch (8 bytes) and the VRC7 volume for an OPN voice.

    harmonic: for a custom patch, put a modulator below the carrier on a whole multiple."""
    car = voice.ops[S4]
    mods = S4_MODULATORS[voice.alg]
    sustained = car["sr"] == 0
    if mods:
        mod_index = min(mods, key=lambda i: voice.ops[i]["tl"])
        mod = voice.ops[mod_index]
        tl = mod["tl"]
        # A second modulator within 6 dB adds about 3 dB of modulation.
        others = [voice.ops[i]["tl"] for i in mods if i != mod_index]
        if others and min(others) - tl <= 8:
            tl -= 4
        if mod_index == S1:
            # The OPLL's feedback 7 turns to noise on held notes: 6 at most.
            fb = min(6, voice.fb)
        else:
            # Operators further up the chain make the modulator richer: stand in feedback.
            up = [voice.ops[i]["tl"] for i in UPSTREAM.get(voice.alg, {}).get(mod_index, [])]
            level = min(up, default=127)
            fb = 4 if level <= 30 else 2 if level <= 45 else 0
            # A modulator that is itself strongly modulated puts far more harmonics into
            # the carrier than its TL alone says; without this the melody voice 6 (alg 0,
            # S2 at TL 41 driven by S3 at TL 23) came out a near sine wave, buried under
            # the bass.
            if level <= 45:
                tl -= (46 - level) // 2
            # The arcade lead (voice 6 and 29: S2 x5 into S3 x0.5 into S4 x2) is a buzzing,
            # gritty tone at D5 and up; a two-operator copy only gets that with the
            # modulator well up and fed back on itself (heard as the lead going missing).
            if level <= 45 and voice.alg == 0:
                tl -= 6
                fb = 6
        tl = max(0, min(63, tl))
    else:
        mod, tl, fb = dict(car, tl=63), 63, 0
    # A modulator below the carrier (the lead voice 6: S3 x0.5 into S4 x2) puts the
    # spectrum on a grid of its own frequency. The arcade modulates lightly, so the
    # carrier's pitch is heard; the OPLL copy, driven far harder (above), was heard two
    # octaves down, with the band above 800 Hz 6-10 dB short of MAME's. When an upstream
    # operator has a high multiplier (e.g. voice 6 / 29 S2 x5), place the modulator an
    # octave above the carrier (2 * car_mul) so the bright high-octave harmonic cuts
    # through on VRC7; otherwise take the nearest whole multiple of the carrier.
    ratio = OPN_MUL[mod["mul"]] / OPN_MUL[car["mul"]]
    if harmonic and ratio < 1:
        up_muls = [OPN_MUL[voice.ops[i]["mul"]] for i in UPSTREAM.get(voice.alg, {}).get(mod_index, [])]
        target_mul = OPN_MUL[car["mul"]] * (2 if max(up_muls, default=0) >= 4 else max(1, round(ratio)))
        if target_mul in OPN_MUL:
            mod = dict(mod, mul=OPN_MUL.index(target_mul))
            if target_mul == OPN_MUL[car["mul"]] * 2:
                tl = max(0, min(63, tl + 4))
                fb = min(fb, 5)
    mf, mad, msr = opll_operator(mod, mod["sr"] == 0)
    cf, cad, csr = opll_operator(car, sustained)
    patch = bytes([mf, cf, tl, fb, mad, cad, msr, csr])
    carriers = [car["tl"]] + [voice.ops[i]["tl"] for i in {4: [S2], 5: [S2, S3], 6: [S2, S3], 7: [S1, S2, S3]}.get(voice.alg, [])]
    volume = min(15, round(min(carriers) * 0.75 / 3))
    return patch, volume


def patch_fields(patch):
    m, c = patch[0], patch[1]
    return {
        "mod_mul": OPLL_MUL[m & 15], "car_mul": OPLL_MUL[c & 15],
        "mod_eg": m >> 5 & 1, "car_eg": c >> 5 & 1,
        "tl": patch[2] & 63, "fb": patch[3] & 7,
        "mod_ar": patch[4] >> 4, "mod_dr": patch[4] & 15,
        "car_ar": patch[5] >> 4, "car_dr": patch[5] & 15,
        "mod_sl": patch[6] >> 4, "mod_rr": patch[6] & 15,
        "car_sl": patch[7] >> 4, "car_rr": patch[7] & 15,
    }


def nearest_builtin(patch):
    """(built-in patch number, transpose in semitones) closest to an OPLL patch."""
    want = patch_fields(patch)
    best = None
    for number in range(1, 16):
        have = patch_fields(VRC7_PATCHES[number])
        cost = 6 * abs(math.log2((want["mod_mul"] / want["car_mul"]) / (have["mod_mul"] / have["car_mul"])))
        cost += 4 * (want["car_eg"] != have["car_eg"])
        cost += abs(want["tl"] - have["tl"]) / 8 + abs(want["fb"] - have["fb"]) / 2
        for key in ("car_ar", "car_dr", "car_sl", "car_rr"):
            cost += abs(want[key] - have[key]) / 4
        for key in ("mod_ar", "mod_dr", "mod_sl"):
            cost += abs(want[key] - have[key]) / 8
        octave = round(math.log2(want["car_mul"] / have["car_mul"]))
        cost += 0.5 * abs(math.log2(want["car_mul"] / have["car_mul"]) - octave) * 12
        if best is None or cost < best[0]:
            best = (cost, number, 12 * octave)
    return best[1], best[2]


# --- playing the songs -------------------------------------------------------------

def opn_midi(block, fnum):
    if fnum == 0:
        return None
    freq = fnum * OPN_FM_HZ / (1 << (20 - block))
    return round(69 + 12 * math.log2(freq / 440))


def play(decoder, rom, commands, looping):
    """Per channel: events [(tick, kind, midi, voice, layer)] and its loop (start, end tick)."""

    class Recorder(decoder.Driver):
        def __init__(self, data):
            super().__init__(data)
            self.t = 0
            self.jumps = []
            self.first_fetch = {}

        def s16(self, ix, high, low, value):
            if (high, low) == (0x0C, 0x0D) and value != self.g16(ix, 0x0C, 0x0D) + 1:
                self.jumps.append((self.t, ix, value))
            super().s16(ix, high, low, value)

        def fetch(self, ix):
            self.first_fetch.setdefault((ix, self.g16(ix, 0x0C, 0x0D)), self.t)
            return super().fetch(ix)

    targets = decoder.command_targets(rom)
    driver = Recorder(rom)
    keyed = [False] * 6
    pitch_hi, pitch_lo = [0] * 6, [0] * 6
    events = [[] for _ in range(6)]
    pending_off = [None] * 6
    latch = 0
    schedule = dict(commands)
    last_slot = targets[commands[-1][1]][1]
    loop = None
    end = None
    for t in range(MAX_TICKS):
        driver.t = t
        latch = schedule.get(t, latch)
        driver.writes = []
        driver.tick(latch)
        actions = [[] for _ in range(6)]
        for chip, register, value in driver.writes:
            if register == 0x28:
                c = value & 3
                if c < 3:
                    actions[chip * 3 + c].append("on" if value >> 4 else "off")
            elif 0xA4 <= register <= 0xA6:
                pitch_hi[chip * 3 + register - 0xA4] = value
            elif 0xA0 <= register <= 0xA2:
                pitch_lo[chip * 3 + register - 0xA0] = value
        layer = next((ix for ix in decoder.SONG_LAYERS if driver.g(ix, 0)), None)
        for ch in range(6):
            if pending_off[ch] == t:
                pending_off[ch] = None
                if keyed[ch]:
                    keyed[ch] = False
                    events[ch].append((t, "off", events[ch][-1][2], events[ch][-1][3], events[ch][-1][4]))
            kind = None
            pluck = False
            for action in actions[ch]:
                if action == "off":
                    if kind == "attack":
                        # Keyed on and off in the same tick ($34's first channel): the
                        # YM2203 still starts the note, which then rings out on its
                        # release. Hold the key for one frame instead.
                        pluck = True
                        continue
                    if keyed[ch]:
                        kind = "off"
                    keyed[ch] = False
                elif keyed[ch] and kind != "attack":
                    kind = "legato"
                else:
                    kind = "attack"
                    keyed[ch] = True
            if kind is None:
                continue
            midi = opn_midi(pitch_hi[ch] >> 3 & 7, (pitch_hi[ch] & 7) << 8 | pitch_lo[ch])
            voice = driver.g((layer or last_slot) + ch * 0x20, 0x11)
            if kind == "legato" and events[ch] and events[ch][-1][2] == midi:
                continue
            events[ch].append((t, kind, midi, voice, layer or last_slot))
            if pluck:
                pending_off[ch] = t + TICKS_PER_FRAME
        if looping:
            # Each channel loops from the first event it jumps back to; stop when all have.
            loops = []
            for ch in range(6):
                ix = last_slot + ch * 0x20
                jumps = [(jt, target) for jt, jix, target in driver.jumps if jix == ix]
                if jumps:
                    loops.append((driver.first_fetch[(ix, jumps[0][1])], jumps[0][0]))
                elif driver.g(ix, 0) == 0 and t > 1:
                    loops.append(None)       # this channel ended
                else:
                    break
            else:
                loop = loops
                break
        if not looping and layer is None and t > commands[-1][0]:
            end = t
            break
    else:
        raise SystemExit(f"commands {commands}: no loop or end in {MAX_TICKS} ticks")
    if looping:
        # Each channel loops on its own, as in the arcade ($2E has 4608- and 4176-tick loops).
        spans = {stop - start for start, stop in filter(None, loop)}
        if any(span % TICKS_PER_FRAME for span in spans):
            raise SystemExit(f"commands {commands}: the loop is not a whole number of frames")
        return events, loop
    return events, [(None, end + 2 * TICKS_PER_FRAME)] * 6


# --- encoding ----------------------------------------------------------------------

def frame_of(tick, origin):
    return (tick - origin + TICKS_PER_FRAME // 2) // TICKS_PER_FRAME


def encode_channel(events, instruments, start, stop, origin, marks, *, short_note_volume=None):
    """Bytes of one channel's events in [start, stop), frames counted from origin.

    instruments maps (layer, voice) to (patch number, volume, transpose); marks maps a
    tick to the custom patch to load there ($63). short_note_volume overrides the
    attenuation for attacks held for at most two frames."""
    timeline = []
    for tick, kind, midi, voice, layer in events:
        if start <= tick < stop:
            timeline.append((frame_of(tick, origin), kind, midi, (layer, voice)))
    first = frame_of(start, origin)
    last = frame_of(stop, origin)
    loads = {frame_of(tick, origin): index for tick, index in marks.items() if start <= tick < stop}
    # Two events in one frame: the later one wins, but a note that would vanish under
    # its own key-off moves the key-off a frame later.
    merged = []
    for frame, kind, midi, key in timeline:
        if merged and merged[-1][0] >= frame:
            previous = merged[-1]
            if kind == "off" and previous[1] in ("attack", "legato"):
                frame = previous[0] + 1
            else:
                merged.pop()
                frame = max(frame, merged[-1][0] + 1) if merged else frame
        merged.append((frame, kind, midi, key))
    if merged and merged[-1][0] >= last:
        raise SystemExit("an event lands on the loop end")
    data = []

    def load_at(frame):
        if frame in loads:
            data.extend([0x63, loads.pop(frame)])

    def emit(frame, length, command, argument=None):
        """command at frame and the wait until frame + length, split at 255 frames and
        where a patch load falls inside it."""
        load_at(frame)
        points = [frame] + sorted(f for f in loads if frame < f < frame + length) + [frame + length]
        for i in range(len(points) - 1):
            if i:
                load_at(points[i])
            span = points[i + 1] - points[i]
            head = i == 0
            while True:
                step = min(span, 255)
                if head:
                    data.append(command)
                    if argument is not None:
                        data.append(argument)
                    head = False
                else:
                    data.append(0x60)
                data.append(max(step, 1))
                span -= step
                if span <= 0:
                    break

    if not merged or merged[0][0] > first:
        emit(first, (merged[0][0] if merged else last) - first, 0x60)
    current = None
    for i, (frame, kind, midi, key) in enumerate(merged):
        length = (merged[i + 1][0] if i + 1 < len(merged) else last) - frame
        if kind == "off":
            emit(frame, length, 0x00)
            continue
        number, volume, transpose = instruments[key]
        if short_note_volume is not None and kind == "attack" and length <= 2:
            volume = short_note_volume
        register = number << 4 | volume
        if register != current:
            load_at(frame)
            data.extend([0x62, register])
            current = register
        note = midi + transpose - NOTE_BASE
        if not 1 <= note <= NOTE_MAX:
            raise SystemExit(f"note {midi} (+{transpose}) out of range")
        if kind == "attack":
            emit(frame, length, note)
        else:
            emit(frame, length, 0x61, note)
    return data


def vrc7_pitch(midi):
    freq = 440.0 * 2 ** ((midi - 69) / 12)
    best = None
    for block in range(8):
        fnum = round(freq * (1 << (19 - block)) / VRC7_HZ)
        if 1 <= fnum <= 511:
            error = abs(fnum * VRC7_HZ / (1 << (19 - block)) - freq)
            if best is None or error < best[0]:
                best = (error, block, fnum)
    return best[1], best[2]


def format_bytes(values, indent="    "):
    return [indent + ".byte " + ", ".join(f"${v:02x}" for v in values[i:i + 16])
            for i in range(0, len(values), 16)]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("output", type=Path, nargs="?", default=Path("src/arcade-music-data.inc"))
    parser.add_argument("--rom", type=Path, default=Path("reference/makaimurg.zip"))
    args = parser.parse_args()

    decoder = load_decoder()
    with ZipFile(args.rom) as rom_zip:
        rom = rom_zip.read("gg2.bin")
    if hashlib.sha1(rom).hexdigest() != GG2_SHA1:
        raise SystemExit("gg2.bin does not match MAME's makaimurg manifest")

    lines = [
        "; Generated by tools/convert-revg-music.py from the Revision G sound ROM (gg2.bin).",
        "; Songs: " + ", ".join(f"{i + 1} {name} ({' then '.join(f'${c:02x}' for _, c in cmds)})"
                                for i, (name, cmds, _) in enumerate(SONGS)),
        "",
        '.segment "BANK8"',
        "",
    ]
    lo, hi = [0], [0]
    for note in range(1, NOTE_MAX + 1):
        block, fnum = vrc7_pitch(note + NOTE_BASE)
        lo.append(fnum & 0xFF)
        hi.append(0x10 | block << 1 | fnum >> 8)
    lines += ["arc_fm_fnum_lo:"] + format_bytes(lo) + ["arc_fm_fnum_hi:"] + format_bytes(hi) + [""]

    patches = []          # custom patches, 8 bytes each
    songs = []            # (name, first patch, lines, size)
    for index, (name, commands, looping) in enumerate(SONGS):
        events, loops = play(decoder, rom, commands, looping)
        origin = min((e[0] for ch in events for e in ch), default=0)
        stop = max(s for _, s in filter(None, loops))
        # Each layer (a jingle, the song under it) gets its own custom patch: its most
        # used voice, by sounding ticks.
        use, layer_start = {}, {}
        for ch in events:
            for i, (tick, kind, midi, voice, layer) in enumerate(ch):
                layer_start[layer] = min(layer_start.get(layer, tick), tick)
                if kind != "off":
                    following = ch[i + 1][0] if i + 1 < len(ch) else stop
                    use[(layer, voice)] = use.get((layer, voice), 0) + following - tick
        # The sounding pitch of each voice (the carrier multiplier included), for the
        # balance below.
        pitches = {}
        for ch in events:
            for tick, kind, midi, voice, layer in ch:
                if kind != "off" and midi is not None:
                    pitches.setdefault((layer, voice), []).append(midi)
        instruments, notes, marks, first_patch = {}, [], {}, None
        for layer in sorted(layer_start, key=layer_start.get):
            voices = sorted((v for lay, v in use if lay == layer), key=lambda v: -use[(layer, v)])
            if name == "boss34" and 29 in voices:
                # The bass (voice 9) sounds longest, but the custom patch belongs to the
                # lead, voice 29, as in the other boss and stage songs.
                voices.remove(29)
                voices.insert(0, 29)
            custom = None
            for voice in voices:
                opn = OpnVoice(rom[decoder.VOICES + 32 * voice:decoder.VOICES + 32 * voice + 25])
                patch, volume = convert_voice(opn, harmonic=custom is None)
                # Balance: bass voices (sounding mostly below C3) go 3 dB down. With the
                # lead at its own pitch (harmonic, above) this puts the stage song's
                # octave bands within about 3 dB of a MAME recording from 100 Hz to 3 kHz;
                # the 6 dB cut and 3 dB lift used before were for the lead sounding low.
                heard = sorted(pitches.get((layer, voice), [60]))
                sounding = heard[len(heard) // 2] + 12 * math.log2(OPN_MUL[opn.ops[S4]["mul"]])
                if sounding < 48:
                    volume = min(15, volume + 1)
                elif sounding >= 66:
                    volume = max(0, volume - 1)
                # Headroom & BGM/SFX balance: attenuate VRC7 FM relative to 2A03 APU SEs so
                # weapon throws, hits, damage, and pickups cut cleanly through gameplay BGM
                # (gameplay +5 -> leads at +4 [-12 dB], harmony +5 [-15 dB], bass +6 [-18 dB];
                # title/name_entry +4; short fanfares/jingles +3).
                if name in ("map", "clear", "key", "miss", "gameover", "ending", "loop1_end"):
                    atten = 3
                elif name in ("title", "name_entry"):
                    atten = 4
                else:
                    atten = 5
                volume = min(15, volume + atten)
                if custom is None:
                    if name == "title" and voice == 8:
                        # The kidnapping arpeggios and held countermelody share this voice.
                        # Double both operator frequencies to match the heard pitch. Feedback
                        # and a half-sine carrier bring out the upper harmonics of the short notes.
                        patch = bytes.fromhex("32 22 16 16 f3 f2 25 03")
                        volume = 3
                    # Ensure gameplay lead custom patches have crisp attack & rich modulation
                    # so leads cut cleanly through the bass/harmony on VRC7.
                    if name in ("stage", "boss", "stage3", "stage5", "boss34", "boss56", "stage7", "clear", "key"):
                        patch = bytes([
                            patch[0],
                            patch[1],
                            max(0, (patch[2] & 63) - 3) | (patch[2] & 0xC0),
                            patch[3],
                            (max(13, patch[4] >> 4) << 4) | (patch[4] & 15),
                            (max(14, patch[5] >> 4) << 4) | (patch[5] & 15),
                            patch[6],
                            patch[7],
                        ])
                        volume = max(0, volume - 1)
                    if name in ("stage", "boss", "stage3", "stage5", "boss34", "boss56") and voice in (6, 29):
                        # A 5:2 ratio and half-sine carrier recover both even and odd harmonics.
                        mod_multiplier, mod_level, feedback_and_waveform = 5, 23, 0x10 | 2
                        if name == "stage":
                            # Soften the upper harmonics as the Stage 1/2 notes hold.
                            mod_envelope = (patch[4] & 0xF0) | 4
                            patch = patch[:4] + bytes((mod_envelope,)) + patch[5:]
                        elif name in ("boss", "boss34", "boss56"):
                            # Voice 29 is the $2D boss lead too.
                            # The boss stabs need more lower harmonics and less treble.
                            mod_multiplier, mod_level, feedback_and_waveform = 4, 20, 0x10 | 4
                        if name in ("boss", "boss34", "boss56", "stage5"):
                            volume = max(0, volume - 1)
                        mod_flags = (patch[0] & 0xF0) | mod_multiplier
                        patch = bytes((mod_flags, patch[1], mod_level, feedback_and_waveform)) + patch[4:]
                    if name in ("map", "loop1_end") and voice == 11:
                        # All five chord parts share this voice. A 4x carrier puts
                        # the strongest partial at the arcade pitch. The half-sine
                        # modulator adds upper partials, and the carrier's release
                        # sustains the final chord under the roll.
                        patch = bytes.fromhex("24 24 0e 4c c4 e2 05 14")
                        volume = 2
                    if name == "ending" and voice == 8:
                        # Section A harp/harpsichord arpeggio (frames 0-570.5): 1x carrier
                        # with 2x modulator, half-sine carrier for upper overtones (OPN S2 7x),
                        # FB=6 body, AR=15 for crisp 1F staccato attacks, and ringing release.
                        patch = bytes.fromhex("32 21 12 16 f4 f3 35 14")
                        volume = 3
                    volume = LEAD_VOLUME.get(name, volume)
                    if name in LEAD_BRIGHTEN:
                        steps, feedback = LEAD_BRIGHTEN[name]
                        level = min(63, max(0, (patch[2] & 63) - steps)) | (patch[2] & 0xC0)
                        if feedback is None:
                            feedback = patch[3] & 7
                        patch = patch[:2] + bytes((level, (patch[3] & 0xF8) | feedback)) + patch[4:]
                    custom = patch
                    if patch not in patches:
                        patches.append(patch)
                    patch_index = patches.index(patch)
                    if first_patch is None:
                        first_patch = patch_index
                    else:
                        marks[layer_start[layer]] = patch_index
                    instruments[(layer, voice)] = (0, volume, 0)
                    notes.append(f"${layer:04x} voice {voice}: custom {patch_index} vol {volume} pitch {sounding:.0f}")
                elif name == "title" and voice == 31:
                    # Voice 31 ($3C/$3D thunder rumble) is played by APU noise (snd_se_thunder)
                    # in revg-opening.inc at frames 125 and 189; mute the FM rumble substitute.
                    instruments[(layer, voice)] = (15, 15, 0)
                    notes.append(f"${layer:04x} voice {voice}: muted (APU thunder)")
                elif name == "loop1_end" and voice == 13:
                    instruments[(layer, voice)] = (5, 2, 0)
                    notes.append(f"${layer:04x} voice {voice}: built-in 5 +0 vol 2 pitch {sounding:.0f}")
                elif name == "ending" and voice == 17:
                    # Section B lead (frames 574-1218): OPN ALG=4 primary S1(1x,FB=7)->S2(1x)
                    # warm singing body + S3(2x)->S4(1x) chime attack transient. Load a second
                    # custom patch at frame 572 (after Voice 8 ends at 570.5) via $63 pp.
                    sec_b_patch = bytes.fromhex("32 21 15 15 e5 d2 44 15")
                    if sec_b_patch not in patches:
                        patches.append(sec_b_patch)
                    sec_b_idx = patches.index(sec_b_patch)
                    marks[origin + 572 * TICKS_PER_FRAME] = sec_b_idx
                    instruments[(layer, voice)] = (0, 2, 0)
                    notes.append(f"${layer:04x} voice {voice}: custom {sec_b_idx} (f572) vol 2 pitch {sounding:.0f}")
                elif name == "ending" and voice == 19:
                    # Section B countermelody & FM6 bass pedal (starts f553 before patch switch):
                    # Preset 5 (2:1 warm reed/brass, FB=6) keeps warm singing harmonics.
                    instruments[(layer, voice)] = (5, 3, 0)
                    notes.append(f"${layer:04x} voice {voice}: built-in 5 +0 vol 3 pitch {sounding:.0f}")
                elif name == "ending" and voice == 28:
                    # Section B sustaining harmony/bass pad: Preset 7 (1:1 FB=7 warm brass/strings).
                    instruments[(layer, voice)] = (7, 4, 0)
                    notes.append(f"${layer:04x} voice {voice}: built-in 7 +0 vol 4 pitch {sounding:.0f}")
                elif name == "title" and voice == 13:
                    # Preset 5 keeps the low chord's fundamental at the written pitch.
                    # The sound driver lengthens its release for the opening song.
                    instruments[(layer, voice)] = (5, 1, 0)
                    notes.append(f"${layer:04x} voice {voice}: built-in 5 +0 vol 1 pitch {sounding:.0f}")
                elif name == "title" and voice in (5, 18, 1):
                    # Keep the graveyard prelude's organ, bright harmony and bass distinct.
                    inst, v_bal, trans = {5: (8, 3, 0), 18: (15, 5, 12), 1: (14, 4, -12)}[voice]
                    instruments[(layer, voice)] = (inst, v_bal, trans)
                    notes.append(f"${layer:04x} voice {voice}: built-in {inst} {trans:+d} vol {v_bal} pitch {sounding:.0f}")
                elif name in ("stage", "boss", "stage3", "stage5") and voice in (7, 9):
                    # Synth Brass follows the attack and low harmonics of the arcade
                    # bass voices. The driver uses the VRC7 sustain bit at key-off.
                    inst = 7
                    trans = 0
                    v_bal = min(15, volume + 1)
                    if name in ("boss", "stage3", "stage5") and voice == 9:
                        v_bal = 2  # Bring the short bass pulses forward.
                    instruments[(layer, voice)] = (inst, v_bal, trans)
                    notes.append(f"${layer:04x} voice {voice}: built-in {inst} {trans:+d} vol {v_bal} pitch {sounding:.0f}")
                elif name == "boss" and voice == 25:
                    # Reuse the lead patch an octave up for the bright third part.
                    inst, v_bal, trans = 0, 3, 12
                    instruments[(layer, voice)] = (inst, v_bal, trans)
                    notes.append(f"${layer:04x} voice {voice}: custom {patch_index} {trans:+d} vol {v_bal} pitch {sounding:.0f}")
                elif name == "stage" and voice == 20:
                    # The Stage 1/2 countermelody needs more upper harmonics and a longer
                    # release than preset 13. Preset 7 sounds an octave lower at the same
                    # note, so transpose to keep the same register as the old arrangement.
                    inst, v_bal, trans = 7, 4, 12
                    instruments[(layer, voice)] = (inst, v_bal, trans)
                    notes.append(f"${layer:04x} voice {voice}: built-in {inst} {trans:+d} vol {v_bal} pitch {sounding:.0f}")
                elif name == "stage5" and voice == 15:
                    # The late countermelody sits an octave above its note data.
                    # Preset 12 brings out its upper harmonics and holds through the gaps.
                    inst, v_bal, trans = 12, 4, 12
                    instruments[(layer, voice)] = (inst, v_bal, trans)
                    notes.append(f"${layer:04x} voice {voice}: built-in {inst} {trans:+d} vol {v_bal} pitch {sounding:.0f}")
                elif name == "map" and voice == 27:
                    # Keep the roll at the written pitch. The driver uses sustained
                    # key-off to carry this preset through the short retriggers.
                    instruments[(layer, voice)] = (13, 7, 0)
                    notes.append(f"${layer:04x} voice {voice}: built-in 13 +0 vol 7 (roll vol 5) pitch {sounding:.0f}")
                elif name in ("stage", "boss", "stage5") and voice in (15, 20, 25, 27):
                    # Bass Guitar fits these backing voices.
                    trans = -12 if voice == 27 else 0
                    v_bal = min(15, volume + 1)
                    instruments[(layer, voice)] = (13, v_bal, trans)
                    notes.append(f"${layer:04x} voice {voice}: built-in 13 {trans:+d} vol {v_bal} pitch {sounding:.0f}")
                elif (name, voice) in BUILTIN_OVERRIDES:
                    inst, v_bal, trans = BUILTIN_OVERRIDES[(name, voice)]
                    instruments[(layer, voice)] = (inst, v_bal, trans)
                    notes.append(f"${layer:04x} voice {voice}: built-in {inst} {trans:+d} vol {v_bal} pitch {sounding:.0f}")
                else:
                    number, transpose = nearest_builtin(patch)
                    # Avoid transposing low melodic voices (e.g. $3A bass voice 13) below C1
                    # (MIDI 24), where VRC7 drops into sub-audible clicks.
                    while heard and heard[0] + transpose < 24 and heard[-1] + transpose + 12 <= NOTE_MAX + NOTE_BASE:
                        transpose += 12
                    instruments[(layer, voice)] = (number, volume, transpose)
                    notes.append(f"${layer:04x} voice {voice}: built-in {number} {transpose:+d} vol {volume} pitch {sounding:.0f}")
        body = [f"; {index + 1} {name}: " + "; ".join(notes)]
        if looping:
            starts = [frame_of(lp[0], origin) for lp in loops if lp]
            spans = sorted({(s - b) // TICKS_PER_FRAME for b, s in filter(None, loops)})
            body.append(f";   loop {'/'.join(map(str, spans))} frames, from frame {', '.join(map(str, starts))}")
        else:
            body.append(f";   {frame_of(stop, origin)} frames")
        size = 0
        all_instruments = instruments
        for ch in range(6):
            shift = CHANNEL_TRANSPOSE.get((name, ch), 0)
            instruments = {k: (n, v, t + shift) for k, (n, v, t) in all_instruments.items()}
            label = f"arc_{name}_ch{ch}"
            channel_marks = marks if ch == 0 else {}      # the patch loads go in channel 0
            if looping and loops[ch]:
                start, stop = loops[ch]
                intro = encode_channel(events[ch], instruments, origin, start, origin, channel_marks)
                loop = encode_channel(events[ch], instruments, start, stop, origin, channel_marks)
                # The loop starts with the channel's instrument, whatever the intro left.
                first_key = next(((e[4], e[3]) for e in events[ch] if start <= e[0] < stop and e[1] != "off"), None)
                if first_key is not None and 0x62 not in loop[:4]:
                    number, volume, _ = instruments[first_key]
                    loop = [0x62, number << 4 | volume] + loop
                body.append(f"{label}:")
                body += format_bytes(intro)
                body.append(f"{label}_loop:")
                body += format_bytes(loop)
                body.append(f"    .byte $ff, <{label}_loop, >{label}_loop")
                size += len(intro) + len(loop) + 3
            else:
                if loops[ch]:
                    end = loops[ch][1]
                elif events[ch]:
                    end = max(e[0] for e in events[ch]) + TICKS_PER_FRAME
                else:
                    end = origin + TICKS_PER_FRAME
                ch_events = events[ch]
                if name in ("title", "ending"):
                    # Arcade $36/$3A and $32 Section A (Voice 8) use 0.5-1.75F key-on with
                    # long OPN release tails; extend short gates so VRC7 envelopes open
                    # cleanly instead of clicking off before sounding.
                    min_gate = 5 if name == "title" else 4
                    extended = list(ch_events)
                    for ei in range(len(extended) - 1):
                        t_on, kind, midi, v_id, lay = extended[ei]
                        if kind == "off" or v_id == 31:
                            continue
                        if name == "ending" and v_id != 8:
                            continue
                        t_off, k_off, m_off, v_off, l_off = extended[ei + 1]
                        if k_off != "off":
                            continue
                        min_off = t_on + min_gate * TICKS_PER_FRAME
                        next_t = extended[ei + 2][0] - TICKS_PER_FRAME if ei + 2 < len(extended) else end
                        new_off = min(max(t_off, min_off), max(t_off, next_t))
                        if new_off > t_off:
                            extended[ei + 1] = (new_off, k_off, m_off, v_off, l_off)
                    ch_events = extended
                # The shortest notes of the closing map roll need more level
                # because they spend most of their gate in the attack.
                roll_volume = 5 if name == "map" and ch == 5 else None
                data = encode_channel(ch_events, instruments, origin, end, origin, channel_marks,
                                      short_note_volume=roll_volume) + [0xFE]
                body.append(f"{label}:")
                body += format_bytes(data)
                size += len(data)
        songs.append((name, first_patch, body, size))

    # Fill the data banks in song order.
    placement, used = {}, dict(BANK_RESERVED)
    for name, _, _, size in songs:
        bank = next((b for b in DATA_BANKS if used[b] + size <= 0x2000), None)
        if bank is None:
            raise SystemExit(f"{name} ({size} bytes) does not fit the data banks")
        placement[name] = bank
        used[bank] += size

    lines += [f"; The VRC7 custom patches ($00-${len(patches) - 1:02x})."]
    lines += ["arc_patches:"] + [f"    .byte {', '.join(f'${b:02x}' for b in p)}" for p in patches] + [""]
    lines += ["; By song id - 1: the custom patch loaded at the start, the data bank, the streams."]
    lines += ["arc_song_patch:", "    .byte " + ", ".join(str(s[1]) for s in songs)]
    lines += ["arc_song_bank:", "    .byte " + ", ".join(str(placement[s[0]]) for s in songs)]
    lines += ["arc_trk_lo:"] + [f"    .byte {', '.join(f'<arc_{s[0]}_ch{c}' for c in range(6))}" for s in songs]
    lines += ["arc_trk_hi:"] + [f"    .byte {', '.join(f'>arc_{s[0]}_ch{c}' for c in range(6))}" for s in songs]
    for bank in DATA_BANKS:
        lines += ["", f'.segment "BANK{bank}"']
        if bank != 10:
            lines.append(f"    .byte bank_tag_base + {bank}")
        for name, _, body, size in songs:
            if placement[name] == bank:
                lines += [""] + body
    args.output.write_text("\n".join(lines) + "\n", newline="\n")
    print(f"{args.output}: " + ", ".join(f"{s[0]} {s[3]} B in bank {placement[s[0]]}" for s in songs)
          + f"; {len(patches)} custom patches")


if __name__ == "__main__":
    main()
