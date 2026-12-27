/* Technos Acxel-1 additive engine, session one.
   Clean-room standalone core, written to port into fm1-base app structure.
   Inspired by the Technos Acxel resynthesizer (1987), not affiliated.
   License: MPL-2.0 to match fm1-base. */
#ifndef ACXEL_ENGINE_H
#define ACXEL_ENGINE_H

#include <stdint.h>

#define ACXEL_PARTIALS 32
#define ACXEL_BREAKPOINTS 16
#define ACXEL_MAX_VOICES 4

typedef struct {
    const char *name;
    float ratio[ACXEL_PARTIALS];   /* harmonic ratio, inharmonic allowed */
    float level[ACXEL_PARTIALS];   /* 0..1 partial level */
    float env[ACXEL_BREAKPOINTS];  /* amplitude envelope, normalized time */
    float duration;                /* seconds at TIME = 1 */
    float decay_power;             /* higher partials decay faster */
    float gain;                    /* per-preset output trim */
} AcxelPreset;

typedef struct {
    int active;
    float freq;
    float velocity;
    float phase[ACXEL_PARTIALS];
    float env_pos;      /* 0..1 normalized envelope position */
    float env_rate;     /* normalized units per sample */
    const AcxelPreset *preset;
} AcxelVoice;

typedef struct {
    float sample_rate;
    float color;        /* -1 dark .. +1 bright spectral tilt */
    float time_stretch; /* 0.25 .. 4, pitch held */
    AcxelVoice voices[ACXEL_MAX_VOICES];
} AcxelEngine;

extern const AcxelPreset acxel_preset_bell;
extern const AcxelPreset acxel_preset_voice_ah;
extern const AcxelPreset acxel_preset_pond_drop;

void acxel_init(AcxelEngine *e, float sample_rate);
void acxel_note_on(AcxelEngine *e, const AcxelPreset *preset, float freq, float velocity);
void acxel_note_off_all(AcxelEngine *e);
/* Release voices at freq: envelope runs 8x faster, no click. */
void acxel_note_off(AcxelEngine *e, float freq);
/* Render mono float samples, returns peak level. Skips near-zero partials
   and partials above 0.45 * sample_rate. */
float acxel_render(AcxelEngine *e, float *out, int frames);

#endif
