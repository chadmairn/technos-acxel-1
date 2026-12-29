/* SPDX-License-Identifier: MPL-2.0
 * Technos Acxel-1 app on fm1-base. Keys and MIDI play a 4-voice x
 * 32-partial additive engine. Every panel control works (0.1.6):
 * MIDI Grapher link (0.1.5, HOLD sustain 0.1.6): CC20-51 partial levels 1-32 and
 * CC52-67 envelope points 1-16 (value/127), CC70 COLOR -10..+10,
 * CC71 TIME -4..+4 steps, CC72 MORPH 0..100, CC73 NOISE 0..100,
 * CC74 GENERATE trigger (value >= 64; seed from CC75 low 7 bits
 * plus CC76 high 7 bits, 1..9999, seed 0 or unset is random like
 * hold SEL), CC77 MUTATE trigger (>= 64, gentle level and
 * envelope perturbation only, noise untouched), CC78 HOLD latch
 * set-state (>= 64 latches on, below 64 latches off, matching the
 * companion sending 127 for on and 0 for off). CC1 mod
 * wheel still drives COLOR. CC edits persist like hand edits and
 * sounding notes take them live.
 * hold SEL on the main page about a second: GENERATE, a seeded
 * musical random spectrum and envelope (GEN plus seed is its name,
 * SAVE keeps it, PRESET resets to a factory sound),
 * PRESET Bell / Voice Ah / Pond drop, ALGORITHM cycles morph pairs,
 * SELECT picks a partial, K1 COLOR, K2 TIME, K3/K4 follow the page,
 * EDIT amplitude/integer/beating spectra, SEL partial select,
 * ENV envelope breakpoints, LFO vibrato/tremolo, FX chorus,
 * ARP arpeggiator, SEQ last-16-notes sequencer (PLAY/REC too),
 * GLO settings (splash, brightness, MIDI channel, master tune),
 * OCT- / OCT+, HOME panic, SAVE stores settings and the edited sound.
 * Boot splash: red LED-grid scroll "FORGET TECHNOLOGY, THINK MUSIC"
 * 3.2 s, then title and spectrum bars 0.8 s, skippable by any key,
 * button or encoder, never blocks audio. */
#include "fastmath.h"
#include "acxel_engine.h"
#include "boot_splash.h"

#define SET_MAGIC 0x41435831u            /* "ACX1" */
typedef struct {
    uint32_t magic;
    int8_t octave;                       /* -2..+2 */
    uint8_t preset;                      /* 0 Bell, 1 Voice Ah, 2 Pond drop */
    int8_t color;                        /* -10..+10, /10 = tilt */
    int8_t time_steps;                   /* -4..+4, stretch = 2^(steps/2) */
    uint8_t splash_on;
    uint8_t rsv[2];                      /* end of the 0.1.2 layout (12 bytes) */
    uint8_t brightness;                  /* 0..3 = 25/50/75/100 percent */
    uint8_t midi_ch;                     /* 0 omni, 1..16 */
    int8_t tune_cents;                   /* -50..+50 in 5s */
    uint8_t morph_pair;                  /* 0 Bell>Voice 1 Voice>Pond 2 Pond>Bell */
    uint8_t morph;                       /* 0..100 */
    uint8_t noise;                       /* 0..100 residual */
    uint8_t fx_on, fx_mix, fx_rate;      /* mix 0..100, rate in 0.1 Hz */
    uint8_t lfo_on, lfo_rate, lfo_depth; /* rate in 0.1 Hz, depth 0..100 */
    uint8_t arp_on, arp_tempo, arp_gate; /* bpm, gate percent */
    uint8_t seq_tempo, seq_gate;
    uint8_t edited;                      /* edited sound below is valid */
    uint8_t level_pct[32];
    uint8_t ratio_int[32];               /* 0 = factory ratio */
    int8_t beat_cents[32];
    uint8_t env_pct[16];
    uint16_t gen_seed;                   /* 0.1.4: 1..9999, 0 = none */
    uint8_t gen_active;                  /* generated sound is the preset */
    uint8_t gen_rsv;
} settings_t;
static settings_t set;
static uint8_t set_dirty;

static const AcxelPreset *const PRESETS[3] = {
    &acxel_preset_bell, &acxel_preset_voice_ah, &acxel_preset_pond_drop
};
static const char *const PRESET_NAME[3] = {"BELL", "VOICE AH", "POND DROP"};
static const char *const PAIR_NAME[3] = {
    "BELL TO VOICE", "VOICE TO POND", "POND TO BELL"
};

static AcxelEngine engine;
static AcxelPreset user_preset;          /* edited copy of set.preset */
static AcxelPreset gen_base;             /* generated sound, before edits */
static AcxelPreset eff_preset;           /* user_preset morphed to pair B */
static BootSplash boot_splash_state;
static volatile int32_t last_note = -1;
static float gain_now;

enum { PG_PLAY, PG_EDIT, PG_SEL, PG_ENV, PG_LFO, PG_FX, PG_ARP, PG_SEQ,
       PG_GLO, PG_ALGO };
static uint8_t page, edit_mode, sel_partial, env_bp, glo_item, rec_arm;
static uint32_t sel_down_ms;             /* GENERATE long-press state */
static uint8_t sel_armed, sel_fired;
static uint8_t held[128];                /* physically held, keys or MIDI */
static uint8_t latched[128];             /* kept sounding by HOLD */
static uint8_t hold_on;
static uint16_t cc_seed;                 /* CC75 low 7 bits, CC76 high 7 */
enum { MIDI_MSG_NONE, MIDI_MSG_GENERATE, MIDI_MSG_MUTATE,
       MIDI_MSG_HOLD_ON, MIDI_MSG_HOLD_OFF };
/* midi_in runs inside app_render, before the ui struct exists in
   this file, so it only raises these flags. app_frame turns them
   into a redraw and an app_say message on the UI side. */
static volatile uint8_t midi_redraw;
static volatile uint8_t midi_msg;
static uint8_t seq_notes[16], seq_len, seq_playing, seq_step;
static int32_t seq_current = -1, arp_current = -1;
static int32_t arp_count, arp_gate_count, seq_count, seq_gate_count;
static uint8_t arp_step;

static float note_freq(int32_t note)
{
    return 440.0f * fm_exp2f((float)(note - 69) / 12.0f +
                             (float)set.tune_cents / 1200.0f);
}
/* ------------------------------------------------------------ GENERATE ---
 * Seeded musical random sound. The seed alone rebuilds the sound, so
 * SAVE only stores the seed (plus any later hand edits on top).
 * Harmonic-weighted spectrum with formant bumps, occasional
 * inharmonic stretch, varied envelope. Runs once per button hold,
 * never in the audio path. */
