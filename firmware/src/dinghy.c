/* SPDX-License-Identifier: GPL-3.0-only */
/* REMANENCE: an FM-1 firmware on Dinghy. The FM-1 records itself onto one loop of tape that slowly falls apart, as
 * William Basinski's Disintegration Loops did: each pass over the head takes a little oxide off, the sound dulls,
 * drops out in grains and thins away. What you play on top falls apart with it. Nothing is kept: the tape lives in
 * RAM and is gone at power-off.
 *
 *   HOME  SOUND (ENSEMBLE, HORN, ORGAN), TONE, DECAY (how long the tape lasts), SPACE (how much reverb)
 *   EDIT  the SOUND's page: TONE and its two own, CHORD (the chord one finger plays)
 *   ENV   ATTACK, DECAY, SUSTAIN, RELEASE
 *   FX    ROOM, SPACE, ECHO TIME, ECHO
 *   LFO   TARGET, RATE, DEPTH, SHAPE. LFO again: on / off
 *   ARP   PATTERN, RATE, RANGE, GATE. ARP again: on / off, hold: LATCH
 *   SEQ   the tape: DECAY, RECOAT, WEAR (REAL / FIXED), LENGTH
 *   GLO   the keys set the tape's key, OCT- / OCT+ its octave (a varispeed: pitch and time together). SCALE, MOTOR,
 *         FLUTTER, HISS (GLO again: TEMPO, CONCERT, MIDI CH, SYNC)
 *   REC   records onto the tape (the first time: REC again closes the loop). Hold REC: erase the tape
 *   PLAY  the tape's motor: it winds down and stops, or starts and winds up
 *   SEL   chords on one finger, on / off. Hold SEL and press F, G, A or B: TRIAD, SEVENTH, OPEN, SUS
 *   SAVE  PROTECT: the tape stops wearing and cannot be recorded on, until SAVE again (nothing is ever saved)
 *   SELECT the chord.  ALGORITHM the SOUND.  PRESETS the sounds
 *
 * The files: remanence.h (the voices, the tape, the space, the limiter; the audio interrupt), scale.h (the scales),
 * this file (the sounds, the keys and chords, the pages). platform.c and the kit_*.h are Dinghy's. */
#include <stdint.h>
#define APP_NAME "REMANENCE"
static void app_idle(void);
static void clock_rt(uint32_t st);
#define LCD_IDLE app_idle                       /* while the screen's DMA runs: MIDI in */
#define MIDI_RT_HOOK(st) clock_rt(st)           /* clock and transport as they arrive: kit_clock.h */
#define LCD_MIRROR 1                            /* FM-1 Mirror: kit_mirror.h */
#define CV_MAX (240u * 72u)                     /* (the pool goes to the tape) */
#define BACKUP_TAG0 'R'
#define BACKUP_TAG1 'M'
#include "platform.c"
#if BOARD_SMK37
#include "smk_wheel.h"
#endif

#include "kit_clock.h"
#include "remanence.h"
#include "scale.h"

static void live_note(uint32_t on, uint32_t note, uint32_t vel);
static void live_panic(void);
static void midi_program(uint32_t p);
static void midi_cc(uint32_t n, uint32_t v);
#define MIDI_NOTE(on, note, vel) live_note(on, note, vel)
#define MIDI_PANIC() live_panic()
#define MIDI_PROGRAM(p) midi_program(p)
#define MIDI_CC(n, v) midi_cc(n, v)
#include "kit_midi.h"

static void app_audio(int32_t *out, uint32_t frames)
{
    clock_audio(frames);
    remanence_block(out, frames);
    int32_t vol = midi_vol_q15();
    for (uint32_t i = 0; i < 2u * frames; i++) out[i] = (out[i] * (vol >> 2)) >> 13;
}

#include "kit_mirror.h"
#define BACKUP_STOP() (live_panic(), clock_stop())
#include "kit_backup.h"

/* ---------------------------------------------------------------------------------------------- settings
 * How you play: none of it is saved (nothing is: REMANENCE starts fresh at every power-on). */
#define LONG_MS 700u
#define ERASE_MS 1200u
#define SCALE_DEFAULT 1u                        /* MAJOR */
static struct {
    uint8_t ch, sync_int, tempo, scale;
    int8_t octave, concert;                     /* OCT- / OCT+ (the keys); CONCERT: the whole instrument, in cents */
    int8_t tape_semi, tape_oct;                 /* GLO: the tape's key (-7 .. +19 from C) and octave (-4 .. +3) */
    uint8_t chords, pad[3];
} set = {0, 0, 72, SCALE_DEFAULT, 0, 0, 0, 0, 0, {0, 0, 0}};

static char *put_num(char *p, int32_t v, int sign)
{
    char tmp[12];
    uint32_t n = 0, u = (uint32_t)(v < 0 ? -v : v);
    if (v < 0) *p++ = '-';
    else if (sign && v > 0) *p++ = '+';
    do { tmp[n++] = (char)('0' + u % 10u); u /= 10u; } while (u);
    while (n) *p++ = tmp[--n];
    *p = 0;
    return p;
}

static char *put_str(char *p, const char *s)
{
    while (*s) *p++ = *s++;
    *p = 0;
    return p;
}

static const char *const pc_names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

/* ---------------------------------------------------------------------------------------------- the key
 * The keys play in the scale on C; the tape's key moves them (the keys of the GLO page, not its octaves: an octave
 * does not change the key, and your notes stay where you can hear them). */
static int32_t live_xpose(void) { return ((set.tape_semi % 12) + 18) % 12 - 6; }   /* -6 .. +5 */
static uint32_t key_pc(void) { return (uint32_t)(live_xpose() + 12) % 12u; }
static int32_t tape_semis(void) { return set.tape_semi + 12 * set.tape_oct; }
static int32_t step_pitch(int32_t step) { return scale_step_pitch(step) + live_xpose() * 256 + set.concert * 256 / 100; }
static int32_t lowest_note(void) { return 53 + 12 * set.octave; }   /* F3 (the lowest key), by OCT- / OCT+ */

/* ---------------------------------------------------------------------------------------------- the sound
 * Every setting of a sound is one byte in pat.v[]. */
enum {
    PR_SOUND = 0, PR_EP, PR_VOL = PR_EP + 3 * SOUNDS,     /* PR_EP: each SOUND's TONE and its two own (3 a SOUND) */
    PR_CHORD = PR_VOL + SOUNDS,                 /* PR_VOL: each SOUND's VOLUME */
    PR_ATK, PR_DEC, PR_SUS, PR_REL,
    PR_ROOM, PR_SPACE, PR_ECHO_TIME, PR_ECHO,
    PR_LFO_TGT, PR_LFO_RATE, PR_LFO_DEPTH, PR_LFO_SHAPE, PR_LFO_ON,
    PR_ARP_PAT, PR_ARP_RATE, PR_ARP_OCT, PR_ARP_GATE, PR_ARP_ON, PR_ARP_LATCH,
    PR_DECAY, PR_RECOAT, PR_WEAR, PR_LENGTH,    /* the tape (a preset leaves these alone) */
    PR_MOTOR, PR_FLUTTER, PR_HISS,              /* GLO (and these) */
    NPARAM
};
#define PR_TAPE_FIRST PR_DECAY
enum { CH_TRIAD, CH_SEVENTH, CH_OPEN, CH_SUS, CHORDS };
static const char *const chord_names[CHORDS] = {"TRIAD", "SEVENTH", "OPEN", "SUS"};
static const char *const ep_names[SOUNDS][3] = {
    {"TONE", "ENSEMBLE", "VOICES"}, {"TONE", "BREATH", "SECTION"}, {"TONE", "VIBRATO", "PERCUSSION"}
};
static const char *const echo_time_names[] = {"1/16", "1/8", "1/8 D", "1/4", "1/4 D", "1/2", "1/2 D"};
static const uint16_t echo_quarters_q8[] = {64, 128, 192, 256, 384, 512, 768};
#define ECHO_TIMES 7u
#define LENGTHS 5u
static const uint8_t length_div[LENGTHS] = {2, 3, 4, 6, 8};
static const char *const length_names[LENGTHS] = {"CLEAR", "WARM", "LONG", "DARK", "LONGEST"};

typedef struct { uint8_t lo, hi, step; } pdef_t;
static pdef_t pdef[NPARAM];
static void pdef_set(uint32_t id, uint32_t n, uint8_t lo, uint8_t hi, uint8_t step)
{
    for (uint32_t k = 0; k < n; k++) { pdef[id + k].lo = lo; pdef[id + k].hi = hi; pdef[id + k].step = step; }
}
static void pdef_init(void)
{
    pdef_set(0, NPARAM, 0, 100, 2);             /* (a percentage, unless said otherwise) */
    pdef_set(PR_SOUND, 1, 0, SOUNDS - 1, 1);
    pdef_set(PR_CHORD, 1, 0, CHORDS - 1, 1);
    pdef_set(PR_ECHO_TIME, 1, 0, ECHO_TIMES - 1, 1);
    pdef_set(PR_LFO_TGT, 1, 0, LFO_TARGETS - 1, 1);
    pdef_set(PR_LFO_SHAPE, 1, 0, LFO_SHAPES - 1, 1);
    pdef_set(PR_LFO_ON, 1, 0, 1, 1);
    pdef_set(PR_ARP_PAT, 1, 0, ARP_PATTERNS - 1, 1);
    pdef_set(PR_ARP_RATE, 1, 0, ARP_RATES - 1, 1);
    pdef_set(PR_ARP_OCT, 1, 1, 3, 1);
    pdef_set(PR_ARP_GATE, 1, 5, 100, 5);
    pdef_set(PR_ARP_ON, 2, 0, 1, 1);
    pdef_set(PR_DECAY, 1, 0, 100, 1);
    pdef_set(PR_WEAR, 1, 0, 1, 1);
    pdef_set(PR_LENGTH, 1, 0, LENGTHS - 1, 1);
}

typedef struct { uint8_t v[NPARAM]; } patch_t;
static patch_t pat;

#define FACTORY 8u
static const char *const factory_names[FACTORY] = {
    "FADED STRINGS", "CHOIR LOFT", "MUTED HORNS", "FOG HORN", "CHAPEL ORGAN", "GLASS ORGAN", "SLOW SECTION",
    "LAST BROADCAST"
};
/* a factory sound: the defaults, then these settings changed (number, value; 0xFF ends it) */
#define EPX(s, k) (PR_EP + 3 * (s) + (k))
static const uint8_t factory_diff[FACTORY][40] = {
    {0xFF},
    {PR_SOUND, S_ENSEMBLE, EPX(0, 0), 30, EPX(0, 1), 70, EPX(0, 2), 86, PR_ATK, 46, PR_REL, 64, PR_SPACE, 64, 0xFF},
    {PR_SOUND, S_HORN, EPX(1, 0), 44, EPX(1, 1), 30, EPX(1, 2), 40, PR_ATK, 44, PR_REL, 50, PR_SPACE, 50, 0xFF},
    {PR_SOUND, S_HORN, PR_CHORD, CH_OPEN, EPX(1, 0), 64, EPX(1, 1), 50, EPX(1, 2), 70, PR_ATK, 56, PR_REL, 60,
     PR_ECHO, 24, PR_ECHO_TIME, 5, 0xFF},
    {PR_SOUND, S_ORGAN, EPX(2, 0), 40, EPX(2, 1), 30, EPX(2, 2), 0, PR_ATK, 20, PR_REL, 46, PR_ROOM, 90, PR_SPACE, 70, 0xFF},
    {PR_SOUND, S_ORGAN, PR_CHORD, CH_SUS, EPX(2, 0), 90, EPX(2, 1), 60, EPX(2, 2), 60, PR_ATK, 10, PR_REL, 40,
     PR_ECHO, 30, PR_ECHO_TIME, 2, 0xFF},
    {PR_SOUND, S_ENSEMBLE, PR_CHORD, CH_SEVENTH, EPX(0, 0), 46, EPX(0, 1), 90, EPX(0, 2), 30, PR_ATK, 64, PR_REL, 74,
     PR_LFO_ON, 1, PR_LFO_TGT, LT_SWELL, PR_LFO_RATE, 8, PR_LFO_DEPTH, 40, 0xFF},
    {PR_SOUND, S_HORN, PR_CHORD, CH_SUS, EPX(1, 0), 30, EPX(1, 1), 80, EPX(1, 2), 20, PR_ATK, 50, PR_REL, 70,
     PR_LFO_ON, 1, PR_LFO_TGT, LT_WOW, PR_LFO_RATE, 20, PR_LFO_DEPTH, 20, PR_SPACE, 80, 0xFF},
};
static uint8_t preset;

