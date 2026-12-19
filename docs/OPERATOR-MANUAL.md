# REMANENCE operator manual

## The idea in one minute

<p align="center"><img src="screenshots/boot.png" width="320" alt="The boot screen: a loop of tape drawn as four rings of oxide grains, whole under the head at the top and flaking more and more round the loop; REMANENCE"></p>

In 2001 William Basinski tried to save his old tape loops by copying them. As they went round the tape machine, the
oxide that held the sound **flaked off**, a little more on every pass, and the music **fell apart while he recorded
it**: *The Disintegration Loops*. REMANENCE does that with the FM-1's own sound.

- You **play** (a chord on one finger, if you like). With **REC**, the FM-1 **records itself** onto one loop of tape.
- The loop **plays on by itself**, round and round. On every pass the head takes **a little coating off** the tape:
  the sound **dulls**, **drops out in little grains**, gets **grittier** and **quieter**, until it is gone.
- Weak spots go first, and **holes spread** into their neighbours, as flaking oxide does. Every loop falls apart in its
  own way; **DECAY** sets how long it takes, from 30 seconds to an hour.
- What you **record on top** falls apart with it. On bald tape, new sound only sticks where there is coating left,
  unless you let the head lay fresh coating as it records (**RECOAT**).
- **SAVE** is **PROTECT**: the tape stops wearing and cannot be recorded on, until SAVE again. Nothing is ever saved:
  **the tape lives in the FM-1's memory and is gone when you switch it off**.
- The **GLO** page's keys change **the tape's speed**, as a tape machine's varispeed: faster is higher and shorter,
  slower is lower and longer, and what you play goes into the new key with it.

```
 keys / MIDI / ARP ─► chords (SEL) ─► ENSEMBLE / HORN / ORGAN ─► the chorus ─┬──────────────────────────────┐
                        (every note in the SCALE, then the tape's KEY)        │                              │
                                                              REC ─► the TAPE (one loop, in RAM)             │
                                                                      │  it wears: DECAY, WEAR, RECOAT       │
                                                                      │  its speed: GLO keys, OCT, MOTOR     │
                                                                      ▼                                      ▼
                                                     the playback head (dulled, grains, bits) ──► SPACE ─► ECHO ─► LIMITER ─► out
```

## The first minute

