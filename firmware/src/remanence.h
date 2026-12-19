/* SPDX-License-Identifier: GPL-3.0-only */
/* REMANENCE's sound. Everything here runs in the audio interrupt (or is set up for it by the main loop).
 *
 *   THE VOICES    the keys (one note, or a chord built from the scale on one finger), the ARP and MIDI play up to
 *                 eight voices of one of three SOUNDs:
 *                   ENSEMBLE  a string and choir machine: a bent saw (phase distortion, as on Casio's CZ) blended
 *                             with a resonant "voice" wave, slightly detuned voice to voice, then a three-tap ensemble
 *                             chorus, as the string machines of the seventies did it
 *                   HORN      a soft brass section: a saw that opens up as the note swells (the "blat"), a second
 *                             player a little out of tune (SECTION), breath (BREATH)
 *                   ORGAN     five sine drawbars (16', 8', 4', 2 2/3', 2'), a registration from soft flute to full,
 *                             a percussion on the 2 2/3' and the chorus as a vibrato scanner
 *   THE TAPE      one loop of tape, up to 36 s, kept only in RAM (8-bit mu-law, 192 KiB): gone at power-off. REC records
 *                 the voices onto it; the first REC sets the loop's length (REC again closes it). The tape wears as it
 *                 passes the head: each slice of 256 tape samples has a COATING (32767 new .. 0 bald), a DULLNESS and a
 *                 weakness of its own. A pass takes a little coating off (more where the tape is weak, more next to
 *                 holes: they spread, as flaking oxide does), dulls it a little, and the sound that is left drops out
 *                 in grains, thins to fewer bits and dulls. Recording on top: new sound sticks only where there is
 *                 coating (RECOAT 0: bald stays bald) or the head lays fresh coating as it records (RECOAT 100).
 *                 WEAR: REAL (wear follows the tape's speed: fast tape wears fast) or FIXED (the DECAY time, whatever
 *                 the speed). PROTECT (SAVE) stops the wear and the recording. The tape's speed: the GLO page's keys and
 *                 octave buttons, as a varispeed (pitch and time together), reached through the MOTOR's inertia, with
 *                 wow and flutter; PLAY stops and starts the motor (it winds down and up).
 *   THE SPACE     after the tape: a reverb and a tempo echo, in parallel. They never reach the tape.
 *   THE LIMITER   last: a DC blocker, a smooth peak limiter, clean up to a soft shoulder under the ceiling.
 *
 * Every number is an integer (no FPU): pitches in 1/256 semitone (Q8), levels Q15 (32768 = 1.0), phases 32-bit (2^32 a
 * cycle). The control rate is a block of 16 frames; the voices and the tape run at the full 44.1 kHz. */
#include "remanence_tables.h"

#define SUB 16u
#define Q15 32767
#define NV 8u                                   /* voices */
#define TAPE_N 196608u                          /* the tape: 192 KiB, a byte a sample */
#define SLICE_SH 8u                             /* a slice: 256 tape samples */
#define NSLICE (TAPE_N >> SLICE_SH)             /* 768 */
#define ECHO_N 65536u                           /* the echo: 1.49 s, mu-law */
#define CH_N 2048u                              /* the ensemble chorus: 46 ms */

#ifdef DINGHY_HOST
#define POOL
#else
#define POOL __attribute__((section(".pool")))
#endif