static void defaults_into(patch_t *p)
{
    for (uint32_t k = 0; k < NPARAM; k++) p->v[k] = 0;
    p->v[PR_SOUND] = S_ENSEMBLE;
    p->v[EPX(0, 0)] = 46; p->v[EPX(0, 1)] = 60; p->v[EPX(0, 2)] = 24;
    p->v[EPX(1, 0)] = 50; p->v[EPX(1, 1)] = 40; p->v[EPX(1, 2)] = 50;
    p->v[EPX(2, 0)] = 50; p->v[EPX(2, 1)] = 40; p->v[EPX(2, 2)] = 30;
    for (uint32_t s = 0; s < SOUNDS; s++) p->v[PR_VOL + s] = 100;
    p->v[PR_CHORD] = CH_TRIAD;
    p->v[PR_ATK] = 40; p->v[PR_DEC] = 50; p->v[PR_SUS] = 80; p->v[PR_REL] = 56;
    p->v[PR_ROOM] = 76; p->v[PR_SPACE] = 50; p->v[PR_ECHO_TIME] = 4; p->v[PR_ECHO] = 0;
    p->v[PR_LFO_TGT] = LT_VIBRATO; p->v[PR_LFO_RATE] = 40; p->v[PR_LFO_DEPTH] = 12; p->v[PR_LFO_SHAPE] = LS_SINE;
    p->v[PR_ARP_PAT] = AP_UP; p->v[PR_ARP_RATE] = 2; p->v[PR_ARP_OCT] = 1; p->v[PR_ARP_GATE] = 80;
    p->v[PR_DECAY] = 50; p->v[PR_RECOAT] = 0; p->v[PR_WEAR] = 1; p->v[PR_LENGTH] = 2;
    p->v[PR_MOTOR] = 40; p->v[PR_FLUTTER] = 20; p->v[PR_HISS] = 0;
}

static void factory_patch(uint8_t i, patch_t *p)
{
    defaults_into(p);
    const uint8_t *d = factory_diff[i % FACTORY];
    for (uint32_t k = 0; k + 1u < sizeof factory_diff[0] && d[k] != 0xFF; k += 2)
        if (d[k] < NPARAM) p->v[d[k]] = d[k + 1];
}

static void preset_load(uint8_t p, uint8_t keep_tape)
{
    preset = (uint8_t)(p % FACTORY);
    patch_t next;
    factory_patch(preset, &next);
    if (keep_tape) {                            /* (the tape, GLO's and the VOLUMEs stay as they are) */
        for (uint32_t k = PR_TAPE_FIRST; k < NPARAM; k++) next.v[k] = pat.v[k];
        for (uint32_t k = PR_VOL; k < PR_VOL + SOUNDS; k++) next.v[k] = pat.v[k];
    }
    pat = next;
}

static void midi_program(uint32_t p) { preset_load((uint8_t)(p % FACTORY), 1); }

/* ---------------------------------------------------------------------------------------------- chords
 * One finger, a chord: built on the scale from the note you play (so every chord is in the key), close together and
 * moving smoothly from one to the next (each note goes to the octave nearest the last chord); OPEN spreads it wide. */
static int32_t chord_center = 60 * 256;
static uint32_t chord_of(int32_t note, int32_t *pitch)   /* -> how many notes; the pitches into pitch[] */
{
    int32_t root = scale_note_step(note), n = scale_now.size;
    if (!set.chords) { pitch[0] = step_pitch(root); return 1; }
    static const int8_t triad[3] = {0, 2, 4}, seventh[4] = {0, 2, 4, 6}, sus[3] = {0, 3, 4};
    uint32_t m = 0;
    switch (pat.v[PR_CHORD]) {
    case CH_OPEN:                               /* the root an octave down, the fifth, the third an octave up */
        pitch[m++] = step_pitch(root - n);
        pitch[m++] = step_pitch(root + 4);
        pitch[m++] = step_pitch(root + 2 + n);
        break;
    default: {
        const int8_t *o = pat.v[PR_CHORD] == CH_SEVENTH ? seventh : pat.v[PR_CHORD] == CH_SUS ? sus : triad;
        uint32_t cnt = pat.v[PR_CHORD] == CH_SEVENTH ? 4u : 3u;
        int32_t anchor = (chord_center + step_pitch(root) + 4 * 256) >> 1;
        int32_t sum = 0;
        for (uint32_t k = 0; k < cnt; k++) {
            int32_t p = step_pitch(root + o[k]);
            while (p > anchor + 6 * 256) p -= 12 * 256;
            while (p < anchor - 6 * 256) p += 12 * 256;
            pitch[m++] = p;
            sum += p;
        }
        chord_center = sum / (int32_t)cnt;
        break;
    }
    }
    uint32_t w = 0;                             /* (small scales: the same note twice is one note) */
    for (uint32_t i = 0; i < m; i++) {
        uint32_t dup = 0;
        for (uint32_t j = 0; j < w; j++) if (pitch[j] == pitch[i]) dup = 1;
        if (!dup) pitch[w++] = pitch[i];
    }
    return w;
}

/* ------------------------------------------------------------------------------------- the derived settings */
static uint32_t blocks_of(uint32_t ms) { uint32_t b = ms * 2756u / 1000u; return b ? b : 1u; }
static uint32_t lfo_mhz(void)                   /* 0.02 .. 10 Hz, in thousandths */
{
    uint32_t e = pat.v[PR_LFO_RATE] * 9u * 768u / 100u, oct = e / 768u;
    return ((20u * (exp2_q30[e % 768u] >> 14)) >> 16) << oct;
}
static uint32_t bpm_now(void) { uint32_t b = (clock_bpm10() + 5u) / 10u; return b < 30u ? 30u : b > 300u ? 300u : b; }
static uint32_t echo_samples(void)
{
    uint32_t s = 2646000u / bpm_now() * echo_quarters_q8[pat.v[PR_ECHO_TIME] % ECHO_TIMES] >> 8;
    return s > ECHO_N - 8u ? ECHO_N - 8u : s;
}
static uint32_t atk_index(void) { return 10u + pat.v[PR_ATK] * 80u / 100u; }
static uint32_t dec_index(void) { return 30u + pat.v[PR_DEC] * 60u / 100u; }
static uint32_t rel_index(void) { return 26u + pat.v[PR_REL] * 70u / 100u; }
static uint32_t motor_index(void) { return 20u + pat.v[PR_MOTOR] * 65u / 100u; }   /* 30 ms .. 8 s */
static uint32_t tape_rate(uint32_t len) { return 44100u / length_div[len % LENGTHS]; }
static uint32_t tape_capacity_ds(uint32_t len) { return TAPE_N * 10u / tape_rate(len); }   /* in tenths of a second */
static uint32_t loop_ds(void)                   /* the loop now (the first take: so far), in tenths of a second */
{
    uint32_t L = taking ? head_pub : loop_len, r = tape_rate(pat.v[PR_LENGTH]);
    return L * 10u / r;
}

/* the wear a pass takes off a slice: so that, at normal speed, DECAY's time wears a tape away (about: the wear
 * speeds up as the tape thins and next to holes) */
static uint32_t wear_per_pass(void)
{
    uint32_t L = loop_len;
    if (!L) return 0;
    uint32_t T = decay_s[pat.v[PR_DECAY] % 101u];
    uint32_t per_s = 8388352u / (T * 3u);       /* (coating x 256 a second; x3: the speed-ups on average) */
    uint32_t loop_ms = L * length_div[pat.v[PR_LENGTH] % LENGTHS] * 10u / 441u;
    uint32_t w = (uint32_t)(((uint64_t)per_s * loop_ms * 4294967u) >> 32);   /* (x loop_ms / 1000) */
    return w ? w : 1u;
}

static void sound_publish(void)
{
    uint32_t bpm = bpm_now(), s = pat.v[PR_SOUND] % SOUNDS;
    sound = s;
    tone_q15 = pat.v[EPX(s, 0)] * 327;
    p2_q15 = pat.v[EPX(s, 1)] * 327;
    p3_q15 = pat.v[EPX(s, 2)] * 327;
    voices_q15 = pat.v[PR_VOL + s] * 327;
    atk_step = (int32_t)(32767u / blocks_of(time_ms[atk_index()]));
    if (!atk_step) atk_step = 1;
    dec_fall = (int32_t)fall_q24[dec_index()];
    sus_q15 = pat.v[PR_SUS] * 327;
    rel_fall = (int32_t)fall_q24[rel_index()];
    lfo_inc = lfo_mhz() * 97392u / 1000u;
    lfo_on_now = pat.v[PR_LFO_ON];
    lfo_depth_q15 = pat.v[PR_LFO_DEPTH] * 327;
    lfo_target = pat.v[PR_LFO_TGT];
    lfo_shape = pat.v[PR_LFO_SHAPE];
    rev_size_q15 = pat.v[PR_ROOM] * 327;
    rev_mix_q15 = pat.v[PR_SPACE] * 327;
    echo_len = (int32_t)echo_samples();
    echo_mix_q15 = pat.v[PR_ECHO] * 327;
    echo_fb_q15 = 6000 + pat.v[PR_ECHO] * 180;
    arp_on = pat.v[PR_ARP_ON];
    arp_pattern = pat.v[PR_ARP_PAT];
    arp_rate = pat.v[PR_ARP_RATE];
    arp_octaves = pat.v[PR_ARP_OCT];
    arp_gate_q8 = pat.v[PR_ARP_GATE] * 256u / 100u;
    fx_bpm = bpm;
    /* the tape */
    if (!loop_len && !taking) tape_div = length_div[pat.v[PR_LENGTH] % LENGTHS];   /* (only a fresh tape) */
    tape_st_target = tape_semis() * 256;
    {
        uint32_t f = fall_q24[motor_index()];   /* (a block's fall to 1/1000 in that time: the approach a block) */
        int32_t k = (int32_t)(32768u - (f >> 9));
        motor_k = k < 1 ? 1 : k;
    }
    flutter_q15 = pat.v[PR_FLUTTER] * 327;
    hiss_q15 = pat.v[PR_HISS] * 327;
    wear_real = pat.v[PR_WEAR];
    recoat_q15 = pat.v[PR_RECOAT] * 327;
    wear_q8 = wear_per_pass();
}