static uint32_t gen_rng;
static float gen_rand(void)              /* 0..1, xorshift32 */
{
    uint32_t s = gen_rng;
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    gen_rng = s;
    return (float)(s >> 8) * (1.0f / 16777216.0f);
}
static float gen_range(float lo, float hi)
{
    return lo + (hi - lo) * gen_rand();
}
static void gen_make(uint16_t seed, AcxelPreset *p)
{
    enum { GEN_PLUCK, GEN_SUSTAIN, GEN_GLASS, GEN_REED } fam;
    float rolloff, even_f, drop_base, stretch, inharm_p, inharm_c;
    float bump_c[3], bump_w[3], bump_h[3];
    float max_level = 0.0f, sum_level = 0.0f, peak_env = 0.0f;
    int i, b, nbump;
    gen_rng = (uint32_t)seed * 2654435761u + 0x9E3779B9u;
    if (!gen_rng) gen_rng = 0x2545F491u;
    {
        float r = gen_rand();
        fam = r < 0.35f ? GEN_PLUCK : r < 0.60f ? GEN_SUSTAIN :
              r < 0.80f ? GEN_GLASS : GEN_REED;
    }
    rolloff = fam == GEN_PLUCK ? gen_range(0.9f, 1.6f) :
              fam == GEN_SUSTAIN ? gen_range(0.6f, 1.1f) :
              fam == GEN_GLASS ? gen_range(0.8f, 1.4f) :
                                 gen_range(0.7f, 1.2f);
    even_f = fam == GEN_REED ? gen_range(0.15f, 0.4f) :
             gen_rand() < 0.12f ? gen_range(0.3f, 0.55f) :
                                  gen_range(0.7f, 1.15f);
    drop_base = fam == GEN_GLASS ? 0.10f : 0.04f;
    stretch = fam == GEN_GLASS ? gen_range(0.002f, 0.012f) :
              gen_rand() < 0.25f ? gen_range(0.0f, 0.002f) : 0.0f;
    inharm_p = fam == GEN_GLASS ? 0.35f : 0.08f;
    inharm_c = fam == GEN_GLASS ? 90.0f : 40.0f;
    nbump = 1 + (int)(gen_rand() * 2.99f);
    for (b = 0; b < 3; b++) {
        bump_c[b] = gen_range(0.5f, 3.5f);      /* log2 of partial */
        bump_w[b] = gen_range(0.5f, 1.2f);      /* octaves */
        bump_h[b] = gen_range(0.5f, 2.0f);
    }
    p->name = "GEN";
    for (i = 0; i < ACXEL_PARTIALS; i++) {
        float harm = (float)(i + 1);
        float lg = fm_log2f(harm);
        float level = fm_exp2f(-rolloff * lg);
        float ratio = harm * (1.0f + stretch * (float)i);
        for (b = 0; b < nbump; b++) {
            float d = (lg - bump_c[b]) / bump_w[b];
            level *= 1.0f + bump_h[b] * fm_expf(-d * d);
        }
        if (i && (i % 2)) level *= even_f;       /* even partials */
        level *= fm_exp2f(gen_range(-0.7f, 0.7f) *
                          (i < 4 ? 0.4f : 1.0f));
        if (i >= 4 && gen_rand() < drop_base + 0.35f * (float)i / 31.0f)
            level *= gen_range(0.05f, 0.2f);     /* sparse, not silent */
        if (i >= 2 && gen_rand() < inharm_p)
            ratio *= fm_exp2f(gen_range(-inharm_c, inharm_c) *
                              (1.0f / 1200.0f));
        if (i && ratio < p->ratio[i - 1] + 0.05f)
            ratio = p->ratio[i - 1] + 0.05f;
        p->ratio[i] = ratio > 110.0f ? 110.0f : ratio;
        p->level[i] = level;
        if (level > max_level) max_level = level;
        p->beat[i] = gen_rand() < 0.3f ? 0.0f :
            (float)(int32_t)(gen_range(-1.0f, 1.0f) *
                    (fam == GEN_GLASS ? 20.0f : 12.0f) *
                    (0.3f + 0.7f * (float)i / 31.0f));
    }
    if (gen_rand() < 0.12f) {                    /* sub-octave partial */
        p->ratio[0] = 0.5f;
        p->level[0] *= 0.7f;
    }
    for (i = 0; i < ACXEL_PARTIALS; i++) {
        p->level[i] /= max_level;
        sum_level += p->level[i];
    }
    if (p->level[0] < 0.6f && p->ratio[0] == 1.0f) {
        sum_level += 0.75f - p->level[0];
        p->level[0] = 0.75f;                    /* pitch anchor */
    }
    if (p->ratio[0] == 0.5f && p->level[1] < 0.7f) {
        sum_level += 0.85f - p->level[1];
        p->level[1] = 0.85f;
    }
    /* Envelope: family shape plus a little hand-drawn wobble. */
    {
        float attack = fam == GEN_PLUCK || fam == GEN_GLASS ? 1.0f :
                       gen_range(1.0f, 4.0f);
        float decay_k = fam == GEN_PLUCK ? gen_range(2.5f, 5.0f) :
                        fam == GEN_GLASS ? gen_range(1.5f, 3.5f) : 0.0f;
        float peak_at = fam == GEN_SUSTAIN && gen_rand() < 0.4f ?
                        gen_range(6.0f, 10.0f) : attack;
        float plateau = gen_range(0.7f, 1.0f);
        float hump_at = gen_range(8.0f, 11.0f);
        for (i = 0; i < ACXEL_BREAKPOINTS; i++) {
            float x = (float)i, env;
            if (decay_k > 0.0f) {
                env = i == 0 ? 0.0f :
                      fm_expf(-decay_k * (x - 1.0f) / 14.0f);
                if (fam == GEN_GLASS) {
                    float d = (x - hump_at) / 2.0f;
                    env += 0.25f * fm_expf(-d * d);
                }
            } else if (x < peak_at) {
                float t = peak_at > 0.0f ? x / peak_at : 1.0f;
                env = t * t * (3.0f - 2.0f * t);
            } else if (i >= ACXEL_BREAKPOINTS - 4) {
                float t = (float)(ACXEL_BREAKPOINTS - 1 - i) / 3.0f;
                env = plateau * t * t * (3.0f - 2.0f * t);
            } else
                env = plateau - 0.15f * (x - peak_at) / 15.0f;
            if (i && i < ACXEL_BREAKPOINTS - 1)
                env += gen_range(-0.05f, 0.05f);
            p->env[i] = fm_clampf(env, 0.0f, 1.0f);
            if (p->env[i] > peak_env) peak_env = p->env[i];
        }
    }
    p->env[0] = 0.0f;
    p->env[ACXEL_BREAKPOINTS - 1] = 0.0f;
    if (peak_env > 0.0f)
        for (i = 0; i < ACXEL_BREAKPOINTS; i++) p->env[i] /= peak_env;
    p->duration = fam == GEN_PLUCK ? gen_range(1.4f, 3.2f) :
                  fam == GEN_SUSTAIN ? gen_range(2.5f, 5.0f) :
                  fam == GEN_GLASS ? gen_range(2.0f, 4.5f) :
                                     gen_range(1.8f, 3.5f);
    p->decay_power = fam == GEN_PLUCK ? gen_range(0.4f, 0.85f) :
                     fam == GEN_SUSTAIN ? gen_range(0.05f, 0.3f) :
                     fam == GEN_GLASS ? gen_range(0.3f, 0.7f) :
                                        gen_range(0.15f, 0.4f);
    /* Loudness near Bell single notes, limiter unslammed: 24 seeds
       measured on the host peaked 0.04 to 0.06 at a 3.8 target. */
    p->gain = fm_clampf(5.0f / sum_level, 0.45f, 2.1f);
}
static void rebuild_eff(void)
{
    const AcxelPreset *b = PRESETS[(set.morph_pair + 1) % 3];
    float m = (float)set.morph / 100.0f;
    int i;
    eff_preset = user_preset;
    if (m > 0.0f) {
        for (i = 0; i < ACXEL_PARTIALS; i++) {
            eff_preset.level[i] = user_preset.level[i] * (1.0f - m) +
                                  b->level[i] * m;
            eff_preset.ratio[i] = fm_exp2f(
                fm_log2f(user_preset.ratio[i]) * (1.0f - m) +
                fm_log2f(b->ratio[i]) * m);
            eff_preset.beat[i] = user_preset.beat[i] * (1.0f - m) +
                                 b->beat[i] * m;
        }
        for (i = 0; i < ACXEL_BREAKPOINTS; i++)
            eff_preset.env[i] = user_preset.env[i] * (1.0f - m) +
                                b->env[i] * m;
        eff_preset.duration = user_preset.duration * (1.0f - m) +
                              b->duration * m;
        eff_preset.decay_power = user_preset.decay_power * (1.0f - m) +
                                 b->decay_power * m;
        eff_preset.gain = user_preset.gain * (1.0f - m) + b->gain * m;
    }
    acxel_refresh(&engine);
}
static void apply_params(void)
{
    engine.color = (float)set.color / 10.0f;
    engine.time_stretch = fm_exp2f((float)set.time_steps * 0.5f);
    engine.noise_level = (float)set.noise / 100.0f;
    engine.lfo_on = set.lfo_on;
    engine.lfo_rate = (float)set.lfo_rate / 10.0f;
    engine.lfo_depth = (float)set.lfo_depth / 100.0f;
    engine.fx_on = set.fx_on;
    engine.fx_mix = (float)set.fx_mix / 100.0f;
    engine.fx_rate = (float)set.fx_rate / 10.0f;
}
static void load_preset(int keep_edits)
{
    int i;
    if (set.gen_active && set.gen_seed) {
        gen_make(set.gen_seed, &gen_base);
        user_preset = gen_base;
    } else
        user_preset = *PRESETS[set.preset];
    if (keep_edits && set.edited) {
        for (i = 0; i < ACXEL_PARTIALS; i++) {
            user_preset.level[i] = (float)set.level_pct[i] / 100.0f;
            if (set.ratio_int[i])
                user_preset.ratio[i] = (float)set.ratio_int[i];
            user_preset.beat[i] = (float)set.beat_cents[i];
        }
        for (i = 0; i < ACXEL_BREAKPOINTS; i++)
            user_preset.env[i] = (float)set.env_pct[i] / 100.0f;
    }
    rebuild_eff();
}
static void mark_edited(void)
{
    int i;
    const AcxelPreset *base = PRESETS[set.preset];
    if (set.gen_active && set.gen_seed) {
        gen_make(set.gen_seed, &gen_base);   /* exact inharmonic ratios */
        base = &gen_base;
    }
    set.edited = 1;
    for (i = 0; i < ACXEL_PARTIALS; i++) {
        set.level_pct[i] = (uint8_t)(user_preset.level[i] * 100.0f + 0.5f);
        set.ratio_int[i] = user_preset.ratio[i] == base->ratio[i] ? 0 :
            (uint8_t)(user_preset.ratio[i] + 0.5f);
        set.beat_cents[i] = (int8_t)user_preset.beat[i];
    }
    for (i = 0; i < ACXEL_BREAKPOINTS; i++)
        set.env_pct[i] = (uint8_t)(user_preset.env[i] * 100.0f + 0.5f);
    set_dirty = 1;
    rebuild_eff();
}
/* Persist a level or envelope edit (the MIDI Grapher path) without
   the gen_make that mark_edited runs to compare ratios. Levels and
   envelope are rewritten from user_preset. Ratio and beating edits
   already stored are kept as they are. On the first edit ratio_int
   stays 0 for every partial, meaning the factory or generated
   ratio, which is exact because a level edit never moves a ratio. */