static inline int32_t sinq(uint32_t ph)         /* 2^32 a cycle -> -32767..32767 */
{
    uint32_t i = ph >> 22, f = (ph >> 6) & 0xFFFFu;
    int32_t a = sine1k[i], b = sine1k[i + 1u];
    return a + (((b - a) * (int32_t)f) >> 16);
}
static inline int32_t cosq(uint32_t ph) { return sinq(ph + 0x40000000u); }
static inline int32_t clampi(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline int32_t mul15(int32_t a, int32_t b) { return (int32_t)(((int64_t)a * b) >> 15); }
static inline int32_t softq(int32_t v)          /* tanh-like, Q15 in (+-4.0 = +-131072) -> Q15 out (+-32767) */
{
    v = clampi(v, -131072, 131071) + 131072;
    uint32_t i = (uint32_t)v >> 8, f = (uint32_t)v & 255u;
    int32_t a = soft_tab[i], b = soft_tab[i + 1u];
    return a + (((b - a) * (int32_t)f) >> 8);
}
static uint32_t rnd_next(uint32_t *s) { *s = *s * 1664525u + 1013904223u; return *s >> 16; }   /* 0..65535 */
static inline uint32_t hash32(uint32_t x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }

static uint32_t pitch_inc(int32_t p)            /* a pitch (Q8 semitones) -> the phase step a 44.1 kHz frame */
{
    p = clampi(p, 0, 135 * 256);
    uint32_t oct = (uint32_t)p / 3072u, r = (uint32_t)p - oct * 3072u, i = r >> 2, f = r & 3u;
    uint32_t a = exp2_q30[i], ratio = a + (((exp2_q30[i + 1u] - a) * f) >> 2);
    return (uint32_t)(((uint64_t)INC_NOTE0 * ratio) >> 30) << oct;
}
static uint32_t ratio_q16(int32_t st)           /* semitones (Q8, -60 .. +37) -> 2^(st/12), Q16 */
{
    st = clampi(st, -60 * 256, 37 * 256) + 60 * 256;   /* (1/32 .. a little over 8 times: the top with its flutter) */
    uint32_t oct = (uint32_t)st / 3072u, r = (uint32_t)st - oct * 3072u;
    uint32_t q = exp2_q30[r >> 2] >> 14;        /* 1.0 .. 2.0, Q16 */
    return oct >= 5u ? q << (oct - 5u) : q >> (5u - oct);
}

static inline uint8_t ulaw_enc(int32_t x)       /* Q15 -> a mu-law code (G.711) */
{
    uint32_t sign = 0;
    if (x < 0) { x = -x; sign = 0x80u; }
    if (x > 32635) x = 32635;
    x += 0x84;
    uint32_t e = ulaw_exp[((uint32_t)x >> 7) & 0xFFu];
    uint32_t man = ((uint32_t)x >> (e + 3u)) & 15u;
    return (uint8_t)~(sign | e << 4 | man);
}
#define ULAW_ZERO 0xFFu

/* ============================================================================ the main loop's settings (published) */
enum { S_ENSEMBLE, S_HORN, S_ORGAN, SOUNDS };
static const char *const sound_names[SOUNDS] = {"ENSEMBLE", "HORN", "ORGAN"};
enum { LT_VIBRATO, LT_TONE, LT_SWELL, LT_WOW, LFO_TARGETS };
static const char *const lfo_target_names[LFO_TARGETS] = {"VIBRATO", "TONE", "SWELL", "TAPE WOW"};
enum { LS_SINE, LS_TRIANGLE, LS_SQUARE, LS_RANDOM, LFO_SHAPES };
static const char *const lfo_shape_names[LFO_SHAPES] = {"SINE", "TRIANGLE", "SQUARE", "RANDOM"};
#define REGISTRATIONS 8u                        /* the ORGAN's TONE: drawbars 16' 8' 4' 2 2/3' 2' (0..8) */
static const uint8_t registration[REGISTRATIONS][5] = {
    {0, 6, 0, 0, 0}, {4, 7, 2, 0, 0}, {6, 8, 4, 0, 2}, {8, 8, 6, 2, 3}, {6, 8, 8, 4, 6}, {8, 8, 8, 6, 8},
    {4, 8, 8, 8, 8}, {8, 8, 8, 8, 8},
};

static volatile uint32_t sound = S_ENSEMBLE;
static volatile int32_t tone_q15 = 16000, p2_q15 = 16000, p3_q15 = 8000;   /* the sound's TONE and its other two */
static volatile int32_t voices_q15 = Q15;       /* the sound's VOLUME */
static volatile int32_t atk_step = 400, dec_fall = 16700000, sus_q15 = 26000, rel_fall = 16740000;   /* ENV */
static volatile uint32_t lfo_inc, lfo_on_now;
static volatile int32_t lfo_depth_q15, lfo_target, lfo_shape;
static volatile int32_t rev_size_q15 = 26000, rev_mix_q15 = 14000;
static volatile int32_t echo_len = 22050, echo_fb_q15, echo_mix_q15;
static volatile uint32_t fx_bpm = 90;
/* the tape */
static volatile uint32_t tape_div = 4;          /* LENGTH: the tape's rate is 44100 / tape_div (2, 3, 4, 6, 8) */
static volatile int32_t tape_st_target;         /* the speed the keys and octaves ask for, Q8 semitones */
static volatile int32_t motor_k = 2000;         /* MOTOR: how fast the speed follows, Q15 a block */
static volatile int32_t flutter_q15 = 6000;     /* FLUTTER */
static volatile int32_t hiss_q15;               /* HISS */
static volatile uint32_t motor_on;              /* PLAY: the motor runs */
static volatile uint32_t rec_arm;               /* REC: the head records */
static volatile uint32_t rec_close;             /* the main loop: close the first take's loop here */
static volatile uint32_t tape_erase;            /* the main loop: erase the tape */
static volatile uint32_t protect;               /* SAVE: no wear, no recording */
static volatile uint32_t wear_real = 1;         /* WEAR: REAL (1) or FIXED (0) */
static volatile uint32_t wear_q8;               /* coating a pass takes off a slice at normal speed (x 256) */
static volatile int32_t recoat_q15;             /* RECOAT */

/* for the screen */
static volatile int32_t out_lev_pub, lim_pub = Q15, tape_lev_pub;
static volatile uint32_t lfo_ph_pub;
static volatile uint32_t head_pub;              /* where the head is on the tape (samples) */
static volatile uint32_t loop_len;              /* the loop, in tape samples (0: no tape yet) */
static volatile uint32_t taking;                /* the first take is being recorded */
static volatile uint32_t passes;                /* times round the loop */
static volatile int32_t speed_st_pub;           /* the speed now (Q8 semitones, the motor in it) */
static volatile int32_t motor_pub = Q15;        /* the motor, 0 (stopped) .. Q15 */
static volatile int32_t voice_env_pub[NV];
static volatile int32_t voice_pitch_pub[NV];

/* the tape itself */
static uint8_t tape[TAPE_N] POOL;
static uint16_t coat[NSLICE];                   /* coating: 32767 new .. 0 bald */
static uint8_t dull[NSLICE];                    /* 0 bright .. 255 dull */
static uint8_t weak[NSLICE];                    /* how easily it flakes (fixed when recorded): 64 .. 255 */

/* ======================================================================================= the notes (queue) */
enum { EV_OFF, EV_ON, EV_ALL_OFF };
typedef struct { uint8_t type, pad; uint16_t id; int16_t pitch; int16_t vel; } nev_t;   /* pitch Q8 */
#define NQ 64u
static nev_t nq[NQ];
static volatile uint32_t nq_w, nq_r;
static void ev_send(uint8_t type, uint16_t id, int32_t pitch)   /* (the main loop) */
{
    if (nq_w - nq_r >= NQ) return;
    nev_t e = {type, 0, id, (int16_t)pitch, 0};
    nq[nq_w % NQ] = e;
    nq_w++;
}

/* ============================================================================================== the voices */
typedef struct {
    uint32_t ph[5];                             /* the oscillators' phases */
    int32_t pitch;                              /* Q8 */
    int32_t env;                                /* Q15 */
    int32_t perc;                               /* ORGAN: the percussion, Q15 */
    int32_t amp;                                /* as last block left it */
    int32_t detune;                             /* Q8: a few cents of its own */
    uint32_t age;
    uint16_t id;
    uint8_t gate, stage;                        /* stage: 0 release (and silent: as zeroed), 1 attack, 2 decay/sustain */
} voice_t;
static voice_t vo[NV];
static uint32_t v_clock, v_rnd = 0x9E3779B9u;
static int32_t breath_lp;

static void voice_note_on(uint16_t id, int32_t pitch)
{
    uint32_t best = 0, best_score = 0;
    for (uint32_t i = 0; i < NV; i++) {         /* the same note again, else a silent voice, else the quietest oldest */
        voice_t *v = &vo[i];
        if (v->id == id && (v->gate || v->env)) { best = i; break; }
        uint32_t score = v->gate ? 65536u - (uint32_t)(v->env >> 1) + (v_clock - v->age) / 64u
                                 : 0x40000000u - (uint32_t)v->env;
        if (score > best_score) { best_score = score; best = i; }
    }
    voice_t *v = &vo[best];
    if (!v->env) {
        for (uint32_t k = 0; k < 5u; k++) v->ph[k] = rnd_next(&v_rnd) << 16;
        v->detune = (int32_t)(rnd_next(&v_rnd) % 13u) - 6;   /* +-6/256 semitone: +-2.3 cents */
    }
    v->id = id;
    v->pitch = clampi(pitch, 12 * 256, 112 * 256);
    v->gate = 1;
    v->stage = 1;
    v->age = v_clock++;
    v->perc = Q15;
}
static void voice_note_off(uint16_t id)
{
    for (uint32_t i = 0; i < NV; i++) if (vo[i].id == id && vo[i].gate) { vo[i].gate = 0; vo[i].stage = 0; }
}
static void voice_all_off(void) { for (uint32_t i = 0; i < NV; i++) { vo[i].gate = 0; vo[i].stage = 0; } }

/* (the ARP calls these) */
static void voice_on(uint16_t id, int32_t pitch) { voice_note_on(id, pitch); }
static void voice_off(uint16_t id) { voice_note_off(id); }

/* ---- the ARP (in the ISR: on the clock's ticks while it runs, else on its own grid at the tempo) */
enum { AP_UP, AP_DOWN, AP_UPDOWN, AP_RANDOM, AP_ORDER, ARP_PATTERNS };
static const char *const arp_pattern_names[ARP_PATTERNS] = {"UP", "DOWN", "UP DOWN", "RANDOM", "AS PLAYED"};
static const uint8_t arp_div[] = {24, 16, 12, 8, 6, 4, 3};      /* ticks of 24 a quarter */
static const char *const arp_rate_names[] = {"1/4", "1/4 T", "1/8", "1/8 T", "1/16", "1/16 T", "1/32"};
#define ARP_RATES (sizeof arp_div)
#define HELD_MAX 24u
static struct { int16_t pitch[HELD_MAX]; uint8_t n; } held_pub;   /* the notes the ARP plays (the main loop) */
static volatile uint32_t held_seq;
static volatile uint32_t arp_on, arp_pattern, arp_rate = 4, arp_octaves = 1, arp_gate_q8 = 128;
static uint32_t arp_pos, arp_rnd = 0x2545F491u, arp_grid, arp_last_clk = ~0u, arp_gate_left;
static uint8_t arp_note_on;
static uint16_t arp_sounding;
static volatile int32_t arp_step_pub = -1;
#define ARP_ID 0x8000u

static void arp_fire(void)
{
    uint8_t n = held_pub.n;
    if (arp_note_on) { voice_off(arp_sounding); arp_note_on = 0; }
    if (!n) return;
    uint8_t idx[HELD_MAX];                      /* the held notes, low to high (or as played) */
    for (uint8_t i = 0; i < n; i++) idx[i] = i;
    if (arp_pattern != AP_ORDER)
        for (uint8_t i = 1; i < n; i++) { uint8_t t = idx[i]; int8_t j = (int8_t)i - 1;
            while (j >= 0 && held_pub.pitch[idx[j]] > held_pub.pitch[t]) { idx[j + 1] = idx[j]; j--; } idx[j + 1] = t; }
    uint32_t oct = arp_octaves ? arp_octaves : 1u, len = n * oct, i;
    switch (arp_pattern) {
    case AP_DOWN: i = len - 1u - arp_pos % len; break;
    case AP_UPDOWN: { uint32_t per = len > 1u ? 2u * len - 2u : 1u, p = arp_pos % per; i = p < len ? p : per - p; break; }
    case AP_RANDOM: i = rnd_next(&arp_rnd) % len; break;
    default: i = arp_pos % len; break;
    }
    arp_pos++;
    uint8_t k = idx[i % n];
    int32_t pitch = held_pub.pitch[k] + (int32_t)(i / n) * 3072;
    arp_sounding = (uint16_t)(ARP_ID | (arp_pos & 0xFFu));
    voice_on(arp_sounding, pitch);
    arp_note_on = 1;
    arp_step_pub = (int32_t)i;
}

static void arp_block(uint32_t n)
{
    uint32_t bpm = fx_bpm ? fx_bpm : 120u;
    uint32_t step_frames = 110250u * arp_div[arp_rate % ARP_RATES] / bpm;   /* 44100 x 60 / 24 / bpm x ticks */
    uint8_t tick = 0;
    if (clk_run) {
        uint32_t t = clk_tick / arp_div[arp_rate % ARP_RATES];
        if (t != arp_last_clk) { arp_last_clk = t; tick = 1; arp_grid = 0; } else arp_grid += n;
    } else {
        arp_last_clk = ~0u;
        arp_grid += n;
        if (arp_grid >= step_frames) { arp_grid -= step_frames; if (arp_grid >= step_frames) arp_grid = 0; tick = 1; }
    }
    static uint8_t had_notes;
    uint8_t notes = held_pub.n != 0 && arp_on;
    if (notes && !had_notes) { arp_pos = 0; arp_fire(); arp_gate_left = step_frames * arp_gate_q8 >> 8; tick = 0; }
    if (!notes && had_notes && arp_note_on) { voice_off(arp_sounding); arp_note_on = 0; arp_step_pub = -1; }
    had_notes = notes;
    if (notes && tick) { arp_fire(); arp_gate_left = step_frames * arp_gate_q8 >> 8; }
    if (arp_note_on) { if (arp_gate_left > n) arp_gate_left -= n; else { voice_off(arp_sounding); arp_note_on = 0; } }
}

/* ============================================================================================== the LFO */
static uint32_t lfo_ph, lfo_rnd = 0x1234567u;
static int32_t lfo_hold, lfo_prev_half;
static int32_t lfo_value(uint32_t ph)           /* -32767 .. 32767 */
{
    switch (lfo_shape) {
    case LS_TRIANGLE: { int32_t t = (int32_t)(ph >> 16); return t < 32768 ? t * 2 - 32767 : (65535 - t) * 2 - 32767; }
    case LS_SQUARE: return ph < 0x80000000u ? 32767 : -32767;
    case LS_RANDOM:
        if ((int32_t)(ph >> 31) != lfo_prev_half) { lfo_prev_half = (int32_t)(ph >> 31); lfo_hold = (int32_t)rnd_next(&lfo_rnd) - 32768; }
        return lfo_hold;
    default: return sinq(ph);
    }
}

/* ============================================================================================ phase distortion
 * As the CZ: a cosine read through a bent phase. SAW: the bend pushes the knee of the phase towards the start of the
 * cycle (none: a sine; all the way: a saw); RESO: a faster cosine restarted each cycle under a falling window, a
 * resonant "voice". The bend is the brightness, and it costs no filter. */
typedef struct {
    uint32_t inc;
    int32_t k, s1, s2;                          /* the knee and the slopes either side of it */
    uint32_t r_q8;                              /* RESO: the resonance, times the pitch (Q8) */
} pd_t;
static void pd_setup(pd_t *q, int32_t pitch, int32_t d)
{
    q->inc = pitch_inc(pitch);
    if (pitch > 84 * 256) d = mul15(d, clampi(Q15 - (pitch - 84 * 256) * 5, 0, Q15));   /* (high notes bend less) */
    d = clampi(d, 0, 31000);
    int32_t k = 16384 - (int32_t)(((int64_t)d * 16000) >> 15);
    q->k = k;
    q->s1 = (int32_t)((16384u << 15) / (uint32_t)k);
    q->s2 = (int32_t)((16384u << 15) / (uint32_t)(32768 - k));
    q->r_q8 = 512u + (uint32_t)(((int64_t)d * 6 * 256) >> 15);
}
static inline int32_t pd_saw(const pd_t *q, uint32_t ph)
{
    int32_t f = (int32_t)(ph >> 17);
    int32_t w = f < q->k ? (int32_t)(((int64_t)f * q->s1) >> 15) : 16384 + (int32_t)(((int64_t)(f - q->k) * q->s2) >> 15);
    return cosq((uint32_t)w << 17);
}
static inline int32_t pd_reso(const pd_t *q, uint32_t ph)
{
    int32_t f = (int32_t)(ph >> 17);
    uint32_t c = (uint32_t)(((uint64_t)ph * q->r_q8) >> 8);
    int32_t win = f < 16384 ? f * 2 : (32767 - f) * 2;
    return mul15(cosq(c), win);
}

/* ============================================================================================== the space */
#define RV_C 4u
#define RV_A 4u
static const uint16_t rv_comb_len[RV_C] = {3203, 3407, 2957, 3613};
static const uint16_t rv_ap_len[RV_A] = {556, 441, 579, 337};
static int16_t rv_comb[RV_C][4096] POOL;
static int16_t rv_ap[RV_A][1024] POOL;
static uint32_t rv_w;
static int32_t rv_lp[RV_C];
static uint8_t echo_buf[ECHO_N] POOL;
static uint32_t echo_w;
static int32_t echo_lp;
static int16_t ch_buf[CH_N] POOL;
static uint32_t ch_w, ch_ph1, ch_ph2;

static inline int32_t allpass(uint32_t i, int32_t x)
{
    uint32_t L = rv_ap_len[i];
    int32_t d = rv_ap[i][(rv_w - L) & 1023u];
    int32_t v = x + (d >> 1);
    rv_ap[i][rv_w & 1023u] = (int16_t)clampi(v, -32767, 32767);
    return d - (v >> 1);
}
static inline int32_t ch_tap(uint32_t delay_q8)  /* the chorus line, delay_q8 frames ago (interpolated) */
{
    uint32_t d = delay_q8 >> 8, f = delay_q8 & 255u;
    int32_t a = ch_buf[(ch_w - d) & (CH_N - 1u)], b = ch_buf[(ch_w - d - 1u) & (CH_N - 1u)];
    return a + (((b - a) * (int32_t)f) >> 8);
}

/* ================================================================================================= the tape
 * The head: where it is (hd, a whole tape sample, and hf, the fraction, Q16), what it heard last (for the
 * interpolation), the record head's sum over the frames of the tape sample it is on. */
static uint32_t hd, hf;
static int32_t t_prev, t_cur;                   /* the tape samples either side of the head, decoded, the coating in them */
static int32_t rec_sum, rec_n;
static int32_t t_lp1, t_lp2, in_lp;             /* the playback's dulling (two one-poles), the record head's input filter */
static int32_t speed_st, motor;                 /* the speed now (Q8 semitones) and the motor (Q15) */
static uint32_t wow_ph, flut_ph, drift_rnd = 0x51ED270Bu;
static int32_t drift, drift_to;
static uint32_t hiss_rnd = 0xC0FFEEu;
static int32_t hiss_lp;
static uint32_t ratio_now;                      /* 2^(speed/12), Q16, with the motor */
static uint32_t wear_rnd = 0xBADC0DEu;
static int32_t slice_ratio_q15 = Q15;           /* recording: how much of the old sound the new coating keeps */
static uint32_t slice_rec = ~0u;                /* the slice the record head last coated */

static void tape_reset(void)
{
    loop_len = 0;
    taking = 0;
    hd = hf = 0;
    passes = 0;
    t_prev = t_cur = 0;
    rec_sum = rec_n = 0;
    for (uint32_t s = 0; s < NSLICE; s++) { coat[s] = 0; dull[s] = 0; weak[s] = 128; }
    slice_rec = ~0u;
}

static inline uint32_t slice_of(uint32_t i) { return i >> SLICE_SH; }

static void remanence_init(void)                /* (the main loop, at power-on, before the sound starts) */
{
    for (uint32_t i = 0; i < NV; i++) { vo[i].stage = 0; vo[i].gate = 0; vo[i].env = 0; vo[i].id = 0xFFFFu; }
    for (uint32_t i = 0; i < ECHO_N; i++) echo_buf[i] = ULAW_ZERO;   /* (mu-law's silence is 0xFF, not 0) */
    for (uint32_t i = 0; i < TAPE_N; i++) tape[i] = ULAW_ZERO;
    tape_reset();
}

/* a pass over a slice: the wear. The coating comes off faster where the tape is weak, faster still as it thins (the
 * oxide flakes), and faster next to bald neighbours (holes spread); it dulls a little each pass, more as it thins. */
static void wear_slice(uint32_t s)
{
    if (protect || !wear_q8 || s >= NSLICE) return;
    int32_t c = coat[s];
    if (!c) return;
    uint32_t w = wear_q8;
    if (!wear_real) {                           /* FIXED: the same wear a second, whatever the speed */
        uint32_t r = ratio_now >> 8;           /* (Q8: 1/32 speed is 8; no 64-bit division on the chip) */
        w = (w << 8) / (r ? r : 1u);
    }
    uint32_t nl = s ? s - 1u : (loop_len ? slice_of(loop_len - 1u) : 0u), nr = s + 1u;
    if (loop_len && nr > slice_of(loop_len - 1u)) nr = 0;
    int32_t bald = (Q15 - coat[nl]) + (Q15 - coat[nr]);   /* 0 .. 65534 */
    uint32_t f = 128u + (uint32_t)weak[s];                 /* 192 .. 383 */
    f = f * (256u + (uint32_t)((Q15 - c) >> 6)) >> 8;      /* thinner: faster (up to 3x) */
    f = f * (256u + (uint32_t)(bald >> 8)) >> 8;           /* bald neighbours: faster (up to 3x) */
    f = f * (128u + (rnd_next(&wear_rnd) >> 8)) >> 8;      /* and a little luck: 0.5 .. 1.5 */
    uint32_t take = (uint32_t)(((uint64_t)w * f) >> 16);   /* (w x 256 x f / 256 / 256) */
    c -= (int32_t)take;
    coat[s] = (uint16_t)(c < 24 ? 0 : c);
    uint32_t dd = dull[s] + 1u + (uint32_t)((Q15 - c) >> 13);
    if (rnd_next(&wear_rnd) < (uint32_t)(take > 2000u ? 65535u : take * 32u + 300u)) dull[s] = (uint8_t)(dd > 255u ? 255u : dd);
}

/* the tape sample under the head, as it sounds now: its coating (with the grains that have dropped out), bits lost */
static inline int32_t tape_read(uint32_t i)
{
    uint32_t s = slice_of(i);
    int32_t c = coat[s], x = ulaw_dec[tape[i]];
    if (c < Q15) {                              /* grains of 32 samples drop out as the coating thins (soft edges) */
        static uint32_t gi_last = ~0u;
        static int32_t g0, g1;
        uint32_t gi = i >> 5;
        if (gi != gi_last) {                    /* (a grain's strength: once a grain, not once a sample) */
            uint32_t seed = s * 2654435761u;
            g0 = gi == gi_last + 1u ? g1 : (int32_t)(hash32(gi ^ seed) >> 17);
            g1 = (int32_t)(hash32((gi + 1u) ^ seed) >> 17);
            gi_last = gi;
        }
        int32_t o0 = clampi((2 * c - g0) * 3, 0, Q15), o1 = clampi((2 * c - g1) * 3, 0, Q15);
        int32_t open = o0 + (((o1 - o0) * (int32_t)(i & 31u)) >> 5);
        x = mul15(x, open);
        if (c < 20000) {                        /* fewer bits as it thins */
            uint32_t lost = (uint32_t)(20000 - c) >> 11;   /* 0 .. 9 bits */
            x &= ~((1 << lost) - 1);
        }
    }
    return x;
}

/* the tape: one frame. in: the voices (to record); returns what the playback head hears */
static inline int32_t tape_frame(int32_t in, uint32_t inc, int32_t in_k, int32_t lp_k1)
{
    uint32_t L = loop_len;
    uint8_t rec = rec_arm && !protect;
    if (!L && !taking) {                        /* no tape yet: REC starts the first take */
        if (!rec || !inc) return 0;
        taking = 1;
        hd = hf = 0;
        rec_sum = rec_n = 0;
        slice_rec = ~0u;
    }
    if (!inc) { t_lp2 -= t_lp2 >> 10; return t_lp2; }   /* (stopped: what was under the head dies away) */
    in_lp += mul15(in - in_lp, in_k);           /* (the record head hears no higher than the tape keeps) */
    if (rec || taking) { rec_sum += in_lp; rec_n++; }
    hf += inc;
    uint32_t steps = hf >> 16;
    hf &= 0xFFFFu;
    int32_t out = t_prev + (int32_t)(((int64_t)(t_cur - t_prev) * (int32_t)hf) >> 16);
    if (steps) {
        int32_t nw = 0;
        if (rec || taking) { nw = rec_n > 64 ? rec_sum / rec_n : (int32_t)(((int64_t)rec_sum * (int32_t)recip_q16[rec_n]) >> 16); rec_sum = rec_n = 0; }
        int32_t sum = 0, heard = 0;
        for (uint32_t k = 0; k < steps; k++) {
            uint32_t i = hd;
            uint32_t s = slice_of(i);
            if (taking) {                       /* the first take: fresh tape, written as it comes */
                if ((i & ((1u << SLICE_SH) - 1u)) == 0) { coat[s] = Q15; dull[s] = 0; weak[s] = (uint8_t)(64u + (hash32(s ^ fm1_ms) >> 24) * 3u / 4u); }
                tape[i] = ulaw_enc(nw);
            } else if (rec) {                   /* on top: the new sound sticks where there is coating (or it re-coats) */
                if (s != slice_rec) {
                    slice_rec = s;
                    int32_t c = coat[s], c2 = c + mul15(recoat_q15, Q15 - c);
                    slice_ratio_q15 = c2 ? (int32_t)(((uint32_t)c << 15) / (uint32_t)c2) : Q15;
                    coat[s] = (uint16_t)c2;
                    dull[s] = (uint8_t)(dull[s] - (uint8_t)mul15(dull[s], recoat_q15));
                }
                int32_t old = ulaw_dec[tape[i]];
                tape[i] = ulaw_enc(mul15(old, slice_ratio_q15) + nw);
            }
            hd = i + 1u;
            if (taking && (hd >= TAPE_N || rec_close)) {   /* the end of the tape, or REC again: the loop closes */
                if (hd < TAPE_N && hd < 22050u / tape_div * 2u) {}   /* (half a second at least: it waits) */
                else {
                    rec_close = 0;
                    taking = 0;
                    L = hd;
                    uint32_t xf = 512u / tape_div;   /* the splice: a dip of a few ms where the ends meet */
                    for (uint32_t j = 0; j < xf; j++) {
                        int32_t g = (int32_t)(j * 32767u / xf);
                        tape[j] = ulaw_enc(mul15(ulaw_dec[tape[j]], g));
                        tape[L - 1u - j] = ulaw_enc(mul15(ulaw_dec[tape[L - 1u - j]], g));
                    }
                    for (uint32_t z = slice_of(L - 1u) + 1u; z < NSLICE; z++) coat[z] = 0;
                    loop_len = L;
                    hd = 0;
                }
            }
            if (!taking && L) {
                if (hd >= L) { hd = 0; passes++; }
                if ((hd & ((1u << SLICE_SH) - 1u)) == 0) wear_slice(slice_of(hd));
            }
            /* the playback head: right behind the record head, so what is recorded on top is heard as the tape keeps it */
            if (!taking && L && (steps <= 2u || k == 0u || k == steps >> 1)) { sum += tape_read(i < L ? i : 0u); heard++; }   /* (fast: two of what passes) */
        }
        if (taking || !L) { t_prev = t_cur = 0; }
        else {
            t_prev = t_cur;
            t_cur = heard > 1 ? sum / heard : sum;
            if (steps > 1u) t_prev = t_cur;     /* (fast: the average of what passed, no interpolation) */
        }
        out = t_prev + (int32_t)(((int64_t)(t_cur - t_prev) * (int32_t)hf) >> 16);
    }
    if (!L) return 0;
    /* the dulling: two one-poles, the slice under the head sets them */
    int32_t dk = lp_k1;
    t_lp1 += mul15(out - t_lp1, dk);
    t_lp2 += mul15(t_lp1 - t_lp2, dk);
    return t_lp2;
}

/* ================================================================================================ the block */
#define MIX_Q15 8000                            /* the voices' sum (eight voices and a chord fit) */
#define LIM_T 12500                             /* the limiter's threshold */
#define KNEE 13500                              /* clean below; above it a soft shoulder up to 16000 */
static int32_t out_dc[2], lim_env, lim_g = Q15;
static int32_t live_g = Q15;                    /* the clean voices in the output (none while recording on top) */
static const uint8_t harm_mul[5] = {1, 2, 4, 6, 8};   /* the ORGAN's drawbars, in half the 8' pitch: 16' 8' 4' 2 2/3' 2' */

static void remanence_block(int32_t *out, uint32_t frames)
{
    /* ---- the events from the main loop */
    while (nq_r != nq_w) {
        nev_t e = nq[nq_r % NQ];
        nq_r++;
        switch (e.type) {
        case EV_ON: voice_note_on(e.id, e.pitch); break;
        case EV_OFF: voice_note_off(e.id); break;
        default: voice_all_off(); break;
        }
    }
    if (tape_erase) { tape_erase = 0; tape_reset(); }

    for (uint32_t b = 0; b < frames; b += SUB) {
        uint32_t n = frames - b < SUB ? frames - b : SUB;
        arp_block(n);

        /* ---- the LFO */
        lfo_ph += lfo_inc * n;
        lfo_ph_pub = lfo_ph;
        int32_t lfo = lfo_on_now ? mul15(lfo_value(lfo_ph), lfo_depth_q15) : 0;
        int32_t vib = 0, ltone = 0, lswell = 0, lwow = 0;
        switch (lfo_target) {
        case LT_VIBRATO: vib = (lfo * 48) >> 15; break;            /* (a fifth of a semitone either way) */
        case LT_TONE: ltone = lfo >> 1; break;
        case LT_SWELL: lswell = lfo; break;
        default: lwow = (lfo * 256) >> 15; break;                   /* (a semitone either way) */
        }

        /* ---- the voices: their envelopes and their numbers for this block */
        uint32_t snd = sound % SOUNDS;
        int32_t tone = clampi(tone_q15 + ltone, 0, Q15), p2 = p2_q15, p3 = p3_q15;
        pd_t pa[NV], pb[NV];
        int32_t a0[NV], astep[NV], mixb[NV], dbar[5];
        uint32_t live = 0;
        if (snd == S_ORGAN) {
            uint32_t r = (uint32_t)tone * (REGISTRATIONS - 1u) >> 15, f = ((uint32_t)tone * (REGISTRATIONS - 1u) >> 7) & 255u;
            for (uint32_t k = 0; k < 5u; k++) {
                int32_t a = registration[r][k], bb = registration[r + 1u < REGISTRATIONS ? r + 1u : r][k];
                dbar[k] = (a * 256 + (bb - a) * (int32_t)f) * 3;   /* 0 .. 8 x 768: Q15 at 8 is 6144 a bar */
            }
        }
        for (uint32_t i = 0; i < NV; i++) {
            voice_t *v = &vo[i];
            if (v->stage == 1) {
                v->env += atk_step;
                if (v->env >= Q15) { v->env = Q15; v->stage = 2; }
            } else if (v->stage == 2) {
                if (v->env > sus_q15) { v->env = sus_q15 + (int32_t)(((int64_t)(v->env - sus_q15) * (dec_fall >> 9)) >> 15); }
                else v->env = sus_q15;
            } else {
                v->env = (int32_t)(((int64_t)v->env * (rel_fall >> 9)) >> 15);
                if (v->env < 16) v->env = 0;
            }
            v->perc = mul15(v->perc, 32600);        /* (the percussion: gone in a quarter of a second) */
            int32_t lvl = mul15(v->env, Q15 + (lswell >> 1) - (lswell ? 8192 : 0));
            voice_env_pub[i] = v->env;
            voice_pitch_pub[i] = v->pitch;
            a0[i] = v->amp;
            astep[i] = (lvl - v->amp) / (int32_t)SUB;
            v->amp = lvl;
            if (!lvl && !a0[i]) continue;
            live |= 1u << i;
            int32_t p = v->pitch + v->detune + vib;
            if (snd == S_ENSEMBLE) {
                pd_setup(&pa[i], p, 6000 + mul15(tone, 25000));
                pd_setup(&pb[i], p + 2, 4000 + mul15(tone, 20000));   /* (the voice wave, two hundredths of a semitone up) */
                mixb[i] = p3;                    /* VOICES: the strings .. the choir */
            } else if (snd == S_HORN) {
                int32_t e = mul15(v->env, v->env);   /* the brightness swells with the note: the "blat" */
                pd_setup(&pa[i], p, 3000 + mul15(tone, mul15(e, 28000)));
                pd_setup(&pb[i], p + 3 + (p3 >> 11), 2000 + mul15(tone, mul15(e, 22000)));   /* the second player */
                mixb[i] = p3 >> 1;
            } else {
                pa[i].inc = pitch_inc(p) >> 1;   /* (the 16': the drawbars are multiples of half the note) */
                mixb[i] = mul15(v->perc, p3);
            }
        }

        /* ---- the chorus's LFOs: ENSEMBLE slow and wide plus a quick shimmer; ORGAN a vibrato scanner; HORN a little */
        uint32_t c1 = snd == S_ORGAN ? 670000u : 60000u, c2 = snd == S_ORGAN ? 0u : 590000u;   /* (0.6 Hz and 6 Hz; 6.9 Hz) */
        int32_t dep = snd == S_ORGAN ? 4 + (p2 >> 10) : snd == S_ENSEMBLE ? 30 + (p2 >> 7) : 40;   /* frames */
        static uint32_t cd_prev[3];
        uint32_t cd0[3], cd1[3];                /* the three taps' delays at the block's start and end (Q8 frames) */
        ch_ph1 += c1 * n; ch_ph2 += c2 * n;
        for (uint32_t t = 0; t < 3u; t++) {
            int32_t m = sinq(ch_ph1 + t * 0x55555555u), sh = c2 ? sinq(ch_ph2 + t * 0x55555555u) : 0;
            cd0[t] = cd_prev[t];
            cd1[t] = (400u << 8) + (uint32_t)((m * dep + sh * (dep >> 3)) >> 7) + (uint32_t)(dep << 8);   /* (9 ms and up) */
            if (!cd0[t]) cd0[t] = cd1[t];
            cd_prev[t] = cd1[t];
        }
        int32_t cwet = snd == S_ENSEMBLE ? 18000 + mul15(p2, 14000) : snd == S_ORGAN ? mul15(p2, 26000) : 6000;

        /* ---- the tape's speed: the motor follows the keys, wow and flutter on top */
        int32_t tgt = tape_st_target + lwow;
        speed_st += (int32_t)(((int64_t)(tgt - speed_st) * motor_k) >> 15);
        if (speed_st - tgt < 3 && tgt - speed_st < 3) speed_st = tgt;
        int32_t mo_to = motor_on ? Q15 : 0;
        motor += (int32_t)(((int64_t)(mo_to - motor) * motor_k) >> 15);
        if (motor - mo_to < 40 && mo_to - motor < 40) motor = mo_to;
        motor_pub = motor;
        wow_ph += 61000u * n;                   /* 0.63 Hz */
        flut_ph += 640000u * n;                 /* 6.6 Hz */
        if (rnd_next(&drift_rnd) < 400u) drift_to = (int32_t)(rnd_next(&drift_rnd) % 41u) - 20;
        drift += (drift_to - drift) >> 6;
        int32_t fl = flutter_q15;
        int32_t wobble = (mul15(sinq(wow_ph), fl) * 40 >> 15) + (mul15(sinq(flut_ph), fl) * 8 >> 15) + (drift * (fl >> 8) >> 7);
        int32_t st = speed_st + wobble;
        speed_st_pub = speed_st;
        uint32_t ratio = (uint32_t)(((uint64_t)ratio_q16(st) * (uint32_t)motor) >> 15);
        ratio_now = ratio;
        uint32_t div = tape_div ? tape_div : 1u;
        uint32_t inc = ratio / div;             /* tape samples a frame, Q16 */
        /* the record head's filter: no higher than the tape keeps (0.4 of its rate, at this speed) */
        int32_t nyq_note = 0;
        switch (div) { case 2: nyq_note = 484; break; case 3: nyq_note = 456; break; case 4: nyq_note = 436; break;
                       case 6: nyq_note = 408; break; default: nyq_note = 388; break; }   /* (0.4 of the rate, quarter semitones) */
        int32_t in_k = (int32_t)(lp_k[clampi(nyq_note + (st >> 6), 0, 4 * 136)] >> 1);
        /* the playback's dulling, by the slice under the head */
        uint32_t hs = slice_of(hd);
        int32_t dl = hs < NSLICE ? dull[hs] : 0;
        int32_t cut = clampi(nyq_note + (st >> 6) - (dl * 7 >> 3) - 20, 50 * 4, 4 * 136);
        int32_t lp_k1 = (int32_t)(lp_k[cut] >> 1);
        int32_t hiss = hiss_q15;

        int32_t rsize = rev_size_q15, rmix = rev_mix_q15;
        int32_t rfb = 23500 + (int32_t)(((int64_t)rsize * 8600) >> 15);
        int32_t rdamp = 7000 + (int32_t)(((int64_t)(Q15 - rsize) * 12000) >> 15);
        uint32_t rlen[RV_C];
        for (uint32_t c = 0; c < RV_C; c++) rlen[c] = 900u + (uint32_t)(((uint64_t)(rv_comb_len[c] - 900u) * (uint32_t)rsize) >> 15);
        uint32_t elen = (uint32_t)clampi(echo_len, 64, (int32_t)ECHO_N - 4);
        int32_t efb = echo_fb_q15, emix = echo_mix_q15;
        int32_t tlev = 0;
        int32_t mix_now = mul15(MIX_Q15, voices_q15);
        int32_t live_to = rec_arm && !protect && loop_len && !taking && motor_on ? 0 : Q15;

        for (uint32_t s = 0; s < n; s++) {
            /* the voices, mono */
            int32_t sum = 0, breath = 0;
            for (uint32_t i = 0; i < NV; i++) {
                if (!(live >> i & 1u)) continue;
                voice_t *v = &vo[i];
                int32_t a = a0[i] + astep[i] * (int32_t)s, y;
                if (snd == S_ORGAN) {
                    uint32_t base = v->ph[0] += pa[i].inc;   /* (the drawbars: the sine table as it is, no interpolation) */
                    y = (sine1k[base >> 22] * dbar[0] + sine1k[(base * 2u) >> 22] * dbar[1] + sine1k[(base * 4u) >> 22] * dbar[2] +
                         sine1k[(base * 6u) >> 22] * (dbar[3] + mixb[i] / 3) + sine1k[(base * 8u) >> 22] * dbar[4]) >> 14;
                } else {
                    v->ph[0] += pa[i].inc;
                    v->ph[1] += pb[i].inc;
                    int32_t x1 = pd_saw(&pa[i], v->ph[0]);
                    int32_t x2 = snd == S_ENSEMBLE ? pd_reso(&pb[i], v->ph[1]) : pd_saw(&pb[i], v->ph[1]);
                    y = x1 + mul15(x2 - x1, mixb[i]);
                }
                sum += mul15(y, a);
                breath += a;
            }
            if (snd == S_HORN && breath) {      /* BREATH: a little noise, as loud as the notes that blow it */
                int32_t nz = (int32_t)rnd_next(&v_rnd) - 32768;
                breath_lp += (nz - breath_lp) >> 1;
                sum += mul15(mul15(breath_lp, breath >> 2), mul15(p2, 7000));
            }
            int32_t dry = mul15(sum, mix_now);
            /* the ensemble chorus: three taps, a third of a turn apart (left, middle, right) */
            ch_buf[ch_w & (CH_N - 1u)] = (int16_t)clampi(dry, -32767, 32767);
            uint32_t fs_ = s * 4096u;          /* (the taps glide across the block, from its start to the next's) */
            int32_t t1 = ch_tap(cd0[0] + (uint32_t)(((int32_t)(cd1[0] - cd0[0]) * (int32_t)fs_) >> 16));
            int32_t t2 = ch_tap(cd0[1] + (uint32_t)(((int32_t)(cd1[1] - cd0[1]) * (int32_t)fs_) >> 16));
            int32_t t3 = ch_tap(cd0[2] + (uint32_t)(((int32_t)(cd1[2] - cd0[2]) * (int32_t)fs_) >> 16));
            ch_w++;
            int32_t lv_l = dry + mul15(((t1 * 2 + t2) * 21845 >> 16) - dry, cwet), lv_r = dry + mul15(((t3 * 2 + t2) * 21845 >> 16) - dry, cwet);
            /* the tape: the voices onto it (when REC), and what the playback head hears */
            int32_t tp = tape_frame((lv_l + lv_r) >> 1, inc, in_k, lp_k1);
            if (hiss && loop_len) {             /* bare tape: hiss, as the motor runs */
                int32_t nz = (int32_t)rnd_next(&hiss_rnd) - 32768;
                hiss_lp += (nz - hiss_lp) >> 2;
                tp += mul15(mul15(hiss_lp, hiss), mul15(motor, 1400));
            }
            int32_t ta = tp < 0 ? -tp : tp;
            if (ta > tlev) tlev = ta;
            /* recording on top: the voices are heard only through the tape (as it keeps them), not clean */
            live_g += (live_to - live_g) >> 8;
            int32_t dlv = mul15(lv_l, live_g) + tp, drv = mul15(lv_r, live_g) + tp;
            int32_t mono = (dlv + drv) >> 1;
            /* the reverb */
            int32_t rin = mono >> 2, racc = 0;
            for (uint32_t c = 0; c < RV_C; c++) {
                int32_t d = rv_comb[c][(rv_w - rlen[c]) & 4095u];
                rv_lp[c] += (int32_t)(((int64_t)(d - rv_lp[c]) * (Q15 - rdamp)) >> 15);
                rv_comb[c][rv_w & 4095u] = (int16_t)clampi(rin + mul15(rv_lp[c], rfb), -32767, 32767);
                racc += d;
            }
            racc >>= 1;
            int32_t rl = allpass(1, allpass(0, racc)), rr = allpass(3, allpass(2, racc));
            rv_w++;
            /* the echo */
            int32_t e = ulaw_dec[echo_buf[(echo_w - elen) & (ECHO_N - 1u)]] * 2;
            echo_lp += (e - echo_lp) >> 2;
            e = echo_lp;
            echo_buf[echo_w & (ECHO_N - 1u)] = ulaw_enc(softq(mono + mul15(e, efb)) >> 1);
            echo_w++;
            int32_t o[2];
            int32_t wet_e = mul15(e, emix);
            o[0] = dlv + mul15(rl, rmix) * 2 + wet_e;
            o[1] = drv + mul15(rr, rmix) * 2 + wet_e;
            int32_t pk = 0;
            for (uint32_t c = 0; c < 2u; c++) {
                o[c] = mul15(o[c], 26000);
                out_dc[c] += o[c] - (out_dc[c] >> 9);
                o[c] -= out_dc[c] >> 9;
                int32_t a = o[c] < 0 ? -o[c] : o[c];
                if (a > pk) pk = a;
            }
            /* the limiter: the peak at once, the gain down in a third of a millisecond and back up slowly */
            if (pk > lim_env) lim_env = pk; else lim_env -= lim_env >> 13;
            int32_t gt = lim_env > LIM_T ? (int32_t)((uint32_t)LIM_T * 32768u / (uint32_t)lim_env) : Q15;
            lim_g += gt < lim_g ? (gt - lim_g) >> 4 : (gt - lim_g) >> 11;
            for (uint32_t c = 0; c < 2u; c++) {
                int32_t v = mul15(o[c], lim_g), a = v < 0 ? -v : v;
                if (a > KNEE) {
                    int32_t ee = clampi(a - KNEE, 0, 16383);
                    a = KNEE + mul15(softq(ee << 3), 16000 - KNEE);
                    v = v < 0 ? -a : a;
                }
                out[2u * (b + s) + c] += v;
            }
        }
        head_pub = hd;
        /* ---- once in a while: the levels */
        static uint32_t win, tmax;
        if (tlev > (int32_t)tmax) tmax = (uint32_t)tlev;
        win += n;
        if (win >= 2048u) {
            win = 0;
            out_lev_pub = lim_env;
            lim_pub = lim_g;
            tape_lev_pub = (int32_t)tmax;
            tmax = 0;
        }
    }
}