/* ---------------------------------------------------------------------------------------------- playing
 * A key or MIDI: its chord (or its note) to the voices, or into the held list the ARP plays from (ARP on). */
static uint8_t held_note[16], held_n;

static void held_publish(void)
{
    uint32_t m = 0;
    held_pub.n = 0;
    for (uint8_t i = 0; i < held_n && m < HELD_MAX; i++) {
        int32_t p[4];
        uint32_t c = chord_of(held_note[i], p);
        for (uint32_t k = 0; k < c && m < HELD_MAX; k++) held_pub.pitch[m++] = (int16_t)p[k];
    }
    held_pub.n = (uint8_t)m;
    held_seq++;
}
static void held_add(uint8_t note)
{
    for (uint8_t i = 0; i < held_n; i++) if (held_note[i] == note) return;
    if (held_n < 16u) held_note[held_n++] = note;
    held_publish();
}
static void held_remove(uint8_t note)
{
    for (uint8_t i = 0; i < held_n; i++)
        if (held_note[i] == note) { for (uint8_t j = i; j + 1u < held_n; j++) held_note[j] = held_note[j + 1u]; held_n--; break; }
    held_publish();
}

static uint8_t down_map[128 / 8];
static uint32_t down_count(void)
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < sizeof down_map; i++) for (uint8_t b = down_map[i]; b; b &= (uint8_t)(b - 1u)) n++;
    return n;
}
static void arp_take(uint8_t on, uint8_t note)
{
    uint8_t was_down = (down_map[note / 8u] >> (note % 8u)) & 1u;
    if (on && pat.v[PR_ARP_LATCH] && !down_count()) { held_n = 0; held_publish(); }
    if (on) down_map[note / 8u] |= (uint8_t)(1u << (note % 8u));
    else down_map[note / 8u] &= (uint8_t)~(1u << (note % 8u));
    if (on) held_add(note);
    else if (was_down && !pat.v[PR_ARP_LATCH]) held_remove(note);
}
static void arp_unlatch(void)
{
    uint8_t keep[16], n = 0;
    for (uint8_t i = 0; i < held_n; i++) if ((down_map[held_note[i] / 8u] >> (held_note[i] % 8u)) & 1u) keep[n++] = held_note[i];
    for (uint8_t i = 0; i < n; i++) held_note[i] = keep[i];
    held_n = n;
    held_publish();
}

static uint8_t sounding[128][4], sounding_n[128];   /* the MIDI notes a key sent out (its chord) */
static int32_t last_chord[4];
static uint32_t last_chord_n;

static void play(uint8_t on, uint8_t note)      /* a key or MIDI, through the ARP when it is on */
{
    uint32_t ch_out = midi_out_ch();
    note &= 127u;
    if (pat.v[PR_ARP_ON]) {
        arp_take(on, note);
        return;
    }
    if (on) {
        int32_t p[4];
        uint32_t c = chord_of(note, p);
        sounding_n[note] = (uint8_t)c;
        for (uint32_t k = 0; k < c; k++) {
            ev_send(EV_ON, (uint16_t)(note | k << 7), p[k]);
            uint8_t mn = (uint8_t)clampi((p[k] + 128) >> 8, 0, 127);
            sounding[note][k] = mn;
            midi_send(0x90u | ch_out, mn, 100u);
            last_chord[k] = p[k];
        }
        last_chord_n = c;
    } else {
        for (uint32_t k = 0; k < 4u; k++) ev_send(EV_OFF, (uint16_t)(note | k << 7), 0);
        for (uint32_t k = 0; k < sounding_n[note]; k++) midi_send(0x80u | ch_out, sounding[note][k], 0);
        sounding_n[note] = 0;
    }
}

static void all_off(void)
{
    held_n = 0;
    for (uint32_t i = 0; i < sizeof down_map; i++) down_map[i] = 0;
    held_publish();
    ev_send(EV_ALL_OFF, 0, 0);
}

static const char *message;
static uint32_t message_at;
static void say(const char *text) { message = text; message_at = fm1_ms; }

/* ---------------------------------------------------------------------------------------------- MIDI in */
static void live_note(uint32_t on, uint32_t note, uint32_t vel) { (void)vel; play((uint8_t)(on != 0), (uint8_t)note); }
static void live_panic(void) { all_off(); }
static void midi_cc(uint32_t n, uint32_t v)
{
    if (n == 1u) { pat.v[PR_LFO_DEPTH] = (uint8_t)(v * 100u / 127u); if (v) pat.v[PR_LFO_ON] = 1; }   /* the mod wheel */
    if (n == 20u) pat.v[EPX(pat.v[PR_SOUND] % SOUNDS, 0)] = (uint8_t)(v * 100u / 127u);              /* TONE */
    if (n == 21u) pat.v[PR_DECAY] = (uint8_t)(v * 100u / 127u);
    if (n == 22u) pat.v[PR_SPACE] = (uint8_t)(v * 100u / 127u);
    if (n == 23u) pat.v[PR_RECOAT] = (uint8_t)(v * 100u / 127u);
    if (n == 24u) pat.v[PR_FLUTTER] = (uint8_t)(v * 100u / 127u);
}

/* -------------------------------------------------------------------------------------------- the screen
 * As the family (LOOPHEADS, SWELL, ORRERY...): IBM Plex Mono, the title and the battery on top, the SOUND LINE under
 * it on every page, a picture, the four knobs numbered underneath, a hint at the bottom. REMANENCE's colours: the
 * oxide of the tape, the head's white, red for recording, a cold blue-grey for protected tape. */
#include "ui_font.h"
#include "remanence_boot_logo.h"

#define C_BG RGB(17, 21, 29)
#define C_INK RGB(236, 230, 214)
#define C_INK_DIM RGB(120, 118, 112)
#define C_OXIDE RGB(206, 124, 74)
#define C_OXIDE_DIM RGB(104, 64, 42)
#define C_RUST RGB(140, 84, 52)
#define C_RED RGB(255, 92, 72)
#define C_SEAL RGB(150, 176, 204)
#define C_OFF RGB(136, 142, 158)
#define C_RULE RGB(40, 46, 64)
#define C_GRAPH RGB(28, 34, 46)
#define UI_LEFT 15u
#define UI_WIDTH 210u
#define UI_FOOTER_Y 218u
#define UI_BATTERY_WIDTH 27u
#define LINE_Y 46u
#define PIC_Y 66u
#define PIC_H 64u
#define ROW_Y 136u
#define ROW_H 19u
#define BOOT_LOGO_MS 1800u

enum { P_HOME, P_FX, P_EDIT, P_ENV, P_LFO, P_ARP, P_SEQ, P_GLO };
static uint8_t glo_page2, sel_held, sel_used;

static void ui_text(uint32_t x, uint32_t y, uint32_t width, const felucca_font_t *font, const char *text, uint16_t color, int align)
{
    draw_text_box_bg(x, y, width, font, text, color, align, C_BG);
}
static void ui_divider(uint32_t y, uint16_t color) { lcd_fill(UI_LEFT, y, UI_WIDTH, 1, color); }
static void ui_footer(const char *hint, uint16_t color) { ui_text(UI_LEFT, UI_FOOTER_Y, UI_WIDTH, &UI_SMALL, hint, color, 1); }

static void ui_row(uint32_t knob, const char *label, const char *value, uint16_t value_colour)
{
    char n[3] = {(char)('1' + knob), ' ', 0};
    cv_begin(UI_WIDTH, UI_BODY.h, C_BG);
    if (*label || *value) {
        int32_t x = cv_text(0, 0, &UI_BODY, n, C_OFF, C_BG);
        if (*label) x = cv_text(x, 0, &UI_BODY, label, C_INK, C_BG);
        int32_t w = text_w(&UI_BODY, value);
        if (w <= (int32_t)UI_WIDTH - x) cv_text((int32_t)UI_WIDTH - w, 0, &UI_BODY, value, value_colour, C_BG);
        else cv_text((int32_t)UI_WIDTH - text_w(&UI_SMALL, value), ((int32_t)UI_BODY.h - (int32_t)UI_SMALL.h) / 2, &UI_SMALL, value, value_colour, C_BG);
    }
    cv_blit(UI_LEFT, ROW_Y + knob * ROW_H);
}

#if !BOARD_SMK37
static uint8_t read_battery_level(uint32_t now)
{
    static uint32_t last_read;
    static int32_t average;
    static uint8_t level = UINT8_MAX;
    if (now - last_read >= 250u) {
        last_read = now;
        int32_t raw = fm1_adc_read(FM1_ADC_BATT);
        if (raw > 0) {
            average = average ? average + (raw * 16 - average) / 4 : raw * 16;
            level = average >= 591 * 16 ? 3 : average >= 561 * 16 ? 2 : average >= 531 * 16 ? 1 : 0;
        }
    }
    return level;
}

static void draw_battery(uint8_t level)
{
    uint16_t outline = level == UINT8_MAX ? C_RULE : C_OFF;
    cv_begin(UI_BATTERY_WIDTH, 12, C_BG);
    cv_rect(0, 0, 24, 12, outline);
    cv_rect(1, 1, 22, 10, C_BG);
    cv_rect(24, 4, 3, 4, outline);
    if (level != UINT8_MAX)
        for (uint32_t i = 0; i < level; i++) cv_rect(3 + i * 6, 3, 5, 6, C_OXIDE);
    cv_blit(UI_LEFT + UI_WIDTH - UI_BATTERY_WIDTH, 17);
}
#endif

static void draw_boot_logo(void)
{
    lcd_fill(0, 0, 240, 240, C_BG);
    uint32_t run = 0, remaining = 0;
    uint16_t color = 0;
    for (uint32_t y = 0; y < BOOT_LOGO_HEIGHT; y += cv_h) {
        cv_begin(BOOT_LOGO_WIDTH, BOOT_LOGO_HEIGHT - y, C_BG);
        uint16_t *pixel = cv_px;
        uint32_t pixels = cv_w * cv_h;
        while (pixels) {
            if (!remaining) {
                remaining = boot_logo_runs[run++];
                color = swap16(boot_logo_runs[run++]);
            }
            uint32_t count = remaining < pixels ? remaining : pixels;
            remaining -= count;
            pixels -= count;
            while (count--) *pixel++ = color;
        }
        cv_blit(BOOT_LOGO_X, BOOT_LOGO_Y + y);
    }
    ui_text(UI_LEFT, 214, UI_WIDTH, &UI_SMALL, "v" APP_VER, C_OFF, 1);
}