static void mark_edited_light(void)
{
    int i;
    if (!set.edited) {
        for (i = 0; i < ACXEL_PARTIALS; i++) {
            set.ratio_int[i] = 0;
            set.beat_cents[i] = (int8_t)user_preset.beat[i];
        }
    }
    set.edited = 1;
    for (i = 0; i < ACXEL_PARTIALS; i++)
        set.level_pct[i] = (uint8_t)(user_preset.level[i] * 100.0f + 0.5f);
    for (i = 0; i < ACXEL_BREAKPOINTS; i++)
        set.env_pct[i] = (uint8_t)(user_preset.env[i] * 100.0f + 0.5f);
    set_dirty = 1;
    rebuild_eff();                       /* held notes update live */
}
/* GENERATE core, no UI: hold SEL and MIDI CC74 share it. A seed of
   0 means random, the hold SEL behaviour. Seeds above 9999 clamp. */
static void generate_with_seed(uint16_t seed)
{
    if (!seed) {
        static uint32_t gen_count;
        uint32_t h = plat_ms() * 2654435761u ^
                     (++gen_count * 2246822519u) ^ engine.noise_state ^
                     (uint32_t)(last_note + 1) * 3266489917u;
        seed = (uint16_t)(1u + (h ^ (h >> 13)) % 9999u);
        if (seed == set.gen_seed)
            seed = (uint16_t)(seed % 9999u + 1u);
    } else if (seed > 9999u)
        seed = 9999u;
    set.gen_seed = seed;
    set.gen_active = 1;
    set.edited = 0;
    set.morph = 0;
    set.morph_pair = set.preset;
    set_dirty = 1;
    page = PG_PLAY;
    gen_make(seed, &gen_base);
    user_preset = gen_base;
    rebuild_eff();                       /* held notes take the new sound */
}
/* MUTATE: a gentle nudge to levels and envelope only. Multiplying
   keeps silent partials silent and zero envelope points at zero,
   and the noise residual is never touched, so no hiss is added. */
static void mutate_sound(void)
{
    static uint32_t mut_count;
    int i;
    gen_rng = plat_ms() * 2246822519u ^ (++mut_count * 3266489917u) ^
              engine.noise_state ^ (uint32_t)(last_note + 1) * 2654435761u;
    if (!gen_rng) gen_rng = 0x2545F491u;
    for (i = 0; i < ACXEL_PARTIALS; i++)
        user_preset.level[i] = fm_clampf(
            user_preset.level[i] * fm_exp2f(gen_range(-0.4f, 0.4f)),
            0.0f, 1.0f);
    for (i = 0; i < ACXEL_BREAKPOINTS; i++)
        user_preset.env[i] = fm_clampf(
            user_preset.env[i] * fm_exp2f(gen_range(-0.18f, 0.18f)),
            0.0f, 1.0f);
    mark_edited_light();
}

static void sound_on(int32_t note, uint32_t vel)
{
    last_note = note;
    acxel_note_on(&engine, &eff_preset, note_freq(note),
                  vel ? (float)vel / 127.0f : 0.8f);
}
static void sound_off(int32_t note)
{
    acxel_note_off(&engine, note_freq(note));
    if (last_note == note)
        last_note = -1;
}
static void note_on(int32_t note, uint32_t vel)
{
    if (note < 0 || note > 127)
        return;
    held[note] = 1;
    latched[note] = 0;                   /* physically held again */
    if (rec_arm && !seq_playing) {       /* SEQ remembers last 16 played */
        int i;
        if (seq_len == 16) {
            for (i = 0; i < 15; i++) seq_notes[i] = seq_notes[i + 1];
            seq_len = 15;
        }
        seq_notes[seq_len++] = (uint8_t)note;
    }
    if (!set.arp_on)
        sound_on(note, vel);
}
static void note_off(int32_t note)
{
    if (note < 0 || note > 127)
        return;
    held[note] = 0;
    if (hold_on) {                       /* HOLD keeps it sounding */
        latched[note] = 1;
        if (!set.arp_on)
            acxel_voice_hold(&engine, note_freq(note), 1);
        return;
    }
    if (set.arp_on) {
        if (arp_current == note) {
            sound_off(note);
            arp_current = -1;
        }
    } else if (note != seq_current)
        sound_off(note);
}

/* HOLD latch (CC78, set-state: 127 on, 0 off from the companion).
   Turning it on latches the notes held right now, and notes played
   while it is on latch at note-off. Turning it off releases every
   latched note that is not physically held. Sending the state it
   is already in is harmless. Sequencer notes are never released
   here. HOME panic clears it. */
static void set_hold(int on)
{
    int i;
    if (on) {
        hold_on = 1;
        for (i = 0; i < 128; i++)
            if (held[i]) {
                latched[i] = 1;
                if (!set.arp_on)
                    acxel_voice_hold(&engine, note_freq(i), 1);
            }
        return;
    }
    hold_on = 0;
    for (i = 0; i < 128; i++) {
        if (!latched[i])
            continue;
        latched[i] = 0;
        if (held[i] || i == seq_current)
            continue;                    /* still held, or the SEQ note */
        if (set.arp_on) {
            if (arp_current == i) {
                sound_off(i);
                arp_current = -1;
            }
        } else
            sound_off(i);
    }
}

static void midi_in(void)
{
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu, d2 = pkt >> 24;
        if (set.midi_ch && (st & 0x0Fu) != (uint32_t)(set.midi_ch - 1) &&
            (st & 0xF0u) >= 0x80u && (st & 0xF0u) <= 0xE0u)
            continue;
        if ((st & 0xF0u) == 0x90u && d2)
            note_on((int32_t)d1, d2);
        else if ((st & 0xF0u) == 0x80u || (st & 0xF0u) == 0x90u)
            note_off((int32_t)d1);
        else if ((st & 0xF0u) == 0xB0u) {
            /* MIDI Grapher link. Bipolar and percent controls use
               rounded scaling, so 0, 64 and 127 land on the low
               end, the middle and the high end of each range. */
            uint32_t cc = d1, v = d2 & 0x7Fu;
            if (cc == 1u) {              /* mod wheel: COLOR, as before */
                set.color = (int8_t)((int32_t)v * 20 / 127 - 10);
                set_dirty = 1;
                apply_params();
                midi_redraw = 1;
            } else if (cc >= 20u && cc <= 51u) {
                sel_partial = (uint8_t)(cc - 20u);
                user_preset.level[sel_partial] = (float)v / 127.0f;
                mark_edited_light();
                midi_redraw = 1;
            } else if (cc >= 52u && cc <= 67u) {
                env_bp = (uint8_t)(cc - 52u);
                user_preset.env[env_bp] = (float)v / 127.0f;
                mark_edited_light();
                midi_redraw = 1;
            } else if (cc == 70u) {      /* COLOR -10..+10 */
                set.color = (int8_t)(((int32_t)v * 20 + 63) / 127 - 10);
                set_dirty = 1;
                apply_params();
                midi_redraw = 1;
            } else if (cc == 71u) {      /* TIME -4..+4 steps */
                set.time_steps = (int8_t)(((int32_t)v * 8 + 63) / 127 - 4);
                set_dirty = 1;
                apply_params();
                midi_redraw = 1;
            } else if (cc == 72u) {      /* MORPH 0..100 */
                set.morph = (uint8_t)(((int32_t)v * 100 + 63) / 127);
                set_dirty = 1;
                rebuild_eff();
                midi_redraw = 1;
            } else if (cc == 73u) {      /* NOISE 0..100 */
                set.noise = (uint8_t)(((int32_t)v * 100 + 63) / 127);
                set_dirty = 1;
                apply_params();
                midi_redraw = 1;
            } else if (cc == 74u) {      /* GENERATE trigger */
                if (v >= 64u) {
                    generate_with_seed(cc_seed);
                    midi_msg = MIDI_MSG_GENERATE;
                    midi_redraw = 1;
                }
            } else if (cc == 75u)        /* seed, low 7 bits */
                cc_seed = (uint16_t)((cc_seed & ~0x7Fu) | v);
            else if (cc == 76u)          /* seed, high 7 bits */
                cc_seed = (uint16_t)((cc_seed & 0x7Fu) | (v << 7));
            else if (cc == 77u) {        /* MUTATE trigger */
                if (v >= 64u) {
                    mutate_sound();
                    midi_msg = MIDI_MSG_MUTATE;
                    midi_redraw = 1;
                }
            } else if (cc == 78u) {      /* HOLD latch, set-state */
                set_hold(v >= 64u);      /* 127 on, 0 off */
                midi_msg = hold_on ? MIDI_MSG_HOLD_ON :
                                     MIDI_MSG_HOLD_OFF;
                midi_redraw = 1;
            }
        }
    }
}

