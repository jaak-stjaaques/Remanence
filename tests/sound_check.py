#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""REMANENCE's sound check: the firmware on the computer (the host build), driven through the FM-1's panel.

  python3 tests/sound_check.py

  SILENT    power-on: silence (the tape empty, no voice sounding)
  TAKE      REC, a chord, REC: the loop plays it back by itself, and goes on playing it
  WEAR      DECAY at 30 s: the loop is much quieter after a minute than at its start
  PROTECT   the same, PROTECT (SAVE) at once: it keeps its level
  ON TOP    a low note recorded, then a high one on top (REC again): both are on the tape afterwards
  BALD      RECOAT 0 (bald stays bald): a tape worn bald keeps nothing new; RECOAT 100: the new note sticks
  MONITOR   while recording on top, the voices are heard only through the tape: on bald tape, not at all
  ERASE     hold REC: the tape is silent
  MOTOR     PLAY: the motor winds down, the tape falls silent; PLAY: it plays again
  VARISPEED the GLO page's C5 key: the tape an octave up (its note twice the frequency); OCT-: back where it was
  CHORD     SEL: one finger plays three notes of the scale; SEL again: one
  SOUNDS    every factory sound, a chord: LEVEL (RMS), PEAK, DC
  WORST     everything up: chords of four, the ARP, the echo, the reverb, recording on top
  LATCH     hold ARP: the arpeggio goes on once the keys are let go; a new tape key moves it