static void fmt(char *b, int32_t v, const char *unit) { put_str(put_num(b, v, 0), unit); }
static void fmt_ms(char *b, uint32_t ms)
{
    if (ms < 1000u) { fmt(b, (int32_t)ms, " MS"); return; }
    char *p = put_num(b, (int32_t)(ms / 1000u), 0);
    if (ms < 10000u && ms % 1000u) { *p++ = '.'; *p++ = (char)('0' + ms % 1000u / 100u); }
    put_str(p, " S");
}
static void fmt_hz(char *b, uint32_t mhz)
{
    char *p;
    if (mhz < 1000u) { p = put_str(b, "0."); *p++ = (char)('0' + mhz / 100u); *p++ = (char)('0' + mhz / 10u % 10u); put_str(p, " HZ"); return; }
    p = put_num(b, (int32_t)(mhz / 1000u), 0);
    *p++ = '.'; *p++ = (char)('0' + mhz % 1000u / 100u);
    put_str(p, " HZ");
}
static char *put_ds(char *b, uint32_t ds)       /* tenths of a second: "12.4 S" */
{
    char *p = put_num(b, (int32_t)(ds / 10u), 0);
    *p++ = '.'; *p++ = (char)('0' + ds % 10u);
    return put_str(p, " S");
}
static char *put_minutes(char *b, uint32_t s)   /* "45 S", "4 MIN", "1 H" */
{
    if (s < 90u) return put_str(put_num(b, (int32_t)s, 0), " S");
    if (s < 3600u) return put_str(put_num(b, (int32_t)((s + 30u) / 60u), 0), " MIN");
    return put_str(b, "1 HOUR");
}
static char *put_note(char *b, int32_t pitch)   /* "A3" (the nearest note, CONCERT taken out) */
{
    int32_t n = (pitch - set.concert * 256 / 100 + 128) >> 8;
    if (n < 0) n = 0;
    char *p = put_str(b, pc_names[n % 12]);
    return put_num(p, n / 12 - 1, 0);
}

static void cv_disc(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    for (int32_t dy = -r; dy <= r; dy++)
        for (int32_t dx = -r; dx <= r; dx++)
            if (dx * dx + dy * dy <= r * r + r / 2) cv_pset(cx + dx, cy + dy, c);
}
static uint32_t isqrt32(uint32_t v)
{
    uint32_t r = 0, b = 1u << 30;
    while (b > v) b >>= 2;
    while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; }
    return r;
}
static uint16_t blend(uint16_t a, uint16_t b, int32_t t)   /* RGB565: a .. b, t 0 .. 256 */
{
    t = clampi(t, 0, 256);
    int32_t ra = a >> 11, ga = (a >> 5) & 63, ba = a & 31, rb = b >> 11, gb = (b >> 5) & 63, bb = b & 31;
    return (uint16_t)(((ra + (rb - ra) * t / 256) << 11) | ((ga + (gb - ga) * t / 256) << 5) | (ba + (bb - ba) * t / 256));
}

/* --- values as words */
static int32_t speed_x100(int32_t st_q8) { return (int32_t)((ratio_q16(st_q8) * 100u + 32768u) >> 16); }
static char *put_speed(char *b, int32_t st_q8)  /* "1.26 X", "1/4 X" */
{
    int32_t x = speed_x100(st_q8);
    if (x >= 100 || !(st_q8 % 3072 == 0)) {
        char *p = put_num(b, x / 100, 0);
        *p++ = '.'; *p++ = (char)('0' + x / 10 % 10); *p++ = (char)('0' + x % 10);
        return put_str(p, " X");
    }
    return put_str(put_num(put_str(b, "1/"), 1 << (-st_q8 / 3072), 0), " X");
}
static void fmt_param(char *b, uint8_t id)
{
    uint8_t v = pat.v[id];
    switch (id) {
    case PR_SOUND: put_str(b, sound_names[v % SOUNDS]); return;
    case PR_CHORD: put_str(b, chord_names[v % CHORDS]); return;
    case PR_ATK: fmt_ms(b, time_ms[atk_index()]); return;
    case PR_DEC: fmt_ms(b, time_ms[dec_index()]); return;
    case PR_REL: fmt_ms(b, time_ms[rel_index()]); return;
    case PR_ECHO_TIME: put_str(b, echo_time_names[v % ECHO_TIMES]); return;
    case PR_ECHO: if (!v) put_str(b, "OFF"); else fmt(b, v, "%"); return;
    case PR_LFO_TGT: put_str(b, lfo_target_names[v % LFO_TARGETS]); return;
    case PR_LFO_RATE: fmt_hz(b, lfo_mhz()); return;
    case PR_LFO_SHAPE: put_str(b, lfo_shape_names[v % LFO_SHAPES]); return;
    case PR_ARP_PAT: put_str(b, arp_pattern_names[v % ARP_PATTERNS]); return;
    case PR_ARP_RATE: put_str(b, arp_rate_names[v % ARP_RATES]); return;
    case PR_ARP_OCT: fmt(b, v, v == 1u ? " OCTAVE" : " OCTAVES"); return;
    case PR_DECAY: put_minutes(b, decay_s[v % 101u]); return;
    case PR_RECOAT:
        if (!v) put_str(b, "BALD STAYS");
        else if (v >= 100u) put_str(b, "FULL");
        else fmt(b, v, "%");
        return;
    case PR_WEAR: put_str(b, v ? "REAL" : "FIXED"); return;
    case PR_LENGTH: put_str(put_str(put_ds(b, tape_capacity_ds(v)), " "), length_names[v % LENGTHS]); return;
    case PR_MOTOR: fmt_ms(b, time_ms[motor_index()]); return;
    case PR_FLUTTER: case PR_HISS: if (!v) put_str(b, "OFF"); else fmt(b, v, "%"); return;
    default:
        if (id >= PR_EP && id < PR_EP + 3u * SOUNDS && (id - PR_EP) / 3u == S_ORGAN && (id - PR_EP) % 3u == 0) {
            static const char *const reg[REGISTRATIONS] = {"FLUTE", "SOFT", "MELLOW", "CHAPEL", "BRIGHT", "FULL", "REED", "TUTTI"};
            put_str(b, reg[(uint32_t)v * (REGISTRATIONS - 1u) / 100u]);
            return;
        }
        fmt(b, v, "%");
        return;
    }
}
static const char *param_label(uint8_t id)
{
    if (id >= PR_EP && id < PR_EP + 3u * SOUNDS) return ep_names[(id - PR_EP) / 3u][(id - PR_EP) % 3u];
    switch (id) {
    case PR_SOUND: return "SOUND";
    case PR_CHORD: return "CHORD";
    case PR_VOL: case PR_VOL + 1: case PR_VOL + 2: return "VOLUME";
    case PR_ATK: return "ATTACK";
    case PR_DEC: return "DECAY";
    case PR_SUS: return "SUSTAIN";
    case PR_REL: return "RELEASE";
    case PR_ROOM: return "ROOM";
    case PR_SPACE: return "SPACE";
    case PR_ECHO_TIME: return "ECHO TIME";
    case PR_ECHO: return "ECHO";
    case PR_LFO_TGT: return "TARGET";
    case PR_LFO_RATE: case PR_ARP_RATE: return "RATE";
    case PR_LFO_DEPTH: return "DEPTH";
    case PR_LFO_SHAPE: return "SHAPE";
    case PR_LFO_ON: return "LFO";
    case PR_ARP_PAT: return "PATTERN";
    case PR_ARP_OCT: return "RANGE";
    case PR_ARP_GATE: return "GATE";
    case PR_DECAY: return "DECAY";
    case PR_RECOAT: return "RECOAT";
    case PR_WEAR: return "WEAR";
    case PR_LENGTH: return "LENGTH";
    case PR_MOTOR: return "MOTOR";
    case PR_FLUTTER: return "FLUTTER";
    case PR_HISS: return "HISS";
    default: return "ARP";
    }
}

/* --- the tape's state, in words */
static uint32_t coat_pct(void)                  /* the coating left, over the loop (%) */
{
    uint32_t L = loop_len;
    if (!L) return 100u;
    uint32_t n = slice_of(L - 1u) + 1u, sum = 0;
    for (uint32_t s = 0; s < n && s < NSLICE; s++) sum += coat[s];
    return (sum / n * 100u + 16383u) / 32767u;
}
static const char *tape_state(uint16_t *c)
{
    if (taking) { *c = C_RED; return "RECORDING"; }
    if (!loop_len) { *c = rec_arm ? C_RED : C_OFF; return rec_arm ? "REC: PLAY SOMETHING" : "EMPTY TAPE"; }
    if (protect) { *c = C_SEAL; return "PROTECTED"; }
    if (!motor_on) { *c = C_OFF; return motor_pub ? "WINDING DOWN" : "STOPPED"; }
    if (rec_arm) { *c = C_RED; return "REC ON TOP"; }
    if (!coat_pct()) { *c = C_OFF; return "WORN AWAY"; }
    *c = C_OXIDE;
    return "PLAYING";
}

/* --- the SOUND LINE, on every page: the sound's name, CHORDS, the protect seal, the output level */
static void draw_sound_line(void)
{
    char b[32];
    cv_begin(UI_WIDTH, 16, C_BG);
    int32_t x = cv_text(0, 1, &UI_SMALL, factory_names[preset % FACTORY], C_INK, C_BG);
    const char *ch = set.chords ? chord_names[pat.v[PR_CHORD] % CHORDS] : "";
    if (*ch && x + 8 + text_w(&UI_SMALL, ch) < (int32_t)UI_WIDTH - 46) cv_text(x + 8, 1, &UI_SMALL, ch, C_OXIDE, C_BG);
    (void)b;
    int32_t sx = (int32_t)UI_WIDTH - 38, sy = 8;     /* a little reel: oxide while the tape plays, sealed when protected */
    uint16_t rc = protect ? C_SEAL : loop_len && motor_on ? C_OXIDE : C_INK_DIM;
    cv_disc(sx, sy, 5, rc);
    cv_disc(sx, sy, 2, C_BG);
    if (rec_arm || taking) cv_disc(sx, sy, 1, C_RED);
    int32_t w = 26, x0 = (int32_t)UI_WIDTH - w, lv = clampi(out_lev_pub * w / 20000, 0, w);
    cv_rect(x0, 6, w, 5, C_GRAPH);
    cv_rect(x0, 6, lv, 5, lim_pub < 24000 ? C_RED : C_OXIDE_DIM);
    cv_rect(x0 + 12000 * w / 20000, 3, 1, 11, C_OFF);
    cv_blit(UI_LEFT, LINE_Y);
}

/* --- the tape ring: the loop as four rings of oxide grains (as the logo). Each grain is a part of the loop: it stays
 * while that part keeps its coating, and goes as it flakes. The head: the mark at the top; the loop turns under it. */