/* ARP and SEQ step clocks, advanced by render blocks (5.8 ms grain,
   tempo exact over time). Eighth notes: step = 30 / bpm seconds. */
static int32_t step_samples(uint32_t bpm)
{
    return (int32_t)(44100.0f * 30.0f / (float)bpm);
}
static void scheduler(uint32_t n)
{
    if (set.arp_on) {
        if (arp_gate_count > 0 && (arp_gate_count -= (int32_t)n) <= 0 &&
            arp_current >= 0) {
            sound_off(arp_current);
            arp_current = -1;
        }
        arp_count -= (int32_t)n;
        while (arp_count <= 0) {
            int32_t notes[16], count = 0, i;
            int32_t step = step_samples(set.arp_tempo);
            arp_count += step;
            for (i = 0; i < 128 && count < 16; i++)
                if (held[i] || latched[i]) notes[count++] = i;
            if (!count) {
                arp_step = 0;
                break;
            }
            if (arp_current >= 0)
                sound_off(arp_current);
            arp_current = notes[arp_step % count];
            arp_step = (uint8_t)((arp_step + 1) % count);
            sound_on(arp_current, 100);
            arp_gate_count = step * set.arp_gate / 100;
        }
    }
    if (seq_playing && seq_len) {
        if (seq_gate_count > 0 && (seq_gate_count -= (int32_t)n) <= 0 &&
            seq_current >= 0) {
            sound_off(seq_current);
            seq_current = -1;
        }
        seq_count -= (int32_t)n;
        while (seq_count <= 0) {
            int32_t step = step_samples(set.seq_tempo);
            seq_count += step;
            if (seq_current >= 0)
                sound_off(seq_current);
            seq_current = seq_notes[seq_step % seq_len];
            seq_step = (uint8_t)((seq_step + 1) % seq_len);
            sound_on(seq_current, 100);
            seq_gate_count = step * set.seq_gate / 100;
        }
    }
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    static float mono[256];
    uint32_t i;
    float gain = (float)master_q12 / 4096.0f * 7200000.0f;
    midi_in();
    if (n > 256u)
        n = 256u;
    scheduler(n);
    acxel_render(&engine, mono, (int)n);
    for (i = 0; i < n; i++) {
        float s;
        gain_now += (gain - gain_now) * 0.004f;
        s = mono[i] * gain_now;
        /* Engine already soft-limits at 0.9; a second tanh here only
           added chord distortion (0.1.3). Clamp is a safety net. */
        if (s > 7900000.0f) s = 7900000.0f;
        else if (s < -7900000.0f) s = -7900000.0f;
        lr[2 * i] = (int32_t)s;
        lr[2 * i + 1] = (int32_t)s;
    }
}

void app_panic(void)
{
    int i;
    acxel_note_off_all(&engine);
    last_note = -1;
    arp_current = -1;
    seq_current = -1;
    seq_playing = 0;
    hold_on = 0;                         /* HOME panic clears HOLD */
    for (i = 0; i < 128; i++) {
        held[i] = 0;
        latched[i] = 0;
    }
}

/* --------------------------------------------------------------- settings --- */
static void settings_defaults(void)
{
    int i;
    unsigned char *b = (unsigned char *)&set;
    for (i = 0; i < (int)sizeof set; i++) b[i] = 0;
    set.magic = SET_MAGIC;
    set.splash_on = 1;
    set.brightness = 3;
    set.fx_mix = 35;
    set.fx_rate = 8;
    set.lfo_rate = 50;
    set.lfo_depth = 40;
    set.arp_tempo = 120;
    set.arp_gate = 70;
    set.seq_tempo = 120;
    set.seq_gate = 80;
}
static int32_t clamp32(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}
static void settings_load(void)
{
    int n, i;
    settings_defaults();
    {
        settings_t raw = set;
        n = plat_store_load(OBJ_SETTINGS, &raw, sizeof raw);
        if (n < 12 || raw.magic != SET_MAGIC)
            return;
        set = raw;
        if (n <= 12) {                   /* 0.1.2 settings: fill new fields */
            settings_t d;
            settings_t keep = set;
            settings_defaults();
            d = set;
            set = keep;
            set.brightness = d.brightness;
            set.fx_mix = d.fx_mix;
            set.fx_rate = d.fx_rate;
            set.lfo_rate = d.lfo_rate;
            set.lfo_depth = d.lfo_depth;
            set.arp_tempo = d.arp_tempo;
            set.arp_gate = d.arp_gate;
            set.seq_tempo = d.seq_tempo;
            set.seq_gate = d.seq_gate;
            set.edited = 0;
        }
        if (n < (int)sizeof set) {       /* 0.1.3 and older: no GENERATE */
            set.gen_seed = 0;
            set.gen_active = 0;
        }
    }
    set.octave = (int8_t)clamp32(set.octave, -2, 2);
    set.preset = (uint8_t)clamp32(set.preset, 0, 2);
    set.color = (int8_t)clamp32(set.color, -10, 10);
    set.time_steps = (int8_t)clamp32(set.time_steps, -4, 4);
    set.splash_on = (uint8_t)clamp32(set.splash_on, 0, 1);
    set.brightness = (uint8_t)clamp32(set.brightness, 0, 3);
    set.midi_ch = (uint8_t)clamp32(set.midi_ch, 0, 16);
    set.tune_cents = (int8_t)clamp32(set.tune_cents, -50, 50);
    set.morph_pair = (uint8_t)clamp32(set.morph_pair, 0, 2);
    set.morph = (uint8_t)clamp32(set.morph, 0, 100);
    set.noise = (uint8_t)clamp32(set.noise, 0, 100);
    set.fx_on = (uint8_t)clamp32(set.fx_on, 0, 1);
    set.fx_mix = (uint8_t)clamp32(set.fx_mix, 0, 100);
    set.fx_rate = (uint8_t)clamp32(set.fx_rate, 1, 50);
    set.lfo_on = (uint8_t)clamp32(set.lfo_on, 0, 1);
    set.lfo_rate = (uint8_t)clamp32(set.lfo_rate, 1, 100);
    set.lfo_depth = (uint8_t)clamp32(set.lfo_depth, 0, 100);
    set.arp_on = (uint8_t)clamp32(set.arp_on, 0, 1);
    set.arp_tempo = (uint8_t)clamp32(set.arp_tempo, 40, 240);
    set.arp_gate = (uint8_t)clamp32(set.arp_gate, 10, 90);
    set.seq_tempo = (uint8_t)clamp32(set.seq_tempo, 40, 240);
    set.seq_gate = (uint8_t)clamp32(set.seq_gate, 10, 95);
    set.edited = (uint8_t)clamp32(set.edited, 0, 1);
    set.gen_seed = (uint16_t)clamp32(set.gen_seed, 0, 9999);
    set.gen_active = (uint8_t)clamp32(set.gen_active, 0, 1);
    if (!set.gen_seed)
        set.gen_active = 0;
    for (i = 0; i < 32; i++) {
        set.level_pct[i] = (uint8_t)clamp32(set.level_pct[i], 0, 100);
        set.ratio_int[i] = (uint8_t)clamp32(set.ratio_int[i], 0, 128);
        set.beat_cents[i] = (int8_t)clamp32(set.beat_cents[i], -50, 50);
    }
    for (i = 0; i < 16; i++)
        set.env_pct[i] = (uint8_t)clamp32(set.env_pct[i], 0, 100);
}

