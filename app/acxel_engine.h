/* Technos Acxel-1 additive engine.
   Clean-room standalone core, written to port into fm1-base app structure.
   Inspired by the Technos Acxel resynthesizer (1987), not affiliated.
   License: MPL-2.0 to match fm1-base. */
#ifndef ACXEL_ENGINE_H
#define ACXEL_ENGINE_H

#include <stdint.h>

#define ACXEL_PARTIALS 32
#define ACXEL_BREAKPOINTS 16
#define ACXEL_MAX_VOICES 4
#define ACXEL_DELAY 2048        /* chorus line, about 46 ms at 44.1 kHz */

typedef struct {
    const char *name;
    float ratio[ACXEL_PARTIALS];   /* harmonic ratio, inharmonic allowed */
    float level[ACXEL_PARTIALS];   /* 0..1 partial level */
    float beat[ACXEL_PARTIALS];    /* per-partial detune, cents */
    float env[ACXEL_BREAKPOINTS];  /* amplitude envelope, normalized time */
    float duration;                /* seconds at TIME = 1 */
    float decay_power;             /* higher partials decay faster */
    float gain;                    /* per-preset output trim */
} AcxelPreset;

typedef struct {
    int active;
    int releasing;
    int held;              /* HOLD sustain: envelope parked, no expiry */
    float env_sustain;     /* parked level, ramped to smoothly */
    float freq;
    float velocity;
    uint32_t phase[ACXEL_PARTIALS];  /* wraps by itself, no branch */
    uint32_t inc[ACXEL_PARTIALS];    /* sounding increment (vibrato applied) */
    uint32_t inc_base[ACXEL_PARTIALS];
    float band[ACXEL_PARTIALS];      /* Nyquist fade factor, note on */
    float amp_now[ACXEL_PARTIALS];
    float amp_step[ACXEL_PARTIALS];  /* per-sample ramp to amp_target */
    float amp_target[ACXEL_PARTIALS];
    uint8_t plist[ACXEL_PARTIALS];   /* partials loud enough to render */
    int pcount;
    float env_pos;
    float env_rate;
    float env_now;
    float env_step;
    float fade;
    float fade_step;
    const AcxelPreset *preset;
} AcxelVoice;

typedef struct {
    float sample_rate;
    float color;        /* -1 dark .. +1 bright spectral tilt (target) */
    float color_now;
    float time_stretch; /* 0.25 .. 4, pitch held (target) */
    float time_now;
    float tilt[ACXEL_PARTIALS];      /* COLOR tilt cache, all voices share */
    float tilt_color;                /* color_now the cache was built for */
    float log_partial[ACXEL_PARTIALS];
    float gain_now;                  /* active-voice gain scaling, smoothed */
    float gain_step;
    float noise_level;               /* 0..1 residual noise */
    uint32_t noise_state;
    float noise_lp;
    float activity_now;              /* loudest voice envelope, for noise */
    float activity_step;
    int lfo_on;
    float lfo_rate;                  /* Hz */
    float lfo_depth;                 /* 0..1 vibrato plus tremolo */
    float lfo_phase;                 /* cycles */
    int fx_on;
    float fx_mix;                    /* 0..1 chorus mix (target) */
    float fx_mix_now;
    float fx_rate;                   /* Hz */
    float fx_phase;                  /* cycles */
    float delay[ACXEL_DELAY];
    int delay_pos;
    AcxelVoice voices[ACXEL_MAX_VOICES];
} AcxelEngine;

extern const AcxelPreset acxel_preset_bell;
extern const AcxelPreset acxel_preset_voice_ah;
extern const AcxelPreset acxel_preset_pond_drop;

void acxel_init(AcxelEngine *e, float sample_rate);
void acxel_note_on(AcxelEngine *e, const AcxelPreset *preset, float freq, float velocity);
void acxel_note_off_all(AcxelEngine *e);
/* Release voices at freq: fade out fast, no click. */
void acxel_note_off(AcxelEngine *e, float freq);
/* HOLD sustain (0.1.6): park voices at freq where they are. Envelope
   position and partial decay freeze, level ramps gently to a sustain
   band, voice never expires while held. Release via acxel_note_off. */
void acxel_voice_hold(AcxelEngine *e, float freq, int on);
/* Recompute phase increments and band factors of sounding voices after
   ratio or beating edits. Phase itself is kept, so no click. */
void acxel_refresh(AcxelEngine *e);
/* Render mono float samples, returns peak level. */
float acxel_render(AcxelEngine *e, float *out, int frames);

#endif