#define RING_N 96
static void draw_tape_ring(int32_t cx, int32_t cy, int32_t r)
{
    uint32_t L = taking ? head_pub : loop_len;
    if (!L || taking) {                         /* empty tape (and the first take's tape still to come): dots */
        for (int32_t k = 0; k < RING_N; k += 2) {
            uint32_t a = (uint32_t)k * (0xFFFFFFFFu / RING_N);
            cv_pset(cx + sinq(a) * r / 32768, cy - cosq(a) * r / 32768, rec_arm ? C_RED : C_RULE);
        }
    }
    if (L) {
        uint32_t span = taking ? TAPE_N : L, head = taking ? 0 : head_pub;
        for (int32_t k = 0; k < RING_N; k++) {
            /* the part of the loop at this angle (the head at the top: what is there now) */
            uint32_t pos = span * (uint32_t)k / RING_N;   /* (span < 2^18, k < 96: no overflow) */
            uint32_t i = taking ? pos : (head + pos) % L;
            if (taking && i >= L) continue;
            uint32_t s = slice_of(i);
            int32_t c = coat[s < NSLICE ? s : 0];
            uint16_t col = protect ? blend(C_SEAL, C_OXIDE, 120) : blend(C_RUST, C_OXIDE, 256 - dull[s < NSLICE ? s : 0]);
            if (taking) col = C_INK;
            uint32_t a = (uint32_t)k * (0xFFFFFFFFu / RING_N);
            int32_t sx = sinq(a), cy2 = cosq(a);
            for (int32_t q = 0; q < 4; q++) {
                int32_t g = (int32_t)(hash32((uint32_t)k * 4u + (uint32_t)q + s * 977u) >> 17);   /* the grain's strength */
                if (c < g) continue;
                int32_t rr = r - 6 + q * 4;
                cv_pset(cx + sx * rr / 32768, cy - cy2 * rr / 32768, col);
                if (c > 26000) cv_pset(cx + sx * rr / 32768 + 1, cy - cy2 * rr / 32768, col);
            }
        }
    }
    if (protect) {                              /* sealed: a thin ring round it */
        for (int32_t k = 0; k < 140; k++) {
            uint32_t a = (uint32_t)k * (0xFFFFFFFFu / 140u);
            cv_pset(cx + sinq(a) * (r + 6) / 32768, cy - cosq(a) * (r + 6) / 32768, blend(C_BG, C_SEAL, 150));
        }
    }
    uint16_t hc = rec_arm || taking ? C_RED : C_INK;
    cv_rect(cx - 1, cy - r - 10, 3, 6, hc);    /* the head */
    if (taking) {                               /* the first take: it goes round as it records */
        uint32_t a = head_pub * (0xFFFFFFFFu / TAPE_N);
        cv_disc(cx + sinq(a) * (r + 2) / 32768, cy - cosq(a) * (r + 2) / 32768, 2, C_RED);
    }
}

/* --- HOME: the tape ring, and the tape in words */
static void draw_home_pic(void)
{
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    draw_tape_ring(31, 36, 24);
    char b[32];
    uint16_t c;
    int32_t tx = 72;
    const char *st = tape_state(&c);
    cv_text(tx, 0, &UI_SMALL, st, c, C_BG);
    if (loop_len || taking) {
        char *p = put_ds(b, loop_ds());
        if (!taking) put_num(put_str(p, "  PASS "), (int32_t)passes, 0);
        cv_text(tx, 14, &UI_SMALL, b, C_INK, C_BG);
        if (!taking) {
            fmt(b, (int32_t)coat_pct(), "% COATING");
            cv_text(tx, 28, &UI_SMALL, b, C_OXIDE, C_BG);
        }
    } else {
        cv_text(tx, 14, &UI_SMALL, "REC: RECORD", C_OFF, C_BG);
        put_str(put_ds(put_str(b, "UP TO "), tape_capacity_ds(pat.v[PR_LENGTH])), "");
        cv_text(tx, 28, &UI_SMALL, b, C_OFF, C_BG);
    }
    char *p = put_str(put_str(b, "KEY "), pc_names[key_pc()]);
    if (set.tape_oct) put_str(put_num(put_str(p, "  OCT "), set.tape_oct, 1), "");
    cv_text(tx, 46, &UI_SMALL, b, set.tape_semi || set.tape_oct ? C_INK : C_OFF, C_BG);
    cv_blit(UI_LEFT, PIC_Y);
}

static void param_row(uint32_t knob, uint8_t id, uint16_t colour)
{
    char v[24];
    fmt_param(v, id);
    ui_row(knob, param_label(id), v, colour);
}

static void draw_home_rows(void)
{
    param_row(0, PR_SOUND, C_OXIDE);
    param_row(1, (uint8_t)EPX(pat.v[PR_SOUND] % SOUNDS, 0), C_INK);
    param_row(2, PR_DECAY, C_OXIDE);
    param_row(3, PR_SPACE, C_INK);
}

/* --- EDIT: the sound's wave, and the chord a finger plays now */
static void draw_edit_pic(void)
{
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    uint32_t s = pat.v[PR_SOUND] % SOUNDS;
    int32_t tone = pat.v[EPX(s, 0)] * 327, p3 = pat.v[EPX(s, 2)] * 327;
    cv_text(0, 0, &UI_SMALL, sound_names[s], C_OXIDE, C_BG);
    /* the wave: two cycles */
    int32_t wx = 0, ww = 118, top = 16, h = PIC_H - 18, mid = top + h / 2, prev = mid;
    pd_t pa, pb;
    pd_setup(&pa, 60 * 256, s == S_ENSEMBLE ? 6000 + mul15(tone, 25000) : 3000 + mul15(tone, 28000));
    pd_setup(&pb, 60 * 256, 4000 + mul15(tone, 20000));
    cv_rect(wx, mid, ww, 1, C_RULE);
    for (int32_t x = 0; x < ww; x++) {
        uint32_t ph = (uint32_t)x * (0xFFFFFFFFu / (uint32_t)ww) * 2u;
        int32_t y;
        if (s == S_ORGAN) {
            uint32_t r = (uint32_t)tone * (REGISTRATIONS - 1u) >> 15;
            uint32_t bph = ph >> 1;
            y = 0;
            for (uint32_t k = 0; k < 5u; k++) y += mul15(sinq(bph * harm_mul[k]), registration[r][k] * 768);
        } else {
            int32_t x1 = pd_saw(&pa, ph), x2 = s == S_ENSEMBLE ? pd_reso(&pb, ph) : pd_saw(&pb, ph + (1u << 25));
            y = x1 + mul15(x2 - x1, s == S_ENSEMBLE ? p3 : p3 >> 1);
        }
        y = mid - clampi(y, -32767, 32767) * (h / 2 - 1) / 32768;
        if (x) cv_line(wx + x - 1, prev, wx + x, y, C_INK);
        prev = y;
    }
    /* the chord: its notes, as a finger plays them now */
    int32_t cx = 132;
    cv_text(cx, 0, &UI_SMALL, set.chords ? chord_names[pat.v[PR_CHORD] % CHORDS] : "CHORDS OFF", set.chords ? C_OXIDE : C_OFF, C_BG);
    if (set.chords) {
        int32_t p[4];
        int32_t keep = chord_center;
        uint32_t n = chord_of(60, p);
        chord_center = keep;
        for (uint32_t i = 1; i < n; i++) { int32_t t = p[i], j = (int32_t)i - 1; while (j >= 0 && p[j] > t) { p[j + 1] = p[j]; j--; } p[j + 1] = t; }
        for (uint32_t i = 0; i < n; i++) {     /* (a row each, the lowest at the bottom: they never overlap) */
            int32_t y = PIC_H - 7 - (int32_t)i * 12;
            char b[8];
            put_note(b, p[i]);
            cv_disc(cx + 4, y, 3, C_OXIDE);
            cv_text(cx + 12, y - 6, &UI_SMALL, b, C_INK, C_BG);
        }
    } else cv_text(cx, 20, &UI_SMALL, "SEL: ON", C_OFF, C_BG);
    cv_blit(UI_LEFT, PIC_Y);
}

static void draw_edit_rows(void)
{
    uint32_t s = pat.v[PR_SOUND] % SOUNDS;
    for (uint32_t k = 0; k < 3u; k++) param_row(k, (uint8_t)EPX(s, k), C_INK);
    param_row(3, (uint8_t)(PR_VOL + s), C_INK);
}

/* --- ENV: a note held for two seconds, then let go */
static void draw_env_pic(void)
{
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    int32_t W = (int32_t)UI_WIDTH, base = PIC_H - 2, H = PIC_H - 16;
    uint32_t atk_ms = time_ms[atk_index()];
    int64_t a = 0, sus = (int64_t)pat.v[PR_SUS] * ((int64_t)1 << 24) / 100;
    uint32_t dfall = fall_q24[dec_index()], rfall = fall_q24[rel_index()];
    cv_rect(0, base, W, 1, C_RULE);
    for (int32_t x = 0; x < W; x++) {
        uint32_t t_ms = (uint32_t)x * 4000u / (uint32_t)W;
        if (t_ms < atk_ms && t_ms < 2000u) a = (int64_t)((t_ms << 16) / atk_ms) << 8;
        else if (t_ms < 2000u) { for (uint32_t k = 0; k < 52u; k++) a = a > sus ? sus + (((a - sus) * dfall) >> 24) : sus; }
        else for (uint32_t k = 0; k < 52u; k++) a = (a * rfall) >> 24;   /* (a pixel: 19 ms, 52 blocks) */
        int32_t h = (int32_t)((a * H) >> 24);
        if (h) cv_rect(x, base - h, 1, h, blend(C_GRAPH, C_OXIDE, 90 + h * 140 / H));
    }
    cv_rect(W / 2, 12, 1, PIC_H - 14, C_RULE);
    cv_text(0, 0, &UI_SMALL, "HELD", C_OFF, C_BG);
    cv_text(W / 2 + 4, 0, &UI_SMALL, "LET GO", C_OFF, C_BG);
    cv_blit(UI_LEFT, PIC_Y);
}

/* --- FX: the room (an arch, wider for a bigger ROOM, filled by SPACE) and the echo's repeats */
static void draw_fx_pic(void)
{
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    int32_t base = PIC_H - 4, W = (int32_t)UI_WIDTH;
    int32_t r = 14 + pat.v[PR_ROOM] * 28 / 100, cx = 50;
    uint16_t c = blend(C_GRAPH, C_OXIDE, 60 + pat.v[PR_SPACE] * 196 / 100);
    for (int32_t dx = -r; dx <= r; dx++) {
        int32_t hgt = (int32_t)isqrt32((uint32_t)(r * r - dx * dx));
        cv_rect(cx + dx, base - hgt, 1, 2, c);
    }
    cv_rect(0, base, W, 1, C_RULE);
    int32_t step = 10 + pat.v[PR_ECHO_TIME] * 4, x = 108, h = 26;
    cv_rect(x, base - h, 5, h, C_INK);
    x += step;
    h = 4 + 22 * pat.v[PR_ECHO] / 100;
    int32_t fb = 6000 + pat.v[PR_ECHO] * 180;
    for (uint32_t k = 0; k < 12u && x < W - 5 && h > 1 && pat.v[PR_ECHO]; k++) {
        cv_rect(x, base - h, 5, h, C_OXIDE);
        x += step;
        h = h * fb >> 15;
    }
    cv_text(0, 0, &UI_SMALL, "SPACE", C_OFF, C_BG);
    cv_text(108, 0, &UI_SMALL, "ECHO", C_OFF, C_BG);
    cv_blit(UI_LEFT, PIC_Y);
}

/* --- LFO: its shape, a dot where it is */
static int32_t lfo_shape_at(uint32_t ph, uint8_t shape)
{
    switch (shape) {
    case LS_TRIANGLE: { int32_t t = (int32_t)(ph >> 16); return t < 32768 ? t * 2 - 32767 : (65535 - t) * 2 - 32767; }
    case LS_SQUARE: return ph < 0x80000000u ? 32767 : -32767;
    case LS_RANDOM: { uint32_t s = (ph >> 29) * 2654435761u; return (int32_t)(s >> 16) - 32768; }
    default: return sinq(ph);
    }
}
static void draw_lfo_pic(void)
{
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    uint8_t shape = pat.v[PR_LFO_SHAPE];
    int32_t mid = PIC_H / 2, depth = pat.v[PR_LFO_ON] ? pat.v[PR_LFO_DEPTH] : 0, prev = mid, amp = depth ? 4 + depth * 24 / 100 : 14;
    uint16_t c = depth ? C_INK : C_INK_DIM;
    for (uint32_t x = 0; x < UI_WIDTH; x++) {
        int32_t y = mid - lfo_shape_at(x * (0xFFFFFFFFu / UI_WIDTH), shape) * amp / 32768;
        if (x) cv_line((int32_t)x - 1, prev, (int32_t)x, y, c);
        prev = y;
    }
    uint32_t ph = lfo_ph_pub;
    int32_t x = (int32_t)((ph >> 16) * UI_WIDTH >> 16);
    cv_disc(x, mid - lfo_shape_at(ph, shape) * amp / 32768, 3, C_OXIDE);
    cv_blit(UI_LEFT, PIC_Y);
}