void app_init(void)
{
    settings_load();
    acxel_init(&engine, 44100.0f);
    page = PG_PLAY;
    sel_armed = 0;
    sel_fired = 0;
    edit_mode = 0;
    sel_partial = 0;
    env_bp = 0;
    glo_item = 0;
    rec_arm = 1;
    seq_len = 0;
    seq_playing = 0;
    seq_current = -1;
    arp_current = -1;
    hold_on = 0;
    cc_seed = 0;
    midi_redraw = 0;
    midi_msg = MIDI_MSG_NONE;
    {
        int i;
        for (i = 0; i < 128; i++) {
            held[i] = 0;
            latched[i] = 0;
        }
    }
    load_preset(1);
    apply_params();
    boot_splash_state.enabled = set.splash_on;
    boot_splash_state.skipped = 0;
    boot_splash_state.start_ms = 0;
}

/* --------------------------------------------------------------------- UI --- */
static struct {
    char msg[2][24];
    uint32_t msg_until;
    uint32_t keys, btn;
    uint8_t note[NKEYS];
    uint8_t redraw;
    uint8_t splash_done;
} ui;

static void text_cat(char *d, const char *s)
{
    while (*d) d++;
    while (*s) *d++ = *s++;
    *d = 0;
}
static void int_text(int32_t v, char *b)
{
    char t[12];
    int n = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    do t[n++] = (char)('0' + u % 10u); while ((u /= 10u) && n < 11);
    if (v < 0) *b++ = '-';
    while (n) *b++ = t[--n];
    *b = 0;
}
/* value in tenths as "12.3" */
static void tenth_text(int32_t v, char *b)
{
    int_text(v / 10, b);
    text_cat(b, ".");
    b += 0;
    while (*b) b++;
    *b++ = (char)('0' + (v < 0 ? -v : v) % 10);
    *b = 0;
}

void app_say(const char *a, const char *b)
{
    uint32_t i;
    char t[48];
    for (i = 0; i < 23u && a && a[i]; i++) ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 23u && b && b[i]; i++) ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1300u;
    ui.redraw = 1;
    if (ann_on()) {
        t[0] = 0;
        text_cat(t, ui.msg[0]);
        if (ui.msg[1][0]) { text_cat(t, " "); text_cat(t, ui.msg[1]); }
        ann_say(t, 0, ANN_NOW);
    }
}
static void say_int(const char *a, int32_t v)
{
    char t[12];
    int_text(v, t);
    app_say(a, t);
}

static void apply_brightness(void)
{
    plat_backlight(4u + (uint32_t)set.brightness * 4u);
}

static const char *gen_name(void)        /* "GEN" plus seed, e.g. GEN1234 */
{
    static char buf[8];
    char t[12];
    buf[0] = 0;
    text_cat(buf, "GEN");
    int_text(set.gen_seed, t);
    text_cat(buf, t);
    return buf;
}
static void set_preset(int32_t p)
{
    set.preset = (uint8_t)((p + 3) % 3);
    set.morph_pair = set.preset;
    set.morph = 0;
    set.edited = 0;
    set.gen_active = 0;                  /* PRESET resets GENERATE */
    set.gen_seed = 0;
    set_dirty = 1;
    load_preset(0);
    app_say("PRESET", PRESET_NAME[set.preset]);
}
static void generate_sound(void)         /* hold SEL: random seed */
{
    generate_with_seed(0);
    app_say("GENERATE", gen_name());
    ui.redraw = 1;
}

static void knob34(uint32_t k, int32_t e)
{
    char t[16];
    int32_t v;
    if (page == PG_PLAY || page == PG_ALGO) {
        if (k == EN_K3) {
            set.morph = (uint8_t)clamp32(set.morph + e * 5, 0, 100);
            set_dirty = 1;
            rebuild_eff();
            say_int("MORPH", set.morph);
        } else {
            set.noise = (uint8_t)clamp32(set.noise + e * 5, 0, 100);
            set_dirty = 1;
            apply_params();
            say_int("NOISE", set.noise);
        }
    } else if (page == PG_EDIT || page == PG_SEL) {
        if (k == EN_K3) {
            sel_partial = (uint8_t)clamp32(sel_partial + e, 0, 31);
            say_int("PARTIAL", sel_partial + 1);
        } else if (page == PG_SEL || edit_mode == 0) {
            v = clamp32((int32_t)(user_preset.level[sel_partial] * 100.0f + 0.5f) +
                        e * 5, 0, 100);
            user_preset.level[sel_partial] = (float)v / 100.0f;
            mark_edited();
            say_int("LEVEL", v);
        } else if (edit_mode == 1) {
            v = clamp32((int32_t)(user_preset.ratio[sel_partial] + 0.5f) + e,
                        1, 128);
            user_preset.ratio[sel_partial] = (float)v;
            mark_edited();
            say_int("INTEGER", v);
        } else {
            v = clamp32((int32_t)user_preset.beat[sel_partial] + e * 5,
                        -50, 50);
            user_preset.beat[sel_partial] = (float)v;
            mark_edited();
            say_int("BEATING", v);
        }
    } else if (page == PG_ENV) {
        if (k == EN_K3) {
            env_bp = (uint8_t)clamp32(env_bp + e, 0, 15);
            say_int("POINT", env_bp + 1);
        } else {
            v = clamp32((int32_t)(user_preset.env[env_bp] * 100.0f + 0.5f) +
                        e * 5, 0, 100);
            user_preset.env[env_bp] = (float)v / 100.0f;
            mark_edited();
            say_int("ENV LEVEL", v);
        }
    } else if (page == PG_LFO) {
        if (k == EN_K3) {
            set.lfo_rate = (uint8_t)clamp32(set.lfo_rate + e * 5, 1, 100);
            tenth_text(set.lfo_rate, t);
            app_say("LFO RATE", t);
        } else {
            set.lfo_depth = (uint8_t)clamp32(set.lfo_depth + e * 5, 0, 100);
            say_int("LFO DEPTH", set.lfo_depth);
        }
        set_dirty = 1;
        apply_params();
    } else if (page == PG_FX) {
        if (k == EN_K3) {
            set.fx_mix = (uint8_t)clamp32(set.fx_mix + e * 5, 0, 100);
            say_int("FX MIX", set.fx_mix);
        } else {
            set.fx_rate = (uint8_t)clamp32(set.fx_rate + e * 2, 1, 50);
            tenth_text(set.fx_rate, t);
            app_say("FX RATE", t);
        }
        set_dirty = 1;
        apply_params();
    } else if (page == PG_ARP) {
        if (k == EN_K3) {
            set.arp_tempo = (uint8_t)clamp32(set.arp_tempo + e * 5, 40, 240);
            say_int("ARP TEMPO", set.arp_tempo);
        } else {
            set.arp_gate = (uint8_t)clamp32(set.arp_gate + e * 5, 10, 90);
            say_int("ARP GATE", set.arp_gate);
        }
        set_dirty = 1;
    } else if (page == PG_SEQ) {
        if (k == EN_K3) {
            set.seq_tempo = (uint8_t)clamp32(set.seq_tempo + e * 5, 40, 240);
            say_int("SEQ TEMPO", set.seq_tempo);
        } else {
            set.seq_gate = (uint8_t)clamp32(set.seq_gate + e * 5, 10, 95);
            say_int("SEQ GATE", set.seq_gate);
        }
        set_dirty = 1;
    } else if (page == PG_GLO) {
        if (k == EN_K3) {
            glo_item = (uint8_t)((glo_item + (e > 0 ? 1 : 3)) % 4);
            app_say("SETTING", glo_item == 0 ? "SPLASH" :
                    glo_item == 1 ? "BRIGHTNESS" :
                    glo_item == 2 ? "MIDI CH" : "TUNE");
        } else {
            if (glo_item == 0) {
                set.splash_on = (uint8_t)clamp32(set.splash_on + e, 0, 1);
                boot_splash_state.enabled = set.splash_on;
                app_say("SPLASH", set.splash_on ? "ON" : "OFF");
            } else if (glo_item == 1) {
                set.brightness = (uint8_t)clamp32(set.brightness + e, 0, 3);
                apply_brightness();
                say_int("BRIGHTNESS", (set.brightness + 1) * 25);
            } else if (glo_item == 2) {
                set.midi_ch = (uint8_t)clamp32(set.midi_ch + e, 0, 16);
                if (set.midi_ch) say_int("MIDI CH", set.midi_ch);
                else app_say("MIDI CH", "OMNI");
            } else {
                set.tune_cents = (int8_t)clamp32(set.tune_cents + e * 5,
                                                 -50, 50);
                say_int("TUNE CENTS", set.tune_cents);
            }
            set_dirty = 1;
        }
    }
    ui.redraw = 1;
}