1. Switch it on. The tape is empty (HOME: **EMPTY TAPE**). Play: that is **FADED STRINGS**.
2. Tap **SEL**: every key now plays a chord. Play a few.
3. Tap **REC**: the tape starts as you play (**RECORDING**, the head red). Play some chords. Tap **REC** again: the
   loop closes there (at least half a second, at most the tape's length).
4. Listen: the loop plays itself, round and round. The ring on HOME is the loop; the grains go as it wears.
5. Turn knob 3 (**DECAY**) down to **30 S** and wait: the loop falls apart. Turn it up again and it lasts longer.
6. Tap **REC** and play on top; **REC** again to stop. Press **GLO** and play a key above C: the tape speeds up into
   that key, and so do your chords.
7. **SAVE**: protected, it stops wearing. **Hold REC**: the tape is erased; REC starts a new one.

## The buttons

| Button | What it does |
| --- | --- |
| **HOME** | SOUND, TONE, DECAY, SPACE. The picture: the tape ring, the tape in words. |
| **EDIT** | The SOUND's page: TONE and its two own, its VOLUME. |
| **ENV** | ATTACK, DECAY, SUSTAIN, RELEASE: the voices as you play them. |
| **FX** | ROOM, SPACE, ECHO TIME, ECHO: after the tape. |
| **LFO** | TARGET, RATE, DEPTH, SHAPE. LFO again: on / off. |
| **ARP** | PATTERN, RATE, RANGE, GATE. ARP again: on / off. **Hold ARP: LATCH**. |
| **SEQ** | **The tape**: DECAY, RECOAT, WEAR, LENGTH. |
| **GLO** | **The tape's key**: the keys, OCT− / OCT+ its octave. SCALE, MOTOR, FLUTTER, HISS. GLO again: TEMPO, CONCERT, MIDI CH, SYNC. |
| **REC** | Records onto the tape. On an empty tape the first REC starts the tape and REC again **closes the loop**; after that REC turns recording on top on and off. **Hold REC** (over a second): **erase** the tape. REC blinks while it records. |
| **PLAY** | **The motor**: it winds down and stops, or starts and winds up again (MOTOR sets how long). Lit while it runs. |
| **SEL** | **Chords on one finger**, on / off (lit while on). **Hold SEL and press F, G, A or B** (the first four white keys): TRIAD, SEVENTH, OPEN, SUS. |
| **SAVE** | **PROTECT**, on / off (lit while on): the tape stops wearing, and cannot be recorded on or erased. Nothing is ever saved. |
| **OCT− / OCT+** | The keys' octave (−2 .. +2). On the GLO page: **the tape's octave**. |

| Encoder | |
| --- | --- |
| **SELECT** | The CHORD (and chords on) |
| **ALGORITHM** | The SOUND: ENSEMBLE, HORN, ORGAN |
| **PRESETS** | The 8 sounds (the tape and its settings are left alone) |

## HOME: the tape

<p align="center"><img src="screenshots/home.png" width="320" alt="HOME: the tape ring, PLAYING, 6.3 S PASS 3, 77% COATING, KEY C; SOUND ENSEMBLE, TONE 46%, DECAY 44 S, SPACE 50%"> <img src="screenshots/recording.png" width="320" alt="HOME while the first take records: RECORDING 1.3 S, the head red, the tape's dotted ring with the part recorded so far in white"></p>

The **ring** is the whole loop, drawn as four rings of oxide grains, as on the boot screen. The mark at the top is the
**head**: what sounds now is at the top, and the loop turns under it. A part of the loop keeps its grains while it
keeps its coating; as it wears, its grains go, and its colour darkens as it dulls. While the first take records, the
ring is dotted and the recorded part grows round it in white. When the tape is **protected**, the ring is grey-blue,
sealed in a thin circle.

Beside it: what the tape is doing (**EMPTY TAPE**, **RECORDING**, **PLAYING**, **REC ON TOP**, **PROTECTED**,
**STOPPED**, **WORN AWAY**), the loop's length and how many times it has gone round (**PASS**), how much **coating** it
has left over the whole loop, and the tape's **KEY** (and its octave, if not 0).

- **SOUND**: ENSEMBLE, HORN or ORGAN (also ALGORITHM).
- **TONE**: the sound's brightness (the ORGAN: its registration).
- **DECAY**: **how long a tape lasts** at normal speed, from **30 S** to **1 HOUR**. It is not exact, and that is the
  point: weak spots go first, holes spread, the wear speeds up as the tape thins.
- **SPACE**: how much reverb.

The sound line on every page: the sound's name, the chord (while chords are on), a little reel (oxide while the tape
plays, grey-blue when protected, a red dot while it records) and the output level.

## EDIT: the sound

<p align="center"><img src="screenshots/edit.png" width="320" alt="EDIT ENSEMBLE: its wave, and the chord a finger plays: TRIAD C4 E4 G4, one under the other; TONE 46%, ENSEMBLE 60%, VOICES 24%, VOLUME 100%"></p>

On the left, the sound's wave as it sounds now; on the right, the chord one finger plays (on C), its notes one under
the other, the lowest at the bottom.

**ENSEMBLE**: a string and choir machine, as in the seventies: a bent saw, each voice a little out of tune with the
others, through a three-way ensemble chorus.
- **TONE**: from soft to bright.
- **ENSEMBLE**: how deep the chorus moves: from a still, thin sound to a big, shimmering one.
- **VOICES**: from the strings to the choir (a resonant, sung wave).

**HORN**: a soft brass section. It opens up as each note swells, like a player blowing harder.
- **TONE**: how far it opens: from muted to brassy.
- **BREATH**: the air in it.
- **SECTION**: a second player a little out of tune: from one horn to a section.