/* --- ARP: the notes it plays as a row of steps, the one sounding lit */
static void draw_arp_pic(void)
{
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    uint32_t n = held_pub.n, oct = pat.v[PR_ARP_OCT], len = n * oct;
    if (!pat.v[PR_ARP_ON]) cv_text(0, 20, &UI_SMALL, "ARP: START (THEN HOLD KEYS)", C_OXIDE, C_BG);
    else if (!n) cv_text(0, 20, &UI_SMALL, "HOLD SOME KEYS", C_OFF, C_BG);
    else {
        if (len > 24u) len = 24u;
        int32_t cw = (int32_t)UI_WIDTH / (int32_t)(len ? len : 1u);
        if (cw > 24) cw = 24;
        int32_t srt[HELD_MAX];
        for (uint32_t i = 0; i < n; i++) srt[i] = held_pub.pitch[i];
        if (pat.v[PR_ARP_PAT] != AP_ORDER)
            for (uint32_t i = 1; i < n; i++) { int32_t t = srt[i], j = (int32_t)i - 1; while (j >= 0 && srt[j] > t) { srt[j + 1] = srt[j]; j--; } srt[j + 1] = t; }
        int32_t lo = 0x7FFFFFFF, hi = -0x7FFFFFFF;
        for (uint32_t i = 0; i < n; i++) { if (srt[i] < lo) lo = srt[i]; if (srt[i] > hi) hi = srt[i]; }
        hi += 3072 * ((int32_t)oct - 1);
        for (uint32_t i = 0; i < len; i++) {
            int32_t p = srt[i % n] + 3072 * (int32_t)(i / n);
            int32_t y = PIC_H - 6 - (p - lo) * (PIC_H - 24) / (hi - lo ? hi - lo : 1);
            uint8_t cur = arp_step_pub == (int32_t)i;
            cv_rect((int32_t)i * cw + 1, y, cw - 2, 5, cur ? C_INK : C_OXIDE_DIM);
        }
        cv_text(0, 0, &UI_SMALL, set.chords ? "THE CHORDS, A NOTE AT A TIME" : "THE HELD NOTES", C_OFF, C_BG);
    }
    cv_blit(UI_LEFT, PIC_Y);
}

/* --- SEQ: the tape laid out flat, from its start to its end: how much coating each part has left (the height), how
 * dull it is (the colour), the head going along it */
static void draw_seq_pic(void)
{
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    char b[32];
    uint16_t c;
    const char *st = tape_state(&c);
    cv_text(0, 0, &UI_SMALL, st, c, C_BG);
    uint32_t L = taking ? head_pub : loop_len, W = UI_WIDTH, top = 16, H = PIC_H - top - 2;
    if (loop_len || taking) {
        char *p = put_ds(b, loop_ds());
        if (!taking) put_str(put_num(put_str(p, "  "), (int32_t)coat_pct(), 0), "%");
        cv_text((int32_t)W - text_w(&UI_SMALL, b), 0, &UI_SMALL, b, C_INK, C_BG);
    } else {
        put_ds(put_str(b, "UP TO "), tape_capacity_ds(pat.v[PR_LENGTH]));
        cv_text((int32_t)W - text_w(&UI_SMALL, b), 0, &UI_SMALL, b, C_OFF, C_BG);
    }
    cv_rect(0, (int32_t)(top + H), (int32_t)W, 1, C_RULE);
    uint32_t span = taking ? TAPE_N : L;
    for (uint32_t x = 0; x < W && span; x++) {
        uint32_t i = span * x / W;              /* (span < 2^18, x < 210: no overflow) */
        if (i >= L) continue;
        uint32_t s = slice_of(i);
        int32_t cc = coat[s < NSLICE ? s : 0];
        int32_t h = (int32_t)(cc * (int32_t)H / 32767);
        /* the grains that have dropped: gaps in the bar */
        uint16_t col = taking ? C_INK : protect ? blend(C_SEAL, C_OXIDE, 120) : blend(C_RUST, C_OXIDE, 256 - dull[s < NSLICE ? s : 0]);
        for (int32_t y = 0; y < h; y++) {
            int32_t g = (int32_t)(hash32(x * 131u + (uint32_t)y * 7u + s * 977u) >> 17);
            if (cc < 30000 && (cc * 2 - g) < 0) continue;
            cv_pset((int32_t)x, (int32_t)(top + H) - 1 - y, col);
        }
    }
    if (L && span) {
        uint32_t hx = (taking ? head_pub : head_pub % (L ? L : 1u)) * W / span;
        cv_rect((int32_t)hx, (int32_t)top - 2, 1, (int32_t)H + 3, rec_arm || taking ? C_RED : C_INK);
    }
    cv_blit(UI_LEFT, PIC_Y);
}

static void draw_seq_rows(void)
{
    param_row(0, PR_DECAY, C_OXIDE);
    param_row(1, PR_RECOAT, pat.v[PR_RECOAT] ? C_INK : C_OFF);
    param_row(2, PR_WEAR, C_INK);
    param_row(3, PR_LENGTH, loop_len || taking ? C_OFF : C_INK);
}

/* --- GLO: the tape's key and octave, its speed, two reels turning at it */
static uint32_t reel_angle;
static void draw_glo_pic(void)
{
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    if (glo_page2) {
        char b[24];
        fmt(b, (int32_t)bpm_now(), clk_ext() ? " BPM MIDI" : " BPM");
        cv_text(0, 6, &UI_LARGE, b, C_INK, C_BG);
        cv_text(0, 44, &UI_SMALL, "THE ARP'S TEMPO AND THE ECHO'S", C_OFF, C_BG);
        cv_blit(UI_LEFT, PIC_Y);
        return;
    }
    char b[24];
    int32_t x = cv_text(0, 0, &UI_LARGE, pc_names[key_pc()], C_OXIDE, C_BG);
    put_str(put_num(b, set.tape_semi, 1), set.tape_semi == 1 || set.tape_semi == -1 ? " SEMITONE" : " SEMITONES");
    cv_text(x + 8, 2, &UI_SMALL, set.tape_semi ? b : "THE KEY OF C", C_INK, C_BG);
    char *p = put_str(b, "OCTAVE ");
    if (set.tape_oct) put_num(p, set.tape_oct, 1); else put_str(p, "0");
    cv_text(x + 8, 16, &UI_SMALL, b, set.tape_oct ? C_INK : C_OFF, C_BG);
    put_str(put_speed(put_str(b, "TAPE "), speed_st_pub), "");
    cv_text(0, 38, &UI_SMALL, b, C_INK, C_BG);
    cv_text(0, 52, &UI_SMALL, scales[scale_now.scale].name, C_OFF, C_BG);
    /* the tape between them: off the left reel's pack, round a guide, over the head, round a guide, onto the right */
    if (loop_len || taking) {
        static const int8_t path[5][2] = {{-7, 6}, {-14, 24}, {23, 24}, {60, 24}, {54, 10}};   /* (from the left reel's centre) */
        for (int32_t k = 0; k + 1 < 5; k++)
            for (int32_t w = 0; w < 2; w++)
                cv_line(140 + path[k][0], 34 + path[k][1] + w, 140 + path[k + 1][0], 34 + path[k + 1][1] + w, C_RUST);
        uint32_t ph = reel_angle >> 27;         /* (marks on the tape, moving as it runs) */
        for (int32_t x = 126 + (int32_t)(ph % 6u); x < 200; x += 6) cv_pset(x, 58, C_OXIDE);
        cv_rect(160, 59, 7, 4, C_INK);          /* the head */
        cv_disc(126, 58, 2, C_OFF);             /* the guides */
        cv_disc(200, 58, 2, C_OFF);
    }
    /* two reels, turning as fast as the tape runs */
    for (int32_t r = 0; r < 2; r++) {
        int32_t cx = 140 + r * 46, cy = 34, rad = 19;
        for (int32_t k = 0; k < 48; k++) {
            uint32_t a = (uint32_t)k * (0xFFFFFFFFu / 48u);
            cv_pset(cx + sinq(a) * rad / 32768, cy - cosq(a) * rad / 32768, C_OFF);
        }
        cv_disc(cx, cy, r ? 13 : 9, r ? C_OXIDE_DIM : C_RUST);
        for (int32_t k = 0; k < 3; k++) {
            uint32_t a = reel_angle + (uint32_t)k * 0x55555555u;
            cv_line(cx, cy, cx + sinq(a) * 6 / 32768, cy - cosq(a) * 6 / 32768, C_INK);
        }
        cv_disc(cx, cy, 1, C_INK);
    }
    cv_blit(UI_LEFT, PIC_Y);
}

static void draw_glo_rows(void)
{
    char v[24];
    if (glo_page2) {
        fmt(v, (int32_t)bpm_now(), clk_ext() ? " MIDI" : " BPM");
        ui_row(0, "TEMPO", v, C_INK);
        put_str(put_num(v, set.concert, 1), " CENTS");
        ui_row(1, "CONCERT", set.concert ? v : "A = 440", set.concert ? C_OXIDE : C_INK);
        if (set.ch) fmt(v, set.ch, "");
        ui_row(2, "MIDI CH", set.ch ? v : "OMNI", C_INK);
        ui_row(3, "SYNC", set.sync_int ? "INTERNAL" : "AUTO", C_INK);
        return;
    }
    const char *sn = scales[scale_now.scale].name;
    uint32_t len = 0;
    while (sn[len]) len++;
    ui_row(0, len > 12u ? "" : "SCALE", sn, C_OXIDE);
    param_row(1, PR_MOTOR, C_INK);
    param_row(2, PR_FLUTTER, pat.v[PR_FLUTTER] ? C_INK : C_OFF);
    param_row(3, PR_HISS, pat.v[PR_HISS] ? C_INK : C_OFF);
}

/* ------------------------------------------------------------------------------------- knobs and keys */
static int32_t step_clamp(int32_t v, int32_t d, int32_t lo, int32_t hi)
{
    v += d;
    return v < lo ? lo : v > hi ? hi : v;
}

static void param_turn(uint8_t id, int32_t d)
{
    if (!d || id >= NPARAM) return;
    if (id == PR_LENGTH && (loop_len || taking)) { say("LENGTH: ERASE THE TAPE FIRST (HOLD REC)"); return; }
    uint8_t before = pat.v[id];
    pat.v[id] = (uint8_t)step_clamp(before, d * pdef[id].step, pdef[id].lo, pdef[id].hi);
    if (id == PR_LFO_DEPTH && d > 0) pat.v[PR_LFO_ON] = 1;
    if (id == PR_CHORD && pat.v[id] != before) held_publish();
}