static void toggle_seq(void)
{
    page = PG_SEQ;
    if (!seq_len) {
        seq_playing = 0;
        app_say("SEQ", "EMPTY");
    } else {
        seq_playing = (uint8_t)!seq_playing;
        seq_count = 0;
        seq_step = 0;
        if (!seq_playing && seq_current >= 0) {
            sound_off(seq_current);
            seq_current = -1;
        }
        app_say("SEQ", seq_playing ? "PLAY" : "STOP");
    }
    ui.redraw = 1;
}

static void button(uint32_t k)
{
    char t[4];
    if (k == B_OCTDN || k == B_OCTUP) {
        int32_t o = clamp(set.octave + (k == B_OCTUP ? 1 : -1), -2, 2);
        if (o != set.octave) {
            set.octave = (int8_t)o;
            set_dirty = 1;
            t[0] = o < 0 ? '-' : '+';
            t[1] = (char)('0' + (o < 0 ? -o : o));
            t[2] = 0;
            app_say("OCTAVE", t);
        }
    } else if (k == B_EDIT) {
        if (page != PG_EDIT) {
            page = PG_EDIT;
            edit_mode = 0;
        } else if (edit_mode < 2)
            edit_mode++;
        else
            page = PG_PLAY;
        app_say("EDIT", page != PG_EDIT ? "DONE" :
                edit_mode == 0 ? "AMPLITUDE" :
                edit_mode == 1 ? "INTEGER" : "BEATING");
    } else if (k == B_SEL) {
        page = page == PG_SEL ? PG_PLAY : PG_SEL;
        say_int("PARTIAL", sel_partial + 1);
    } else if (k == B_ENV) {
        page = page == PG_ENV ? PG_PLAY : PG_ENV;
        app_say("ENVELOPE", page == PG_ENV ? "EDIT" : "DONE");
    } else if (k == B_LFO) {
        set.lfo_on = (uint8_t)!set.lfo_on;
        page = PG_LFO;
        set_dirty = 1;
        apply_params();
        app_say("LFO", set.lfo_on ? "ON" : "OFF");
    } else if (k == B_FX) {
        set.fx_on = (uint8_t)!set.fx_on;
        page = PG_FX;
        set_dirty = 1;
        apply_params();
        app_say("CHORUS", set.fx_on ? "ON" : "OFF");
    } else if (k == B_ARP) {
        set.arp_on = (uint8_t)!set.arp_on;
        page = PG_ARP;
        arp_count = 0;
        arp_step = 0;
        if (!set.arp_on && arp_current >= 0) {
            sound_off(arp_current);
            arp_current = -1;
        }
        set_dirty = 1;
        app_say("ARP", set.arp_on ? "ON" : "OFF");
    } else if (k == B_SEQ || k == B_PLAY) {
        toggle_seq();
    } else if (k == B_REC) {
        rec_arm = (uint8_t)!rec_arm;
        page = PG_SEQ;
        app_say("SEQ RECORD", rec_arm ? "ON" : "OFF");
    } else if (k == B_GLO) {
        if (page != PG_GLO) {
            page = PG_GLO;
            glo_item = 0;
            app_say("SETTINGS", "SPLASH");
        } else if (glo_item < 3) {
            glo_item++;
            app_say("SETTING", glo_item == 1 ? "BRIGHTNESS" :
                    glo_item == 2 ? "MIDI CH" : "TUNE");
        } else {
            page = PG_PLAY;
            app_say("SETTINGS", "DONE");
        }
    } else if (k == B_HOME) {
        app_panic();
        page = PG_PLAY;
        app_say("PANIC", "SILENCE");
    } else if (k == B_SAVE) {
        if (plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0) {
            set_dirty = 0;
            app_say("SAVED", "");
        } else
            app_say("SAVE", "FAILED");
    }
    ui.redraw = 1;
}

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k;
    int32_t e;
    touch_poll();
    keys = touch_keys();
    if (!ui.splash_done && (keys || btn != ui.btn))
        boot_splash_state.skipped = 1;
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        if ((keys & bit) && !(ui.keys & bit)) {
            int32_t note = 53 + (int32_t)k + 12 * set.octave;
            uint32_t v = touch_vel(k);
            ui.note[k] = (uint8_t)note;
            note_on(note, v);
            plat_midi_send(0x09u | 0x90u << 8 | (uint32_t)note << 16 | v << 24, TO_USB);
        } else if (!(keys & bit) && (ui.keys & bit)) {
            note_off(ui.note[k]);
            plat_midi_send(0x08u | 0x80u << 8 | (uint32_t)ui.note[k] << 16, TO_USB);
        }
    }
    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        if (!(btn & bit) || (ui.btn & bit))
            continue;
        boot_splash_state.skipped = 1;
        if (k == B_SEL && page == PG_PLAY) {
            /* Short tap stays SEL as before. Keep holding about a
               second and it becomes GENERATE instead. */
            sel_armed = 1;
            sel_fired = 0;
            sel_down_ms = plat_ms();
            button(k);
            app_say("HOLD SEL", "GENERATE");
        } else
            button(k);
    }
    if (sel_armed && !(btn & (1u << B_SEL))) {
        if (!sel_fired && page == PG_SEL)
            say_int("PARTIAL", sel_partial + 1);   /* it was a short tap */
        sel_armed = 0;
    } else if (sel_armed && !sel_fired && page == PG_SEL &&
               plat_ms() - sel_down_ms >= 800u) {
        sel_fired = 1;                   /* once per hold, release to redo */
        generate_sound();
    }
    for (k = 0; k < NE; k++) {
        if ((e = plat_enc((int)k)) == 0)
            continue;
        boot_splash_state.skipped = 1;
        ui.redraw = 1;
        if (k == EN_PRESET) {
            set_preset(set.preset + (e > 0 ? 1 : -1));
        } else if (k == EN_ALGO) {
            int32_t pair = (set.morph_pair + (e > 0 ? 1 : 2)) % 3;
            page = PG_ALGO;
            if (pair != set.preset) {
                set.preset = (uint8_t)pair;
                set.edited = 0;
                set.gen_active = 0;
                set.gen_seed = 0;
                load_preset(0);
            }
            set.morph_pair = (uint8_t)pair;
            set_dirty = 1;
            rebuild_eff();
            app_say("MORPH PAIR", PAIR_NAME[set.morph_pair]);
        } else if (k == EN_SELECT) {
            if (page == PG_GLO)
                knob34(EN_K3, e);
            else if (page == PG_ENV) {
                env_bp = (uint8_t)clamp32(env_bp + e, 0, 15);
                say_int("POINT", env_bp + 1);
            } else {
                sel_partial = (uint8_t)clamp32(sel_partial + e, 0, 31);
                say_int("PARTIAL", sel_partial + 1);
            }
        } else if (k == EN_K1) {
            set.color = (int8_t)clamp(set.color + e, -10, 10);
            set_dirty = 1;
            apply_params();
            say_int("COLOR", set.color);
        } else if (k == EN_K2) {
            set.time_steps = (int8_t)clamp(set.time_steps + e, -4, 4);
            set_dirty = 1;
            apply_params();
            say_int("TIME", set.time_steps);
        } else if (k == EN_K3 || k == EN_K4) {
            knob34(k, e);
        }
    }
    if (keys != ui.keys || btn != ui.btn)
        ui.redraw = 1;
    ui.keys = keys;
    ui.btn = btn;
    plat_glow(1);
    plat_leds(btn | (set_dirty ? 1u << B_SAVE : 0u) |
              (set.fx_on ? 1u << B_FX : 0u) |
              (set.lfo_on ? 1u << B_LFO : 0u) |
              (set.arp_on ? 1u << B_ARP : 0u) |
              (seq_playing ? 1u << B_SEQ : 0u) |
              (rec_arm ? 1u << B_REC : 0u), keys);
}

void app_input_only(void) { input(); }

/* Animated boot splash on the device screen: drawn in 60-row strips into
 * the platform canvas, byte-swapped for the panel, one strip per blit. */