A scenario FAILS when PEAK > 17500 (the soft ceiling sits at 16000), the DC > 300, a sound is silent, or something
above does not happen. The WAVs: build/host/check/."""
import array
import math
import subprocess
import sys
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "build/host/check"
BIN = OUT / "dinghy"
FS = 44100

OCT_DN, OCT_UP, FX, SEL, ENV, LFO, EDIT, GLO, HOME, SAVE, ARP, SEQ, PLAY, REC = range(14)
E_SEL, E_ALG, K1, K2, K3, K4, E_PRE = range(7)
FACTORY = 8
C4, E4, G4, A4, C5 = 1 << 7, 1 << 11, 1 << 14, 1 << 16, 1 << 19
F3, G5 = 1 << 0, 1 << 26
fails = []


def build():
    OUT.mkdir(parents=True, exist_ok=True)
    subprocess.run(["cc", "-O2", "-Wall", "-Wno-unused-function", "-DDINGHY_HOST", '-DAPP_VER="check"',
                    "-Ifirmware/hal", "-Ifirmware/src", "-Ifirmware/gen", "-o", str(BIN), "firmware/src/dinghy.c"],
                   cwd=ROOT, check=True)


def run(name, lines, end):
    script = OUT / f"{name}.txt"
    script.write_text("\n".join(lines + [f"{end} end"]) + "\n")
    subprocess.run([str(BIN), str(OUT / name), str(script)], cwd=ROOT, check=True, capture_output=True, text=True)
    with wave.open(str(OUT / f"{name}.wav")) as w:
        a = array.array("h", w.readframes(w.getnframes()))
    return a[0::2]


def seg(x, t0, t1):
    return x[int(t0 * FS):int(t1 * FS)]


def rms(x):
    return math.sqrt(sum(v * v for v in x) / len(x)) if x else 0.0


def peak(x):
    return max((abs(v) for v in x), default=0)


def dc(x):
    return abs(sum(x) / len(x)) if x else 0.0


def check(name, ok, detail):
    print(("ok    " if ok else "FAIL  ") + f"{name}: {detail}")
    if not ok:
        fails.append(name)


def tone_level(x, f):
    """the level at f (Hz) and close to it (Goertzel over a few bins)"""
    best = 0.0
    for ff in (f * 0.985, f, f * 1.015):
        k = 2 * math.cos(2 * math.pi * ff / FS)
        s1 = s2 = 0.0
        for v in x:
            s0 = v + k * s1 - s2
            s2, s1 = s1, s0
        best = max(best, math.sqrt(max(0.0, s1 * s1 + s2 * s2 - k * s1 * s2)) / len(x))
    return best


def take(chord=C4, t0=1000, t1=3000, extra=()):
    """REC, keys, REC: a loop of about two seconds"""
    return [f"{t0 - 200} btn {REC}", f"{t0} keys {chord:#x}", f"{t1} keys 0", f"{t1 + 100} btn {REC}", *extra]


def main():
    build()
    x = run("silent", [], 1500)
    check("SILENT", peak(x) == 0, f"peak {peak(x)} in the first 1.5 s")

    x = run("take", take(), 12000)
    a, b = rms(seg(x, 4, 6)), rms(seg(x, 9, 11))
    check("TAKE", a > 400 and b > 400, f"the loop alone: RMS {a:.0f} after the take, {b:.0f} later")

    lines = take(extra=[f"3300 enc {K3} -50"])  # (HOME: DECAY to 30 s)
    x = run("wear", lines, 70000)
    a, b = rms(seg(x, 4, 6)), rms(seg(x, 64, 66))
    check("WEAR", b < a * 0.3, f"RMS {a:.0f} at the start, {b:.0f} a minute later")

    x = run("protect", lines + [f"3400 btn {SAVE}"], 70000)
    a, b = rms(seg(x, 4, 6)), rms(seg(x, 64, 66))
    check("PROTECT", b > a * 0.8, f"RMS {a:.0f} at the start, {b:.0f} a minute later")

    lines = take(F3) + [f"4000 btn {REC}", f"4100 keys {G5:#x}", f"6000 keys 0", f"6100 btn {REC}"]
    x = run("ontop", lines, 12000)
    s = seg(x, 9, 9.5)
    lo, hi = tone_level(s, 174.6), tone_level(s, 784.0)
    check("ON TOP", lo > 40 and hi > 40, f"after: F3 {lo:.0f}, G5 {hi:.0f} on the tape")

    def bald(recoat):
        ls = take(F3, extra=[f"3300 enc {K3} -50"])          # DECAY 30 s: worn bald in a minute and a half
        ls += [f"3400 btn {SEQ}"] + ([f"3500 enc {K2} 50"] if recoat else [])
        ls += [f"95000 btn {REC}", f"95100 keys {G5:#x}", f"98000 keys 0", f"98100 btn {REC}", f"98200 btn {SAVE}"]
        x = run(f"bald{recoat}", ls, 103000)
        return tone_level(seg(x, 101, 101.5), 784.0), tone_level(seg(x, 96, 96.5), 784.0)
    (b0, m0), (b1, m1) = bald(0), bald(1)
    check("BALD", b0 < 15 and b1 > 40, f"a new note on bald tape: {b0:.0f} (RECOAT 0), {b1:.0f} (RECOAT 100)")
    check("MONITOR", m0 < 15 and m1 > 40, f"while it records on top, heard through the tape only: {m0:.0f} on bald tape, "
                                          f"{m1:.0f} re-coated")

    x = run("erase", take() + [f"5000 btndown {REC}", f"6500 btnup {REC}"], 13000)
    check("ERASE", rms(seg(x, 11, 13)) < 5, f"RMS {rms(seg(x, 11, 13)):.0f} once the reverb has died away")

    x = run("motor", take() + [f"5000 btn {PLAY}", f"9000 btn {PLAY}"], 13000)
    a, b, c = rms(seg(x, 3.6, 4.8)), rms(seg(x, 7.5, 8.8)), rms(seg(x, 11, 13))
    check("MOTOR", a > 400 and b < 20 and c > 400, f"RMS playing {a:.0f}, stopped {b:.0f}, again {c:.0f}")

    lines = take(C4, 1000, 3000) + [f"3500 btn {GLO}", f"4000 keys {C5:#x}", "4100 keys 0"]
    x = run("varispeed", take(C4, 1000, 3000), 9000)
    y = run("varispeed2", lines, 9000)
    a, b = tone_level(seg(x, 7, 7.5), 261.6), tone_level(seg(y, 7, 7.5), 523.3)
    y2 = run("varispeed3", lines + [f"6000 btn {OCT_DN}"], 9000)
    c = tone_level(seg(y2, 8.4, 8.9), 261.6)
    check("VARISPEED", a > 40 and b > 40 and c > 40, f"C4 at 1 X {a:.0f}; C5 at 2 X {b:.0f}; OCT- back to C4 {c:.0f}")

    x = run("chord", [f"500 btn {SEL}", f"1000 keys {C4:#x}", "2000 keys 0", f"2500 btn {SEL}", f"3000 keys {C4:#x}",
                      "4000 keys 0"], 4500)
    on = [tone_level(seg(x, 1.3, 1.8), f) for f in (261.6, 329.6, 392.0)]
    off = [tone_level(seg(x, 3.3, 3.8), f) for f in (261.6, 329.6, 392.0)]
    check("CHORD", min(on) > 40 and off[0] > 40 and max(off[1:]) < off[0] * 0.25,
          f"chords on: C E G {on[0]:.0f} {on[1]:.0f} {on[2]:.0f}; off: {off[0]:.0f} {off[1]:.0f} {off[2]:.0f}")

    for p in range(FACTORY):
        x = run(f"sound{p}", [f"300 enc {E_PRE} {p}", f"500 btn {SEL}", f"1000 keys {C4:#x}", "3500 keys 0",
                              f"4000 keys {A4:#x}", "6000 keys 0"], 7000)
        s = seg(x, 1, 6)
        check(f"SOUND {p}", rms(s) > 300 and peak(x) <= 17500 and dc(s) < 300,
              f"RMS {rms(s):.0f}, PEAK {peak(x)}, DC {dc(s):.0f}")

    lines = [f"300 btn {SEL}", f"400 enc {E_SEL} 1", f"500 btn {FX}", f"600 enc {K2} 50", f"700 enc {K4} 50",
             f"800 btn {REC}", f"1000 keys {C4 | E4 | G4 | C5:#x}", "4000 keys 0", f"4100 btn {REC}", f"4500 btn {REC}",
             f"4600 btn {ARP}", f"4700 btn {ARP}", f"5000 keys {C4 | A4:#x}", "9000 keys 0"]
    x = run("worst", lines, 10000)
    check("WORST", peak(x) <= 17500 and dc(seg(x, 1, 9)) < 300, f"PEAK {peak(x)}, DC {dc(seg(x, 1, 9)):.0f}")

    lines = [f"300 btn {ARP}", f"800 btndown {ARP}", f"1600 btnup {ARP}", f"2000 keys {C4:#x}", "2300 keys 0",
             f"4000 btn {GLO}", f"4200 keys {C5:#x}", "4300 keys 0"]
    x = run("latch", lines, 6500)
    a = rms(seg(x, 2.5, 3.9))
    lo, hi = tone_level(seg(x, 2.5, 3.9), 261.6), tone_level(seg(x, 5, 6.4), 261.6)
    check("LATCH", a > 300 and lo > 40 and rms(seg(x, 5, 6.4)) > 300,
          f"the arp with the keys let go: RMS {a:.0f}; after a new tape key (C, an octave up: the same key) it plays on")

    print("SOUND CHECK FAILED: " + ", ".join(fails) if fails else "SOUND CHECK PASSED")
    sys.exit(1 if fails else 0)


main()