static int8_t knob_param(uint8_t page, uint32_t k)   /* the setting a knob turns on a page (-1: not a sound's) */
{
    switch (page) {
    case P_HOME: { static const uint8_t h[4] = {PR_SOUND, 0, PR_DECAY, PR_SPACE}; return (int8_t)(k == 1u ? EPX(pat.v[PR_SOUND] % SOUNDS, 0) : h[k]); }
    case P_FX: return (int8_t)(PR_ROOM + k);
    case P_EDIT: return (int8_t)(k == 3u ? PR_VOL + pat.v[PR_SOUND] % SOUNDS : EPX(pat.v[PR_SOUND] % SOUNDS, k));
    case P_ENV: return (int8_t)(PR_ATK + k);
    case P_LFO: return (int8_t)(PR_LFO_TGT + k);
    case P_ARP: return (int8_t)(PR_ARP_PAT + k);
    case P_SEQ: return (int8_t)(PR_DECAY + k);
    default: return !glo_page2 && k ? (int8_t)(PR_MOTOR + k - 1u) : -1;
    }
}

static void edit_page(uint8_t page, const int32_t s[4])
{
    for (uint32_t k = 0; k < 4u; k++) {
        if (!s[k]) continue;
        int8_t id = knob_param(page, k);
        if (id >= 0) { param_turn((uint8_t)id, s[k]); continue; }
        if (glo_page2) {
            if (k == 0) { set.tempo = (uint8_t)step_clamp(set.tempo, s[k], 40, 240); clk_tempo = set.tempo; }
            if (k == 1) { set.concert = (int8_t)step_clamp(set.concert, s[k], -50, 50); held_publish(); }
            if (k == 2) { set.ch = (uint8_t)step_clamp(set.ch, s[k], 0, 16); midi_ch = set.ch; }
            if (k == 3) { set.sync_int = s[k] > 0; clock_set_sync(set.sync_int); }
        } else if (k == 0) {
            set.scale = (uint8_t)(((int32_t)set.scale + (int32_t)SCALE_COUNT * 4 + s[k]) % (int32_t)SCALE_COUNT);
            scale_select(set.scale);
            held_publish();
        }
    }
}

static uint8_t button_page(uint32_t button)
{
    switch (button) {
    case BTN_HOME: return P_HOME;
    case BTN_FX: return P_FX;
    case BTN_EDIT: return P_EDIT;
    case BTN_ENV: return P_ENV;
    case BTN_LFO: return P_LFO;
    case BTN_ARP: return P_ARP;
    case BTN_SEQ: return P_SEQ;
    case BTN_GLO: return P_GLO;
    default: return 0xFF;
    }
}

static const char *page_title(uint8_t page, char *b)
{
    switch (page) {
    case P_HOME: return "REMANENCE";
    case P_FX: return "SPACE";
    case P_EDIT: put_str(put_str(b, "EDIT  "), sound_names[pat.v[PR_SOUND] % SOUNDS]); return b;
    case P_ENV: return "ENV";
    case P_LFO: return pat.v[PR_LFO_ON] ? "LFO  ON" : "LFO  OFF";
    case P_ARP: return !pat.v[PR_ARP_ON] ? "ARP  OFF" : pat.v[PR_ARP_LATCH] ? "ARP  LATCH" : "ARP  ON";
    case P_SEQ: return protect ? "TAPE  PROTECTED" : taking || rec_arm ? "TAPE  REC" : "TAPE";
    default: return glo_page2 ? "GLO  2" : "GLO  TAPE KEY";
    }
}

static uint16_t title_colour(uint8_t page)
{
    switch (page) {
    case P_HOME: return C_OXIDE;
    case P_SEQ: return protect ? C_SEAL : taking || rec_arm ? C_RED : C_INK;
    default: return C_INK;
    }
}

static void draw_footer(uint8_t page)
{
    if (sel_held) { ui_footer("F TRIAD  G 7TH  A OPEN  B SUS", C_OXIDE); return; }
    switch (page) {
    case P_HOME: ui_footer(set.chords ? "SEL: ONE NOTE  SAVE: PROTECT" : "SEL: CHORDS  SAVE: PROTECT", C_OFF); break;
    case P_FX: ui_footer("AFTER THE TAPE: IT NEVER WEARS", C_OFF); break;
    case P_EDIT: ui_footer("ALGO: SOUND  SELECT: CHORD", C_OFF); break;
    case P_ENV: ui_footer("THE VOICES, AS YOU PLAY THEM", C_OFF); break;
    case P_LFO: ui_footer("LFO: ON / OFF", C_OFF); break;
    case P_ARP: ui_footer(pat.v[PR_ARP_LATCH] ? "HOLD ARP: LATCH OFF" : "ARP: ON/OFF  HOLD: LATCH", C_OFF); break;
    case P_SEQ:
        if (taking) ui_footer("REC: CLOSE THE LOOP HERE", C_RED);
        else if (!loop_len) ui_footer("REC: RECORD  PLAY: MOTOR", C_OFF);
        else ui_footer(rec_arm ? "REC: STOP RECORDING" : "REC: ON TOP  HOLD REC: ERASE", rec_arm ? C_RED : C_OFF);
        break;
    default: ui_footer(glo_page2 ? "GLO: TAPE KEY" : "KEYS: KEY  OCT: OCTAVE  GLO: 2", C_OFF); break;
    }
}

#define MIX(v) (h = (h ^ (uint32_t)(v)) * 16777619u)
static uint32_t tape_hash(void)
{
    uint32_t h = 2166136261u;
    uint32_t L = taking ? head_pub : loop_len;
    MIX(L >> 8); MIX(protect); MIX(rec_arm); MIX(taking); MIX(motor_on);
    uint32_t n = L ? slice_of(L - 1u) + 1u : 0u;
    for (uint32_t s = 0; s < n && s < NSLICE; s++) { MIX(coat[s] >> 10); MIX(dull[s] >> 5); }
    return h;
}
static uint32_t page_state(uint8_t page)
{
    uint32_t h = 2166136261u;
    MIX(set.scale); MIX(set.concert); MIX(set.octave); MIX(set.chords); MIX(set.tape_semi); MIX(set.tape_oct);
    for (uint32_t i = 0; i < NPARAM; i++) MIX(pat.v[i]);
    switch (page) {
    case P_HOME: MIX(tape_hash()); MIX(head_pub >> 10); MIX(passes); MIX(motor_pub >> 12); break;
    case P_SEQ: MIX(tape_hash()); MIX(head_pub >> 10); MIX(motor_pub >> 12); break;
    case P_GLO: MIX(reel_angle >> 26); MIX(speed_st_pub >> 4); MIX(glo_page2); MIX(bpm_now()); break;
    case P_EDIT: MIX(chord_center >> 8); break;
    case P_LFO: MIX(lfo_ph_pub >> 25); break;
    case P_ARP: MIX(held_seq); MIX(arp_step_pub); break;
    default: break;
    }
    return h;
}

static uint32_t row_state(uint8_t page)
{
    uint32_t h = 2166136261u;
    MIX(glo_page2); MIX(set.concert); MIX(set.scale); MIX(set.chords); MIX(loop_len != 0); MIX(taking);
    for (uint32_t i = 0; i < NPARAM; i++) MIX(pat.v[i]);
    if (page == P_GLO) { MIX(set.tempo); MIX(set.ch); MIX(set.sync_int); MIX(bpm_now()); MIX(clk_ext()); }
    return h;
}
#undef MIX

static void draw_page(uint8_t page, uint8_t whole)
{
    switch (page) {
    case P_HOME: draw_home_pic(); if (whole) draw_home_rows(); break;
    case P_FX: draw_fx_pic(); if (whole) for (uint32_t k = 0; k < 4u; k++) param_row(k, (uint8_t)(PR_ROOM + k), C_OXIDE); break;
    case P_EDIT: draw_edit_pic(); if (whole) draw_edit_rows(); break;
    case P_ENV: draw_env_pic(); if (whole) for (uint32_t k = 0; k < 4u; k++) param_row(k, (uint8_t)(PR_ATK + k), C_INK); break;
    case P_LFO: draw_lfo_pic(); if (whole) for (uint32_t k = 0; k < 4u; k++) param_row(k, (uint8_t)(PR_LFO_TGT + k), C_INK); break;
    case P_ARP: draw_arp_pic(); if (whole) for (uint32_t k = 0; k < 4u; k++) param_row(k, (uint8_t)(PR_ARP_PAT + k), C_OXIDE); break;
    case P_SEQ: draw_seq_pic(); if (whole) draw_seq_rows(); break;
    default: draw_glo_pic(); if (whole) draw_glo_rows(); break;
    }
}

static uint32_t idle_ok;
static void app_idle(void) { if (idle_ok) midi_poll(1); }

/* the GLO page's keys: the tape's key (C4 is normal speed: each key above a semitone faster, below slower) */
static void tape_key(uint32_t k)
{
    int8_t before = set.tape_semi;
    set.tape_semi = (int8_t)((int32_t)k - 7);
    while (tape_semis() > 36) set.tape_oct--;   /* (8 times as fast at most) */
    if ((before % 12 + 12) % 12 != (set.tape_semi % 12 + 12) % 12) held_publish();   /* (a latched ARP follows) */
}
static void tape_octave(int32_t d)
{
    int32_t o = step_clamp(set.tape_oct, d, -4, 3);
    if (set.tape_semi + o * 12 > 36) { say("TAPE: 8 TIMES AS FAST AT MOST"); return; }
    set.tape_oct = (int8_t)o;
}

static const char *say_tape_key(void)           /* "TAPE: E, 1.26 X" */
{
    static char m[32];
    char *p = put_str(put_str(put_str(m, "TAPE: "), pc_names[key_pc()]), ", ");
    put_speed(p, tape_semis() * 256);
    return m;
}