static void draw_splash(uint32_t now)
{
    int y0;
    for (y0 = 0; y0 < 240; y0 += 60) {
        uint32_t i;
        cv_begin(240, 60, C_BLACK);
        boot_splash_draw_rows(&boot_splash_state, now, eff_preset.level,
                              cv_px, y0, 60);
        for (i = 0; i < 240u * 60u; i++)
            cv_px[i] = swap16(cv_px[i]);
        cv_blit(0, (uint32_t)y0);
    }
}

static const char *page_title(void)
{
    switch (page) {
    case PG_EDIT: return edit_mode == 0 ? "EDIT AMPLITUDE" :
                         edit_mode == 1 ? "EDIT INTEGER" : "EDIT BEATING";
    case PG_SEL: return "SELECT PARTIAL";
    case PG_ENV: return "ENVELOPE";
    case PG_LFO: return "LFO";
    case PG_FX: return "FX CHORUS";
    case PG_ARP: return "ARPEGGIO";
    case PG_SEQ: return "SEQUENCE";
    case PG_GLO: return "SETTINGS";
    case PG_ALGO: return "ALGORITHM";
    default: return "TECHNOS ACXEL-1";
    }
}
static void row(int32_t y, const char *label, const char *value, int sel)
{
    if (sel)
        cv_rect(4, y - 2, 232, 19, RGB(90, 18, 14));
    cv_text(10, y, &FONT_XS, label, sel ? C_WHITE : C_GRAY);
    cv_text(230 - text_w(&FONT_XS, value), y, &FONT_XS, value, C_HI);
}
static void value_bar(int32_t y, int32_t pct)
{
    cv_rect(10, y, 220, 6, C_DIM);
    cv_rect(10, y, clamp32(pct, 0, 100) * 220 / 100, 6, RGB(255, 40, 30));
}
static void draw_spectrum(void)
{
    uint32_t i;
    for (i = 0; i < 32u; i++) {
        int32_t h = (int32_t)(eff_preset.level[i] * 112.0f);
        if (h < 2) h = 2;
        cv_rect(8 + (int32_t)i * 7, 124 - h, 5, h,
                i == sel_partial && page != PG_PLAY && page != PG_ALGO ?
                C_WHITE : RGB(255, 40, 30));
        cv_rect(8 + (int32_t)i * 7, 124, 5, 2, C_DIM);
        if (i == sel_partial && page != PG_PLAY && page != PG_ALGO)
            cv_rect(8 + (int32_t)i * 7, 128, 5, 4, C_WHITE);
    }
    cv_text(8, 134, &FONT_XS, "1", C_GRAY);
    cv_text(206, 134, &FONT_XS, "32", C_GRAY);
}
static void draw_body(void)
{
    char t[24], u[24];
    int32_t i;
    cv_begin(240, 144, C_BLACK);
    if (page == PG_PLAY || page == PG_EDIT || page == PG_SEL ||
        page == PG_ALGO) {
        if (page == PG_ALGO) {
            cv_text(10, 2, &FONT_XS, PAIR_NAME[set.morph_pair], C_HI);
            int_text(set.morph, t);
            text_cat(t, "% MORPH");
            cv_text(150, 2, &FONT_XS, t, C_WHITE);
        } else if (page == PG_EDIT || page == PG_SEL) {
            t[0] = 0;
            text_cat(t, "PARTIAL ");
            int_text(sel_partial + 1, u);
            text_cat(t, u);
            cv_text(10, 2, &FONT_XS, t, C_WHITE);
            if (page == PG_SEL || edit_mode == 0)
                int_text((int32_t)(user_preset.level[sel_partial] * 100.0f + 0.5f), t);
            else if (edit_mode == 1)
                int_text((int32_t)(user_preset.ratio[sel_partial] + 0.5f), t);
            else
                int_text((int32_t)user_preset.beat[sel_partial], t);
            text_cat(t, page == PG_SEL || edit_mode == 0 ? "% LEVEL" :
                     edit_mode == 1 ? " INTEGER" : " CENTS");
            cv_text(120, 2, &FONT_XS, t, C_HI);
        } else if (page == PG_PLAY)
            cv_text(10, 2, &FONT_XS, "HOLD SEL: GENERATE", C_GRAY);
        draw_spectrum();
    } else if (page == PG_ENV) {
        int32_t px = 0, py = 0;
        for (i = 0; i < 16; i++) {
            int32_t x = 12 + i * 14;
            int32_t y = 118 - (int32_t)(user_preset.env[i] * 100.0f);
            if (i) cv_line(px, py, x, y, RGB(255, 40, 30));
            cv_rect(x - 2, y - 2, 5, 5, i == env_bp ? C_WHITE : C_HI);
            px = x; py = y;
        }
        cv_rect(10, 118, 220, 2, C_DIM);
        t[0] = 0;
        text_cat(t, "POINT ");
        int_text(env_bp + 1, u);
        text_cat(t, u);
        text_cat(t, " OF 16");
        cv_text(10, 126, &FONT_XS, t, C_WHITE);
        int_text((int32_t)(user_preset.env[env_bp] * 100.0f + 0.5f), t);
        text_cat(t, "%");
        cv_text(190, 126, &FONT_XS, t, C_HI);
    } else if (page == PG_LFO) {
        row(8, "LFO", set.lfo_on ? "ON" : "OFF", 0);
        tenth_text(set.lfo_rate, t);
        text_cat(t, " HZ");
        row(34, "K3 RATE", t, 0);
        value_bar(56, set.lfo_rate);
        int_text(set.lfo_depth, t);
        text_cat(t, "%");
        row(74, "K4 DEPTH", t, 0);
        value_bar(96, set.lfo_depth);
        cv_text(10, 116, &FONT_XS, "VIBRATO AND TREMOLO", C_GRAY);
    } else if (page == PG_FX) {
        row(8, "CHORUS", set.fx_on ? "ON" : "OFF", 0);
        int_text(set.fx_mix, t);
        text_cat(t, "%");
        row(34, "K3 MIX", t, 0);
        value_bar(56, set.fx_mix);
        tenth_text(set.fx_rate, t);
        text_cat(t, " HZ");
        row(74, "K4 RATE", t, 0);
        value_bar(96, set.fx_rate * 2);
    } else if (page == PG_ARP) {
        int32_t held_count = 0;
        for (i = 0; i < 128; i++) if (held[i]) held_count++;
        row(8, "ARP UP", set.arp_on ? "ON" : "OFF", 0);
        int_text(set.arp_tempo, t);
        text_cat(t, " BPM");
        row(34, "K3 TEMPO", t, 0);
        int_text(set.arp_gate, t);
        text_cat(t, "%");
        row(60, "K4 GATE", t, 0);
        int_text(held_count, t);
        row(86, "HELD NOTES", t, 0);
        cv_text(10, 116, &FONT_XS, "HOLD KEYS, THEY CLIMB", C_GRAY);
    } else if (page == PG_SEQ) {
        row(8, "SEQUENCE", seq_playing ? "PLAYING" : "STOPPED", 0);
        int_text(seq_len, t);
        text_cat(t, " OF 16");
        row(34, "NOTES KEPT", t, 0);
        int_text(set.seq_tempo, t);
        text_cat(t, " BPM");
        row(60, "K3 TEMPO", t, 0);
        int_text(set.seq_gate, t);
        text_cat(t, "%");
        row(86, "K4 GATE", t, 0);
        row(112, "REC REMEMBERS", rec_arm ? "ON" : "OFF", 0);
    } else if (page == PG_GLO) {
        row(8, "SPLASH", set.splash_on ? "ON" : "OFF", glo_item == 0);
        int_text((set.brightness + 1) * 25, t);
        text_cat(t, "%");
        row(34, "BRIGHTNESS", t, glo_item == 1);
        if (set.midi_ch) int_text(set.midi_ch, t);
        else { t[0] = 0; text_cat(t, "OMNI"); }
        row(60, "MIDI CHANNEL", t, glo_item == 2);
        int_text(set.tune_cents, t);
        text_cat(t, " CENTS");
        row(86, "MASTER TUNE", t, glo_item == 3);
        cv_text(10, 116, &FONT_XS, "K3 PICK, K4 CHANGE, SAVE", C_GRAY);
    }
    cv_blit(0, 36);
}
static void knob_labels(const char **k3, const char **k4)
{
    switch (page) {
    case PG_EDIT: *k3 = "K3 PARTIAL"; *k4 = edit_mode == 0 ? "K4 LEVEL" :
                        edit_mode == 1 ? "K4 INTEGER" : "K4 BEATING"; break;
    case PG_SEL: *k3 = "K3 PARTIAL"; *k4 = "K4 LEVEL"; break;
    case PG_ENV: *k3 = "K3 POINT"; *k4 = "K4 LEVEL"; break;
    case PG_LFO: *k3 = "K3 RATE"; *k4 = "K4 DEPTH"; break;
    case PG_FX: *k3 = "K3 MIX"; *k4 = "K4 RATE"; break;
    case PG_ARP: *k3 = "K3 TEMPO"; *k4 = "K4 GATE"; break;
    case PG_SEQ: *k3 = "K3 TEMPO"; *k4 = "K4 GATE"; break;
    case PG_GLO: *k3 = "K3 PICK"; *k4 = "K4 CHANGE"; break;
    default: *k3 = "K3 MORPH"; *k4 = "K4 NOISE"; break;
    }
}
static void draw(void)
{
    char t[24];
    uint32_t now = plat_ms();
    const char *k3, *k4;
    cv_begin(240, 32, C_BLACK);
    if (now < ui.msg_until) {
        int32_t x = cv_text(10, 6, &FONT_B, ui.msg[0], C_WHITE);
        cv_text(x + 8, 6, &FONT_B, ui.msg[1], C_HI);
    } else {
        const char *pname = set.gen_active ? gen_name() :
                            PRESET_NAME[set.preset];
        cv_text(10, 6, &FONT_B, page_title(), C_WHITE);
        cv_text(240 - 10 - text_w(&FONT_B, pname), 6,
                &FONT_B, pname, C_HI);
    }
    cv_blit(0, 0);
    draw_body();
    cv_begin(240, 60, C_BLACK);
    cv_text(8, 2, &FONT_XS, "K1 COLOR", C_GRAY);
    int_text(set.color, t);
    cv_text(66, 2, &FONT_XS, t, C_HI);
    cv_text(104, 2, &FONT_XS, "K2 TIME", C_GRAY);
    int_text(set.time_steps, t);
    cv_text(158, 2, &FONT_XS, t, C_HI);
    knob_labels(&k3, &k4);
    cv_text(8, 20, &FONT_XS, k3, C_GRAY);
    cv_text(124, 20, &FONT_XS, k4, C_GRAY);
    cv_text(8, 38, &FONT_XS,
            set_dirty ? "SAVE WAITING" : "SAVED", C_HI);
    if (hold_on)
        cv_text(104, 38, &FONT_XS, "HOLD", C_WHITE);
    if (last_note >= 0) {
        t[0] = 0;
        text_cat(t, "NOTE ");
        {
            char u[12];
            int_text(last_note, u);
            text_cat(t, u);
        }
        cv_text(150, 38, &FONT_XS, t, C_WHITE);
    }
    cv_blit(0, 180);
}

