# REMANENCE

<p align="center">
  <img src="docs/screenshots/boot.png" width="320" alt="REMANENCE boot screen: a loop of tape drawn as four rings of oxide grains, whole under the head at the top and flaking more and more round the loop; REMANENCE">
  <img src="docs/screenshots/home.png" width="320" alt="HOME page: the tape ring, PLAYING, 6.3 S PASS 3, 77% COATING, KEY C; SOUND, TONE, DECAY, SPACE">
</p>
<p align="center">
  <img src="docs/screenshots/tape.png" width="320" alt="TAPE page: the loop laid out flat, each part as high as the coating it has left, the head a white line; DECAY, RECOAT, WEAR, LENGTH">
  <img src="docs/screenshots/glo.png" width="320" alt="GLO page: the tape's key E, +4 semitones, octave -1, TAPE 0.63 X, two reels; SCALE, MOTOR, FLUTTER, HISS">
</p>

> [!WARNING]
> Tested on a real FM-1, but use at your own risk.

REMANENCE turns the **M‑VAVE FM‑1** into **a tape loop that falls apart**, the way William Basinski's *The
Disintegration Loops* did. You play a chord, the FM‑1 **records itself** onto one loop of tape, and the loop plays on
and on while, pass after pass, **the oxide flakes off**: the sound dulls, drops out in grains, thins and is gone. What
you play on top falls apart with it. Nothing is kept: **the tape lives in the FM‑1's memory and is gone at power-off**.
*Remanence*: the magnetism a material keeps once the field is gone.

- **One long loop**: up to 9 s (CLEAR) to 36 s (LONGEST, darker): LENGTH trades time for clarity, like a slower tape.
  The first **REC** starts the tape, REC again **closes the loop** there.
- **It wears like tape**: each pass takes a little coating off; weak spots go first, **holes spread** into their
  neighbours, the sound **dulls**, **drops out in grains** and loses bits. **DECAY** sets how long a tape lasts: 30 s to
  an hour. **WEAR**: REAL (fast tape wears fast) or FIXED.
- **On top**: REC again records over the loop, and you hear it through the tape, as worn as it will play back.
  **RECOAT** chooses what that means: **bald stays bald** (new sound only sticks where coating is left) up to a **full
  re-coat** (the head lays fresh tape as it records).
- **PROTECT** (SAVE): the tape stops wearing and cannot be recorded on, until SAVE again. **Hold REC**: erase.
- **Tape speed on the keys**: on the GLO page the keys set **the tape's key** and OCT−/OCT+ its **octave** (1/32 to
  8 times as fast): pitch and time together, as a varispeed, through the **MOTOR**'s inertia, with **FLUTTER** and
  **HISS**. **PLAY** stops the motor (it winds down) and starts it again. What you play follows the tape's key.
- **Three sounds**: **ENSEMBLE** (a string and choir machine), **HORN** (a soft brass section that swells), **ORGAN**
  (five drawbars, a percussion, a vibrato scanner), each with its own VOLUME. **Chords on one finger** (SEL): TRIAD,
  SEVENTH, OPEN, SUS, always in the scale, moving smoothly from one to the next.
- A reverb and a tempo echo **after the tape** (they never wear), ENV, LFO (VIBRATO, TONE, SWELL, TAPE WOW), the ARP
  (LATCH: hold ARP; a latched ARP follows the tape's key), 49 scales, 8 sounds. Every button does what it says; one
  page each.
- **Dinghy inside**: MIDI clock sync, MIDI in and out, USB audio, FM‑1 Mirror, the backup page.

[Read the operator manual](docs/OPERATOR-MANUAL.md) · [Credits and licenses](LICENSING.md) · [Changelog](CHANGELOG.md)

**Version 0.0.2** builds as `remanence_0.0.2.fwsc` (on the `build` branch; a tagged release:
`remanence-0.0.2.fwsc`). The host tests and the sound check pass.

## Build

REMANENCE builds like [Dinghy](https://github.com/zvenson/dinghy), the platform it is written on: Python 3 with
Pillow, the JieLi toolchain (`tools/get_toolchain.sh`) and three files of the JieLi AC79 SDK, then `sh build.sh`
(macOS: through Docker). `sh tests/run_host.sh` runs REMANENCE on your computer: the screens as PNG, the sound as WAV;
`python3 tests/sound_check.py` checks a take, the wear, PROTECT, recording on top, bald tape and RECOAT, the erase, the
motor, the varispeed, the chords, every sound and the worst case.
Every push to `main` builds the package on GitHub and leaves it on the `build` branch. A release is a pull request that
raises the version and adds to the changelog: merging it tags it and publishes the release.

## Credits

REMANENCE is written on [Dinghy](https://github.com/zvenson/dinghy) by zvenson (its platform, MIDI clock sync, MIDI,
mirror and backup kit), which carries the [Felucca](https://github.com/hugelton/Felucca) and
[SLOOP](https://github.com/isod89/sloop-fm1) platform work. Its pages, the scales, the ARP, the phase distortion, the
reverb, the echo and the limiter come from [ORRERY](https://github.com/jaak-stjaaques/Orrery), and through it from
[ROSIN](https://github.com/jaak-stjaaques/Rosin), [SKIRL](https://github.com/jaak-stjaaques/Skirl),
[SWELL](https://github.com/jaak-stjaaques/Swell), [LOOPHEADS](https://github.com/jaak-stjaaques/LOOPHEADS-public) and
[BUOY](https://github.com/jaak-stjaaques/BUOY). The screen font is [IBM Plex Mono](https://github.com/IBM/plex). The idea
is William Basinski's *The Disintegration Loops* (2002); REMANENCE uses no sound of his, only the idea of a loop that
wears away as it plays.

The firmware is distributed under [GPL-3.0-only](LICENSE). The [full credits](LICENSING.md) keep the upstream notices
and list the separately licensed assets.