/* ----------------------------------------------------------------------------------------------- the loop */
#define NBTN 18u
static void app_main(void)
{
    uint32_t held_since[NBTN] = {0};
    uint32_t long_done = 0, was_on_page = 0;
    uint8_t page = P_HOME, drawn_page = 0xFF;
    uint32_t prev_keys = 0, drawn_state = 0, drawn_rows = 0, drawn_footer = ~0u, title_state = ~0u, drawn_line = ~0u;
    static char msg[48];
#if !BOARD_SMK37
    uint8_t battery_drawn = UINT8_MAX;
#endif

    remanence_init();
    pdef_init();
    midi_ch = set.ch;
    clk_tempo = set.tempo;
    clock_set_sync(set.sync_int);
    scale_select(set.scale);
    scale_now.transpose = 0;                    /* (the scale stands on C; the tape's key moves the notes) */
    defaults_into(&pat);
    preset_load(0, 0);
    sound_publish();
    motor_on = 1;                               /* (the tape is fresh at every power-on: it lives in RAM, nothing is kept) */

    draw_boot_logo();
    uint32_t boot_started = fm1_ms, last_ms = fm1_ms;
    for (;;) {
        if (mirror_poll()) drawn_page = 0xFF;
        if (backup_poll()) { platform_poll(); continue; }
        platform_poll();
        clock_poll();
        uint32_t now = fm1_ms, rel;
        uint32_t b = fm1_input_edges(&rel);
        uint32_t held_b = fm1_in.buttons;

        /* the reels on the GLO page turn at the tape's speed */
        {
            uint32_t dt = now - last_ms;
            last_ms = now;
            if (loop_len || taking) reel_angle += (uint32_t)((uint64_t)ratio_now * (uint32_t)motor_pub >> 15) * dt * 32u;
        }

        /* ---- buttons: pages on press; holds; taps on release */
        for (uint32_t i = 0; i < NBTN; i++) {
            uint32_t bit = 1u << i;
            if (b & bit) {
                held_since[i] = now;
                long_done &= ~bit;
                uint8_t to = button_page(i);
                if (to != 0xFF) {
                    if (page == to) was_on_page |= bit; else was_on_page &= ~bit;
                    page = to;
                }
                if (i == BTN_OCT_DOWN || i == BTN_OCT_UP) {
                    int32_t d = i == BTN_OCT_UP ? 1 : -1;
                    if (page == P_GLO) { tape_octave(d); say(say_tape_key()); }
                    else {
                        set.octave = (int8_t)step_clamp(set.octave, d, -2, 2);
                        char *p = put_str(msg, "KEYS: OCTAVE ");
                        if (set.octave) put_num(p, set.octave, 1); else put_str(p, "0");
                        say(msg);
                    }
                }
                if (i == BTN_SEL) { sel_held = 1; sel_used = 0; }
                if (i == BTN_SAVE) {            /* PROTECT: the tape stops wearing, nothing can be recorded on it */
                    protect = !protect;
                    if (protect) { rec_arm = 0; if (taking) rec_close = 1; }
                    say(protect ? "PROTECTED: IT STOPS WEARING" : "UNPROTECTED: IT WEARS AGAIN");
                }
            }
            if ((held_b & bit) && !(long_done & bit) && !(b & bit)) {
                if (i == BTN_REC && now - held_since[i] >= ERASE_MS) {
                    long_done |= bit;
                    if (protect) say("PROTECTED: SAVE FIRST");
                    else { rec_arm = 0; rec_close = 0; tape_erase = 1; say("THE TAPE IS ERASED"); }
                }
                if (i == BTN_ARP && now - held_since[i] >= LONG_MS) {
                    long_done |= bit;
                    pat.v[PR_ARP_LATCH] = !pat.v[PR_ARP_LATCH];
                    if (pat.v[PR_ARP_LATCH]) { pat.v[PR_ARP_ON] = 1; say("ARP LATCH: LET GO, IT PLAYS ON"); }
                    else { arp_unlatch(); say("ARP LATCH OFF"); }
                }
            }
            if ((rel & bit) && !(long_done & bit)) {
                if (i == BTN_GLO && (was_on_page & bit)) glo_page2 = !glo_page2;
                if (i == BTN_LFO && (was_on_page & bit)) { pat.v[PR_LFO_ON] = !pat.v[PR_LFO_ON]; say(pat.v[PR_LFO_ON] ? "LFO ON" : "LFO OFF"); }
                if (i == BTN_ARP && (was_on_page & bit)) {
                    all_off();
                    pat.v[PR_ARP_ON] = !pat.v[PR_ARP_ON];
                    say(pat.v[PR_ARP_ON] ? "ARP ON" : "ARP OFF");
                }
                if (i == BTN_PLAY) {
                    if (!loop_len && !taking) say("NO TAPE YET: REC");
                    else { motor_on = !motor_on; say(motor_on ? "THE MOTOR STARTS" : "THE MOTOR STOPS"); }
                }
                if (i == BTN_REC) {
                    if (protect) say("PROTECTED: SAVE TO UNPROTECT");
                    else if (taking) { rec_arm = 0; rec_close = 1; say("THE LOOP IS CLOSED"); }
                    else if (!loop_len) { motor_on = 1; rec_arm = !rec_arm; say(rec_arm ? "REC: THE TAPE RUNS AS YOU PLAY" : "REC OFF"); }
                    else { rec_arm = !rec_arm; say(rec_arm ? "REC: ON TOP OF THE TAPE" : "REC OFF"); }
                }
                if (i == BTN_SEL) {
                    sel_held = 0;
                    if (!sel_used) {
                        set.chords = !set.chords;
                        all_off();
                        say(set.chords ? "CHORDS: ONE FINGER" : "ONE NOTE A KEY");
                    }
                }
            }
            if ((rel & bit) && i == BTN_SEL) sel_held = 0;
        }

        /* ---- encoders: SELECT the chord; ALGORITHM the sound; PRESETS a sound */
        int32_t e = fm1_enc_take(ENC_SELECT);
        if (e) {
            param_turn(PR_CHORD, e);
            if (!set.chords) { set.chords = 1; all_off(); }
            put_str(put_str(msg, "CHORD: "), chord_names[pat.v[PR_CHORD] % CHORDS]);
            say(msg);
        }
        e = fm1_enc_take(ENC_ALGORITHM);
        if (e) {
            param_turn(PR_SOUND, e);
            put_str(put_str(msg, "SOUND: "), sound_names[pat.v[PR_SOUND] % SOUNDS]);
            say(msg);
        }
        e = fm1_enc_take(ENC_PRESETS);
        if (e) {
            all_off();
            preset_load((uint8_t)step_clamp(preset, e, 0, FACTORY - 1), 1);
            say(factory_names[preset]);
        }
        int32_t steps[4];
        for (uint32_t k = 0; k < 4; k++) steps[k] = fm1_enc_take(ENC_KNOB1 + k);
        if (steps[0] || steps[1] || steps[2] || steps[3]) edit_page(page, steps);

        /* ---- the keys: the voices (GLO: the tape's key; SEL held: the chord) */
        uint32_t keys = fm1_in.notes, down = keys & ~prev_keys, up = prev_keys & ~keys;
        prev_keys = keys;
        for (uint32_t k = 0; k < 27u; k++) {
            int32_t note = lowest_note() + (int32_t)k;
            if (up >> k & 1u) play(0, (uint8_t)note);
            if (down >> k & 1u) {
                if (sel_held) {
                    static const uint8_t white_key[CHORDS] = {0, 2, 4, 6};   /* F G A B */
                    for (uint32_t c = 0; c < CHORDS; c++)
                        if (white_key[c] == k) {
                            pat.v[PR_CHORD] = (uint8_t)c;
                            set.chords = 1;
                            sel_used = 1;
                            held_publish();
                            put_str(put_str(msg, "CHORD: "), chord_names[c]);
                            say(msg);
                        }
                } else if (page == P_GLO && !glo_page2) { tape_key(k); say(say_tape_key()); }
                else play(1, (uint8_t)note);
            }
        }

        midi_poll(0);
        sound_publish();
        if (message && now - message_at > 1500u) message = 0;

        /* ---- LEDs: the keys held lit, the scale's notes glow (GLO: the tape's key). REC: blinks while it records.
         * SAVE: lit while protected. SEL: lit with chords. PLAY: lit while the motor runs */
        for (uint32_t k = 0; k < 27u; k++) {
            int32_t n = lowest_note() + (int32_t)k;
            fm1_led_key(KEY_LED(k), keys >> k & 1u || (page == P_GLO && !glo_page2 && (int32_t)k - 7 == set.tape_semi));
            fm1_led_key_glow(KEY_LED(k), page == P_GLO && !glo_page2 ? k == 7u : scale_contains((uint8_t)((n + 1200) % 12)));
        }
        fm1_led_key(BTN_FX, page == P_FX);
        fm1_led_key_glow(BTN_FX, pat.v[PR_SPACE] || pat.v[PR_ECHO]);
        fm1_led_key(BTN_SEL, set.chords);
        fm1_led_key(BTN_SAVE, protect);
        fm1_led_key(BTN_OCT_UP, page == P_GLO ? set.tape_oct > 0 : set.octave > 0);
        fm1_led_key(BTN_OCT_DOWN, page == P_GLO ? set.tape_oct < 0 : set.octave < 0);
        fm1_led_key(BTN_PLAY, (loop_len || taking) && motor_on);
        fm1_led_key(BTN_REC, (taking || rec_arm) && (now / 300u) % 2u == 0);
        fm1_led_key_glow(BTN_REC, loop_len != 0);
        fm1_led_key(BTN_HOME, page == P_HOME || lim_pub < 26000);
        fm1_led_key(BTN_SEQ, page == P_SEQ);
        fm1_led_key_glow(BTN_SEQ, loop_len != 0);
        fm1_led_key(BTN_EDIT, page == P_EDIT);
        fm1_led_key(BTN_ENV, page == P_ENV);
        fm1_led_key(BTN_LFO, page == P_LFO);
        fm1_led_key_glow(BTN_LFO, pat.v[PR_LFO_ON] && pat.v[PR_LFO_DEPTH]);
        fm1_led_key(BTN_ARP, page == P_ARP);
        fm1_led_key_glow(BTN_ARP, pat.v[PR_ARP_ON]);
        fm1_led_key(BTN_GLO, page == P_GLO);

        /* ---- the screen */
        if (drawn_page == 0xFF && now - boot_started < BOOT_LOGO_MS && !b && !keys) continue;
        idle_ok = 1;
        uint8_t whole = page != drawn_page;
        if (whole) {
            lcd_fill(0, 0, 240, 240, C_BG);
            ui_divider(40, C_RULE);
            ui_divider(211, C_RULE);
            drawn_page = page;
            drawn_footer = drawn_line = title_state = ~0u;
#if !BOARD_SMK37
            battery_drawn = UINT8_MAX - 1u;
#endif
        }
        char tb[32];
        const char *title = page_title(page, tb);
        uint32_t ts = 2166136261u;
        for (const char *c = title; *c; c++) ts = (ts ^ (uint8_t)*c) * 16777619u;
        ts ^= (uint32_t)page << 24 ^ (uint32_t)title_colour(page) * 31u;
        if (ts != title_state) {
            lcd_fill(UI_LEFT, 10, UI_WIDTH - UI_BATTERY_WIDTH - 4u, 26, C_BG);
            ui_text(UI_LEFT, 13, UI_WIDTH - UI_BATTERY_WIDTH - 8u, &UI_LARGE, title, title_colour(page), 0);
            title_state = ts;
        }
        uint32_t ls = (uint32_t)(out_lev_pub >> 9) ^ (uint32_t)preset << 12 ^ (uint32_t)set.chords << 16 ^
                      (uint32_t)pat.v[PR_CHORD] << 17 ^ (uint32_t)protect << 20 ^ (uint32_t)(lim_pub < 24000) << 22 ^
                      (uint32_t)(loop_len != 0) << 23 ^ motor_on << 24 ^ (uint32_t)(rec_arm || taking) << 25;
        if (ls != drawn_line) { draw_sound_line(); drawn_line = ls; }
        uint32_t ps = page_state(page), rs = row_state(page);
        if (whole || ps != drawn_state || rs != drawn_rows) {
            draw_page(page, whole || rs != drawn_rows);
            drawn_state = ps;
            drawn_rows = rs;
        }
        uint32_t fs = (uint32_t)(uintptr_t)message ^ message_at * 31u ^ (uint32_t)page << 3 ^ (uint32_t)pat.v[PR_ARP_ON] << 9 ^
                      (uint32_t)rec_arm << 10 ^ (uint32_t)taking << 11 ^ (uint32_t)glo_page2 << 14 ^ (uint32_t)set.chords << 15 ^
                      (uint32_t)(loop_len != 0) << 17 ^ (uint32_t)sel_held << 18 ^ (uint32_t)pat.v[PR_ARP_LATCH] << 21;
        if (fs != drawn_footer) {
            if (message && !sel_held) ui_footer(message, C_INK); else draw_footer(page);
            drawn_footer = fs;
        }
#if !BOARD_SMK37
        uint8_t battery_level = read_battery_level(now);
        if (battery_drawn != battery_level) { draw_battery(battery_level); battery_drawn = battery_level; }
#endif
        idle_ok = 0;
    }
}