void app_ui_init(void)
{
    touch_on(1);
    lcd_fill(0, 0, 240, 240, C_BLACK);
    apply_brightness();
    boot_splash_state.start_ms = plat_ms();
    boot_splash_state.enabled = set.splash_on;
    boot_splash_state.skipped = 0;
    ui.splash_done = 0;
    ui.redraw = 1;
}

void app_frame(void)
{
    uint32_t now = plat_ms();
    input();
    ann_tick(now);
    if (!ui.splash_done) {
        if (boot_splash_active(&boot_splash_state, now)) {
            draw_splash(now);                /* animated, every frame */
            return;
        }
        ui.splash_done = 1;
        lcd_fill(0, 0, 240, 240, C_BLACK);   /* no splash dots left in the gaps */
        ui.redraw = 1;
    }
    if (ui.msg_until && now >= ui.msg_until) {
        ui.msg_until = 0;
        ui.redraw = 1;
    }
    if (midi_msg != MIDI_MSG_NONE) {     /* raised by midi_in in render */
        uint8_t msg = midi_msg;
        midi_msg = MIDI_MSG_NONE;
        if (msg == MIDI_MSG_GENERATE)
            app_say("GENERATE", gen_name());
        else if (msg == MIDI_MSG_MUTATE)
            app_say("MUTATE", set.gen_active ? gen_name() :
                    PRESET_NAME[set.preset]);
        else
            app_say("HOLD", msg == MIDI_MSG_HOLD_ON ? "ON" : "OFF");
    }
    if (midi_redraw) {
        midi_redraw = 0;
        ui.redraw = 1;                   /* spectrum and name follow CCs */
    }
    if (ui.redraw) {
        ui.redraw = 0;
        draw();
    }
}

int app_file_busy(void) { return 0; }
void app_file_changed(uint32_t obj)
{
    if (obj != OBJ_SETTINGS)
        return;
    settings_load();
    load_preset(1);
    apply_params();
    apply_brightness();
    set_dirty = 0;
    ui.redraw = 1;
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    int32_t held_count = 0, latched_count = 0, i;
    for (i = 0; i < 128; i++) {
        if (held[i]) held_count++;
        if (latched[i] && !held[i]) latched_count++;
    }
    if (!strcmp(what, "octave")) *got = set.octave;
    else if (!strcmp(what, "preset")) *got = set.preset;
    else if (!strcmp(what, "gen")) *got = set.gen_active;
    else if (!strcmp(what, "gen_seed")) *got = set.gen_seed;
    else if (!strcmp(what, "spec_sum")) {
        int32_t s = 0;
        for (i = 0; i < ACXEL_PARTIALS; i++)
            s += (int32_t)(user_preset.level[i] * 100.0f + 0.5f);
        *got = s;
    } else if (!strcmp(what, "env_sum")) {
        int32_t s = 0;
        for (i = 0; i < ACXEL_BREAKPOINTS; i++)
            s += (int32_t)(user_preset.env[i] * 100.0f + 0.5f);
        *got = s;
    }
    else if (!strcmp(what, "color")) *got = set.color;
    else if (!strcmp(what, "time")) *got = set.time_steps;
    else if (!strcmp(what, "splash")) *got = set.splash_on;
    else if (!strcmp(what, "splash_done")) *got = ui.splash_done;
    else if (!strcmp(what, "note")) *got = last_note;
    else if (!strcmp(what, "dirty")) *got = set_dirty;
    else if (!strcmp(what, "page")) *got = page;
    else if (!strcmp(what, "edit_mode")) *got = edit_mode;
    else if (!strcmp(what, "partial")) *got = sel_partial + 1;
    else if (!strcmp(what, "amp_level"))
        *got = (int32_t)(user_preset.level[sel_partial] * 100.0f + 0.5f);
    else if (!strcmp(what, "ratio_int"))
        *got = (int32_t)(user_preset.ratio[sel_partial] + 0.5f);
    else if (!strcmp(what, "beat")) *got = (int32_t)user_preset.beat[sel_partial];
    else if (!strcmp(what, "env_bp")) *got = env_bp + 1;
    else if (!strcmp(what, "env_level"))
        *got = (int32_t)(user_preset.env[env_bp] * 100.0f + 0.5f);
    else if (!strcmp(what, "morph")) *got = set.morph;
    else if (!strcmp(what, "morph_pair")) *got = set.morph_pair;
    else if (!strcmp(what, "noise")) *got = set.noise;
    else if (!strcmp(what, "fx")) *got = set.fx_on;
    else if (!strcmp(what, "fx_mix")) *got = set.fx_mix;
    else if (!strcmp(what, "fx_rate")) *got = set.fx_rate;
    else if (!strcmp(what, "lfo")) *got = set.lfo_on;
    else if (!strcmp(what, "lfo_rate")) *got = set.lfo_rate;
    else if (!strcmp(what, "lfo_depth")) *got = set.lfo_depth;
    else if (!strcmp(what, "arp")) *got = set.arp_on;
    else if (!strcmp(what, "arp_tempo")) *got = set.arp_tempo;
    else if (!strcmp(what, "arp_gate")) *got = set.arp_gate;
    else if (!strcmp(what, "held")) *got = held_count;
    else if (!strcmp(what, "hold")) *got = hold_on;
    else if (!strcmp(what, "latched")) *got = latched_count;
    else if (!strcmp(what, "edited")) *got = set.edited;
    else if (!strcmp(what, "cc_seed")) *got = cc_seed;
    else if (!strcmp(what, "seq")) *got = seq_playing;
    else if (!strcmp(what, "seq_len")) *got = seq_len;
    else if (!strcmp(what, "seq_tempo")) *got = set.seq_tempo;
    else if (!strcmp(what, "rec")) *got = rec_arm;
    else if (!strcmp(what, "glo_item")) *got = glo_item;
    else if (!strcmp(what, "brightness")) *got = set.brightness;
    else if (!strcmp(what, "midi_ch")) *got = set.midi_ch;
    else if (!strcmp(what, "tune")) *got = set.tune_cents;
    else return 0;
    return 1;
}
#endif
