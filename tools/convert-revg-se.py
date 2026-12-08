#!/usr/bin/env python3
"""Convert Revision G Z80 SSG sound effects to NES APU frame streams (src/revg-se-data.inc).

Simulates each Z80 SE command using tools/mame/decode-revg-sound.py (240 Hz), samples the
YM2203 SSG tone/noise/mixer/volume registers at 60 Hz, and emits compact APU pulse/noise
streams for src/sound-driver.inc (BANK8). Asserts every emitted stream is non-silent.
"""

import argparse
import math
import importlib.util
from pathlib import Path
from zipfile import ZipFile

TICKS_PER_FRAME = 4
# YM2203 master clock = 1.5 MHz, SSG prescaler 1/2 -> 750 kHz / 16 = 46,875 Hz base.
# NES NTSC APU pulse base = 1,789,773 / 16 = 111,860.8125 Hz.
SSG_TO_NES_PERIOD = (1789773.0 / 16.0) / (1500000.0 / 32.0)
MAX_FRAMES = 48
STOMP_BOOST = 0
STOMP_PULSE_BOOST = -6


def load_decoder():
    path = Path(__file__).resolve().parent / "mame" / "decode-revg-sound.py"
    spec = importlib.util.spec_from_file_location("decode_revg_sound", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def load_gg2(zip_path: Path) -> bytes:
    with ZipFile(zip_path) as zf:
        return zf.read("gg2.bin")


def simulate_se(decoder, rom: bytes, cmd: int, max_frames: int = MAX_FRAMES):
    """Run one Z80 SE command and return per-frame SSG state snapshots."""
    drv = decoder.Driver(rom)
    ssg = [[0] * 14, [0] * 14]
    ssg[0][7] = 0x3F
    ssg[1][7] = 0x3F
    frames = []
    started = False
    silent_streak = 0

    for frame in range(max_frames):
        for sub in range(TICKS_PER_FRAME):
            latch = cmd if (frame == 0 and sub == 0) else 0xFF
            drv.writes.clear()
            drv.tick(latch)
            for chip, reg, val in drv.writes:
                if 0 <= reg <= 13 and chip in (0, 1):
                    ssg[chip][reg] = val

        tones = []
        noises = []
        for chip in (0, 1):
            r = ssg[chip]
            mixer = r[7]
            noise_per = r[6] & 0x1F
            for ch in range(3):
                raw_v = r[8 + ch]
                vol = 12 if (raw_v & 0x10) else (raw_v & 0x0F)
                if vol == 0:
                    continue
                tone_en = (mixer & (1 << ch)) == 0
                noise_en = (mixer & (8 << ch)) == 0
                if tone_en:
                    per = r[ch * 2] | ((r[ch * 2 + 1] & 0x0F) << 8)
                    # Ignore Z80 mute-sentinel periods (>= $0E00, e.g. $0FF4 tail on jump).
                    if 0 < per < 0x0E00:
                        tones.append((vol, per))
                if noise_en:
                    noises.append((vol, noise_per))

        if tones or noises:
            started = True
            silent_streak = 0
        elif started:
            silent_streak += 1
            if silent_streak >= 3:
                break

        best_tone = max(tones, key=lambda t: t[0]) if tones else None
        best_noise = max(noises, key=lambda n: n[0]) if noises else None
        frames.append((best_tone, best_noise))

    while frames and frames[-1] == (None, None):
        frames.pop()
    return frames


def to_nes_pulse_period(ssg_period: int) -> int:
    # Fold sub-bass SSG periods (> 858) up one octave so they don't flat-clamp at $07FF.
    while ssg_period > 858:
        ssg_period //= 2
    p = int(round(ssg_period * SSG_TO_NES_PERIOD)) - 1
    return max(8, min(0x7FF, p))


def to_nes_noise_index(ssg_noise: int) -> int:
    return max(0, min(15, int(round(ssg_noise * 15.0 / 31.0))))


# NES noise periods in CPU cycles ($400E index 0-15, NTSC).
NES_NOISE_PERIODS = (4, 8, 16, 32, 64, 96, 128, 160, 202, 254, 380, 508, 762, 1016, 2034, 4068)


def to_nes_noise_index_by_rate(ssg_noise: int) -> int:
    """The NES index whose shift rate is nearest 2 x 46,875 Hz / SSG period, on a log scale.

    The linear mapping above puts small SSG periods at the NES's top indices, far brighter
    than the arcade. The stomp ($0C) uses this one. The factor 2 was measured: against a
    MAME recording of $0C it matched the octave bands better than 1x (1.5 dB mean error
    against 2.0 dB over the 38 frames).
    """
    target = 1789773.0 / (2.0 * 46875.0 / max(1, ssg_noise))
    return min(range(16), key=lambda i: abs(math.log(NES_NOISE_PERIODS[i] / target)))


def encode_pulse_stream(frames, duty_bits: int = 0x80, vol_boost: int = 3):
    out = []
    last_per = 0x100
    peak_vol = 0
    for tone, _ in frames:
        if tone is None:
            out.extend([duty_bits | 0x30, last_per & 0xFF, (last_per >> 8) & 0x07])
        else:
            vol, ssg_per = tone
            vol = min(15, max(1, vol + vol_boost))
            peak_vol = max(peak_vol, vol)
            per = to_nes_pulse_period(ssg_per)
            last_per = per
            out.extend([duty_bits | 0x30 | vol, per & 0xFF, (per >> 8) & 0x07])
    out.append(0xFF)
    return out, peak_vol


def encode_noise_stream(frames, vol_boost: int = 3, synth_from_tone: bool = False,
                        noise_index=to_nes_noise_index):
    out = []
    last_idx = 4
    peak_vol = 0
    for i, (tone, noise) in enumerate(frames):
        if noise is not None:
            vol, ssg_n = noise
            vol = min(15, max(1, vol + vol_boost))
            peak_vol = max(peak_vol, vol)
            idx = noise_index(ssg_n)
            last_idx = idx
            out.extend([0x30 | vol, idx])
        elif synth_from_tone and tone is not None:
            # Impact noise envelope mirroring the tone-only Z80 damage SE (keeps APU Noise active).
            vol = min(15, max(1, tone[0] + 2 - (i // 3)))
            peak_vol = max(peak_vol, vol)
            idx = min(15, 4 + (i // 2))
            last_idx = idx
            out.extend([0x30 | vol, idx])
        else:
            out.extend([0x30, last_idx])
    out.append(0xFF)
    return out, peak_vol


# (label_base, z80_cmd, ch_a, ch_b, max_frames, duty_bits, synth_noise_a)
# Channel codes: 0 = Pulse 1, 1 = Pulse 2, 2 = Noise, 0xFF = none
# The tuned throw/impact/defeat effects live in the sound driver.
# SE 2 (Noise + Pulse 1) and SE 3 (Pulse 1) preserve smoke test channel contracts.
SE_SPECS = [
    ("snd_se_damage", 0x01, 2, 0,    18, 0x80, True),   # Arthur damaged (Noise impact + Pulse 1)
    ("snd_se_key",    0x10, 0, 0xFF, 28, 0x80, False),  # Armor / Key pickup (Pulse 1)
    ("snd_se_pickup", 0x10, 0, 0xFF, 20, 0x80, False),  # Item pickup (Pulse 1)
    ("snd_se_death",  0x0F, 0, 0xFF, 28, 0x80, False),  # Boss defeat / death (Z80 tone-only -> Pulse 1)
    ("snd_se_efire",  0x23, 1, 0xFF, 14, 0x40, False),  # Enemy shot (Z80 tone-only -> Pulse 2)
    ("snd_se_rise",   0x17, 1, 0xFF, 16, 0x80, False),  # Zombie rise (Z80 tone-only -> Pulse 2)
    ("snd_se_stomp",  0x0C, 2, 1,    38, 0x80, False),  # Boss stomp (Noise + octave-folded Pulse 2)
    ("snd_se_jump",   0x04, 1, 0xFF, 12, 0x40, False),  # Arthur jump (Pulse 2, sentinel filtered)
    ("snd_se_land",   0x05, 2, 0xFF,  8, 0x80, False),  # Arthur landing (Noise)
    ("snd_se_ghost",  0x19, 0, 0xFF, 96, 0x80, False),  # Woody Pig / forest ghost emerge (Pulse 1, wavering tone)
    ("snd_se_shot",   0x06, 1, 2,    16, 0x40, False),  # Arthur throw (Pulse 2 + Noise)
    ("snd_se_hit",    0x0D, 2, 0,    32, 0x80, False),  # Weapon strikes an enemy / tombstone (Noise + Pulse 1)
    ("snd_se_kill",   0x1B, 0, 0xFF, 24, 0x80, False),  # Enemy defeated (Pulse 1 falling tone)
    ("snd_se_frog",   0x02, 0, 0xFF, 48, 0x80, False),  # Magician spell turns Arthur into a frog (Pulse 1)
]


# Per-effect overrides: volume boost (APU steps over the SSG volume) and noise mapping.
# The stomp ($0C, every 32 frames while Astaroth, Big Man and Satan walk) is a 49 Hz SSG
# tone gated by noise: in a MAME recording a flat rumble 6.9 dB under the $2A music. The
# default (both channels at 15, linear noise) let the 98 Hz pulse buzz over thin noise.
# These put the NES octave bands within about 2 dB of the arcade and the level at -6 dB.
SE_TUNING = {
    "snd_se_stomp": {"vol_boost": STOMP_BOOST, "pulse_boost": STOMP_PULSE_BOOST,
                     "noise_index": to_nes_noise_index_by_rate},
}


def fmt_bytes(data):
    lines = []
    for i in range(0, len(data), 12):
        chunk = ", ".join(f"${b:02x}" for b in data[i:i + 12])
        lines.append(f"    .byte {chunk}")
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="Output .inc file (e.g. src/revg-se-data.inc)")
    parser.add_argument("--rom", type=Path, default=Path("reference/makaimurg.zip"))
    args = parser.parse_args()

    decoder = load_decoder()
    rom = load_gg2(args.rom)

    lines = [
        "; Generated by tools/convert-revg-se.py from Revision G Z80 sound ROM (gg2.bin).",
        "; APU Pulse/Noise frame streams for src/sound-driver.inc (BANK8).",
        "",
    ]

    total_bytes = 0
    for label, cmd, ch_a, ch_b, max_f, duty, synth_a in SE_SPECS:
        frames = simulate_se(decoder, rom, cmd, max_f)
        if not frames:
            raise SystemExit(f"SE {label} (${cmd:02x}) produced 0 frames!")
        tuning = SE_TUNING.get(label, {})
        boost = tuning.get("vol_boost", 3)
        noise_index = tuning.get("noise_index", to_nes_noise_index)
        pulse_boost = tuning.get("pulse_boost", boost)
        if ch_a == 2:
            s_a, peak_a = encode_noise_stream(frames, boost, synth_a, noise_index)
        else:
            s_a, peak_a = encode_pulse_stream(frames, duty, pulse_boost)
        if peak_a == 0:
            raise SystemExit(f"SE {label}_0 (${cmd:02x}, ch={ch_a}) is completely silent!")
        lines.append(f"; {label} (Z80 cmd ${cmd:02x}, {len(frames)} frames)")
        lines.append(f"{label}_0:")
        lines.append(fmt_bytes(s_a))
        total_bytes += len(s_a)
        if ch_b != 0xFF:
            if ch_b == 2:
                s_b, peak_b = encode_noise_stream(frames, boost, noise_index=noise_index)
            else:
                s_b, peak_b = encode_pulse_stream(frames, duty, pulse_boost)
            if peak_b == 0:
                raise SystemExit(f"SE {label}_1 (${cmd:02x}, ch={ch_b}) is completely silent!")
            lines.append(f"{label}_1:")
            lines.append(fmt_bytes(s_b))
            total_bytes += len(s_b)
        lines.append("")

    args.output.write_text("\n".join(lines), encoding="utf-8")
    print(f"Wrote {args.output}: {len(SE_SPECS)} SEs, {total_bytes} bytes (all non-silent)")


if __name__ == "__main__":
    main()