**ORGAN**: five sine drawbars (16', 8', 4', 2 2/3', 2').
- **TONE**: the registration: FLUTE, SOFT, MELLOW, CHAPEL, BRIGHT, FULL, REED, TUTTI.
- **VIBRATO**: the chorus as an organ's vibrato scanner.
- **PERCUSSION**: a quick ping on the 2 2/3' at every note.

**VOLUME** (knob 4, for each sound): how loud the voices are, from silent to full (100%). Turn it down to record
something on top that stays under what is on the tape already. The tape keeps what you recorded at the level you
recorded it; VOLUME only changes what you play from now on. PRESETS leaves it as it is.

**The CHORD** (SELECT, or hold SEL and press F, G, A or B): what one finger plays while chords are on (SEL).
- **TRIAD**: three notes, every other note of the scale from the one you play.
- **SEVENTH**: four: richer.
- **OPEN**: the root an octave down, the fifth, the third an octave up: wide, like an orchestra.
- **SUS**: the fourth instead of the third: floating, unresolved.

Every chord is made from the **scale**, so it is always in the key: you need no music theory. Each note of a chord
goes to the octave nearest the last chord, so chords move smoothly from one to the next instead of jumping (OPEN
stays wide). In small scales (pentatonics) a chord can have fewer notes.

## ENV: the voices

<p align="center"><img src="screenshots/env.png" width="320" alt="ENV: a note held for two seconds, then let go; ATTACK 163 MS, DECAY 725 MS, SUSTAIN 80%, RELEASE 1.0 S"></p>

How a note swells and fades as you play it: **ATTACK** (11 ms to 8.7 s), **DECAY** (60 ms to 8.7 s: down to the
sustain), **SUSTAIN** (how loud while held), **RELEASE** (43 ms to 14 s, after you let go). This DECAY is the note's;
the tape's DECAY is on HOME and the tape page.

## FX: the space

<p align="center"><img src="screenshots/fx.png" width="320" alt="SPACE: the room's arch and the echo's repeats; ROOM 76%, SPACE 50%, ECHO TIME 1/4 D, ECHO 40%"></p>

The reverb and the echo come **after the tape**: they are never recorded, and they never wear.

- **ROOM**: from a room to a cathedral (the reverb's size and its tail).
- **SPACE**: how much reverb (also on HOME).
- **ECHO TIME**: 1/16 to 1/2 D, at the tempo (D: dotted, one and a half).
- **ECHO**: how much, and the more, the more repeats.

## LFO

<p align="center"><img src="screenshots/lfo.png" width="320" alt="LFO ON: a sine wave and a dot where the LFO is; TARGET VIBRATO, RATE 0.24 HZ, DEPTH 32%, SHAPE SINE"></p>

A slow wave that moves something by itself. **TARGET**: **VIBRATO** (what you play wavers in pitch), **TONE** (the
sound brighter and darker), **SWELL** (the voices louder and softer), **TAPE WOW** (the tape speeds up and slows down,
up to a semitone either way: a warped record). **RATE** 0.02 to 10 Hz, **DEPTH**, **SHAPE** (SINE, TRIANGLE,
SQUARE, RANDOM). LFO again: on / off.

## ARP

<p align="center"><img src="screenshots/arp.png" width="320" alt="ARP ON: THE CHORDS, A NOTE AT A TIME, the chord's notes as steps, the one sounding lit; PATTERN UP, RATE 1/8, RANGE 1 OCTAVE, GATE 80%"></p>

The ARP plays the notes you hold one after another; with chords on, every note of their chords. **PATTERN** (UP,
DOWN, UP DOWN, RANDOM, AS PLAYED), **RATE** (1/4 to 1/32, at the tempo; T: triplets), **RANGE** (1 to 3 octaves),
**GATE** (how long each note is). ARP again: on / off.

**Hold ARP: LATCH** (it also turns the ARP on). Let go of the keys: the arpeggio goes on, and **follows the tape's
key** when you change it on GLO. The next notes you play, once every key is up, start a new arpeggio. Hold ARP again:
LATCH off. The ARP is not on the tape until you record it.

## SEQ: the tape

<p align="center"><img src="screenshots/tape.png" width="320" alt="TAPE: the loop laid out flat, each part as high as the coating it has left, with gaps where grains dropped out, the head a white line; PLAYING 6.3 S 67%; DECAY 44 S, RECOAT BALD STAYS, WEAR REAL, LENGTH 17.8 S LONG"></p>

The SEQ button is the tape machine. The picture is the loop laid out flat, from its start (left) to its end (right):
each part is as **high as the coating it has left**, with gaps where grains have dropped out, darker the duller it
is; the line is the head (red while recording). Above: what the tape is doing, its length and the coating left.

**Recording**:
- On an **empty tape**, **REC** starts the tape (and the motor) and records what you play from the first moment.
  **REC** again closes the loop there. If you play on to the end of the tape, it closes by itself. Where the ends meet
  there is a tiny dip, as at a tape splice.
- Once there is a loop, **REC** records **on top** of it, round and round, until REC again. **While it records on top
  you do not hear yourself clean**: you hear what you play through the tape, as the tape keeps it, as worn as the part
  of the loop it lands on (on a bald patch, with RECOAT at 0, not at all). So what you hear as you record is what will
  play back. On an empty tape (the first take) and with REC off, you hear yourself clean.
- **Hold REC** (over a second): the tape is **erased**. The next REC starts a new one.

**The tape**:
- **DECAY**: how long a tape lasts at normal speed (as on HOME), **30 S** to **1 HOUR**.
- **RECOAT**: what recording on top does to worn tape. **BALD STAYS** (0): new sound only sticks where there is coating
  left; on a bald patch it is lost, so late in a tape's life what you add comes out in fragments. Up to **FULL**
  (100): the head lays fresh coating as it records, and that part of the loop starts a new life, the old sound under
  it as worn as it was. In between: some of each. With RECOAT up and REC on, a loop can live for ever.
- **WEAR**: **REAL**: the tape wears as it passes the head, so fast tape wears out fast and slow tape hardly ages.
  **FIXED**: it wears at DECAY's pace whatever its speed.
- **LENGTH**: how much tape, and how it sounds, like a faster or slower tape speed: **8.9 S CLEAR**, **13.4 S WARM**,
  **17.8 S LONG**, **26.7 S DARK**, **35.7 S LONGEST** (the longer, the duller). It can only change on an empty tape:
  hold REC to erase first.

**How the tape wears.** The loop is cut into short slices. Every time a slice passes the head, it loses a little
coating: more where the tape is weak (each slice gets its weakness when it is recorded), more as it gets thinner (the
oxide flakes), and more next to bald slices (holes spread). Each pass dulls it a little too. As a slice wears, its
sound **drops out in grains** (more and more of them), **loses bits** (it gets gritty) and **dulls**; a bald slice is
silent. No two tapes go the same way.

**PROTECT** (**SAVE**): the tape stops wearing and cannot be recorded on or erased (REC says so). The ring turns
grey-blue. **SAVE** again: it wears again from where it was. The protected tape is still in memory only: it is gone at
power-off too.

## GLO: the tape's key and speed

<p align="center"><img src="screenshots/glo.png" width="320" alt="GLO TAPE KEY: E, +4 SEMITONES, OCTAVE -1, TAPE 0.63 X, MAJOR, two reels and the tape between them over the head; SCALE MAJOR, MOTOR 227 MS, FLUTTER 20%, HISS OFF"></p>

On the GLO page **the keys play no notes: they set the tape's speed**, as a tape machine's varispeed, so pitch and
time move together.

- **The keys**: **C4** (the C in the middle, lit dimly) is normal speed. Each key above is a semitone faster (higher
  and shorter), each below a semitone slower (lower and longer): F3 is 7 semitones down, G5 19 up.
- **OCT− / OCT+**: the tape's **octave**: each one halves or doubles the speed. From about 1/24 of the speed (a long
  rumble) to **8 times** as fast.
- **What you play follows the tape's key** (and a latched ARP too), but **not its octave**: an octave does not change
  the key, and your notes stay where you can hear them. HOME shows the KEY.
- The speed never jumps: the **MOTOR** has to get there, and you hear the tape swoop.
- Something recorded **while the tape runs fast** sounds lower and slower once it is back at normal speed, and the
  other way round: the oldest tape-music trick.

The picture: the tape's key, how many semitones and octaves, the tape's speed (**TAPE 0.63 X**), the scale, and two
reels turning as fast as the tape runs, the tape running between them over the head (once there is a tape).

- **SCALE**: 49 scales: the classics (MAJOR, MINOR, the pentatonics), the modes, ragas, Japanese, just intonation...
  Every key and every chord is in it.
- **MOTOR**: how long the motor takes to reach a new speed, and to wind down and up with PLAY: 26 ms to 5.8 s.
- **FLUTTER**: a slow wow, a quick flutter and a wandering drift in the tape's speed, as an old machine has.
- **HISS**: the hiss of bare tape, as long as the motor runs. OFF: when the loop is worn away, there is silence.

<p align="center"><img src="screenshots/glo2.png" width="320" alt="GLO 2: 72 BPM; TEMPO 72 BPM, CONCERT A = 440, MIDI CH OMNI, SYNC AUTO"></p>

**GLO 2** (GLO again): **TEMPO** (for the ARP and the echo), **CONCERT** (the whole instrument ±50 cents), **MIDI CH**,
**SYNC** (AUTO: a MIDI clock leads; INTERNAL: REMANENCE's own tempo). These are not kept either: every power-on starts
at 72 BPM, A = 440, OMNI, AUTO.

## The sounds

| | |
| --- | --- |
| **FADED STRINGS** | ENSEMBLE: strings, a slow swell, a gentle chorus. Where to start. |
| **CHOIR LOFT** | ENSEMBLE turned towards the choir, a deep chorus, a long release. |
| **MUTED HORNS** | HORN: a soft section, muted. |
| **FOG HORN** | HORN, OPEN chords, brassy, a slow dotted echo. |
| **CHAPEL ORGAN** | ORGAN: a soft registration in a big room. |
| **GLASS ORGAN** | ORGAN: TUTTI, SUS chords, vibrato, percussion, a dotted echo. |
| **SLOW SECTION** | ENSEMBLE, SEVENTH chords, a slow attack, swelling with the LFO. |
| **LAST BROADCAST** | HORN, SUS chords, the tape wowing with the LFO, a lot of space. |

PRESETS changes the sound only: the tape, its DECAY, RECOAT, WEAR, LENGTH, GLO's MOTOR, FLUTTER, HISS and the sounds'
VOLUMEs stay as they are. The CHORD comes with a sound, but chords are on or off by SEL.

## Safe for your ears

The voices are mixed with room to spare, then go through a DC blocker and a smooth peak limiter (it turns the level
down in a third of a millisecond and lets it back up slowly), and the sound stays clean up to a soft shoulder just
under a ceiling at about −6 dB. The sound check (`tests/sound_check.py`) plays everything turned up at once (chords of
four, the ARP, the echo, the reverb, recording on top): the peak stays under the ceiling. The HOME light comes on while
the limiter is pulling hard, and the level on the sound line turns red.

## MIDI

Notes in (on MIDI CH) play like the keys (chords too); the notes you play go out, the chords' notes with them (not the
ARP's). **CC 1** (mod wheel): LFO depth.
**CC 20**: TONE. **CC 21**: DECAY. **CC 22**: SPACE. **CC 23**: RECOAT. **CC 24**: FLUTTER. CC 7: the volume. Program
change: the sound. Clock in: the tempo and the ARP (SYNC AUTO).
