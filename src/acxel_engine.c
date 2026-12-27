/* Technos Acxel-1 additive engine, session one. See header. */
#include "acxel_engine.h"
#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* Hand-drawn partial sketches, same spirit as the web prototype.
   Not FFT analyses of recordings. */
const AcxelPreset acxel_preset_bell = {
    .name = "Bell",
    .ratio = {0.5f,1.0f,1.19f,1.5f,2.0f,2.74f,3.36f,4.07f,4.16f,5.43f,
              6.79f,8.21f,9.5f,11.0f,12.8f,14.9f,17.1f,19.6f,22.4f,25.5f,
              28.9f,32.6f,36.7f,41.2f,46.1f,51.5f,57.4f,63.9f,71.0f,78.8f,
              87.3f,96.6f},
    .level = {0.55f,1.0f,0.65f,0.45f,0.8f,0.5f,0.35f,0.55f,0.3f,0.4f,
              0.28f,0.22f,0.16f,0.12f,0.09f,0.07f,0.05f,0.04f,0.03f,0.024f,
              0.018f,0.014f,0.011f,0.008f,0.006f,0.005f,0.004f,0.003f,
              0.002f,0.0015f,0.001f,0.0008f},
    .env = {0.0f,1.0f,0.82f,0.66f,0.54f,0.44f,0.36f,0.29f,
            0.23f,0.18f,0.14f,0.10f,0.07f,0.045f,0.02f,0.0f},
    .duration = 4.0f,
    .decay_power = 0.55f,
    .gain = 1.0f,
};

const AcxelPreset acxel_preset_voice_ah = {
    .name = "Voice Ah",
    .ratio = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,
              17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32},
    /* Formant bumps near partials 3-4, 8-9, 14 for an "ah" vowel. */
    .level = {1.0f,0.55f,0.85f,0.8f,0.4f,0.28f,0.35f,0.6f,0.55f,0.32f,
              0.2f,0.16f,0.22f,0.3f,0.18f,0.1f,0.07f,0.05f,0.04f,0.03f,
              0.024f,0.019f,0.015f,0.012f,0.01f,0.008f,0.006f,0.005f,
              0.004f,0.003f,0.0025f,0.002f},
    .env = {0.0f,0.55f,0.9f,1.0f,1.0f,0.98f,0.96f,0.94f,
            0.92f,0.9f,0.86f,0.8f,0.68f,0.5f,0.25f,0.0f},
    .duration = 2.5f,
    .decay_power = 0.12f,
    .gain = 0.5f,
};

const AcxelPreset acxel_preset_pond_drop = {
    .name = "Pond drop",
    .ratio = {1.0f,2.0f,2.99f,4.16f,5.43f,6.79f,8.21f,9.85f,11.6f,13.4f,
              15.4f,17.6f,20.0f,22.7f,25.6f,28.8f,32.3f,36.1f,40.2f,44.7f,
              49.6f,54.9f,60.7f,67.0f,73.8f,81.2f,89.2f,97.9f,107.3f,
              117.4f,128.3f,140.0f},
    .level = {1.0f,0.5f,0.32f,0.2f,0.13f,0.09f,0.06f,0.042f,0.03f,0.021f,
              0.015f,0.011f,0.008f,0.006f,0.0045f,0.0034f,0.0026f,0.002f,
              0.0015f,0.0012f,0.0009f,0.0007f,0.00055f,0.00044f,0.00035f,
              0.00028f,0.00022f,0.00018f,0.00014f,0.00011f,0.00009f,0.00007f},
    .env = {0.0f,1.0f,0.62f,0.4f,0.27f,0.18f,0.12f,0.08f,
            0.055f,0.037f,0.025f,0.017f,0.011f,0.007f,0.003f,0.0f},
    .duration = 1.6f,
    .decay_power = 0.8f,
    .gain = 1.8f,
};

void acxel_init(AcxelEngine *e, float sample_rate) {
    memset(e, 0, sizeof(*e));
    e->sample_rate = sample_rate;
    e->color = 0.0f;
    e->time_stretch = 1.0f;
}

void acxel_note_on(AcxelEngine *e, const AcxelPreset *preset, float freq, float velocity) {
    AcxelVoice *v = NULL;
    for (int i = 0; i < ACXEL_MAX_VOICES; i++) {
        if (!e->voices[i].active) { v = &e->voices[i]; break; }
    }
    if (!v) v = &e->voices[0]; /* steal oldest slot */
    memset(v, 0, sizeof(*v));
    v->active = 1;
    v->freq = freq;
    v->velocity = velocity;
    v->preset = preset;
    float dur = preset->duration * e->time_stretch;
    if (dur < 0.05f) dur = 0.05f;
    v->env_rate = 1.0f / (dur * e->sample_rate);
}

void acxel_note_off(AcxelEngine *e, float freq) {
    for (int i = 0; i < ACXEL_MAX_VOICES; i++) {
        AcxelVoice *v = &e->voices[i];
        if (v->active && v->freq > freq * 0.99f && v->freq < freq * 1.01f)
            v->env_rate *= 8.0f;
    }
}

void acxel_note_off_all(AcxelEngine *e) {
    for (int i = 0; i < ACXEL_MAX_VOICES; i++) e->voices[i].active = 0;
}

static float env_at(const AcxelPreset *p, float pos) {
    if (pos <= 0.0f) return p->env[0];
    if (pos >= 1.0f) return p->env[ACXEL_BREAKPOINTS - 1];
    float x = pos * (ACXEL_BREAKPOINTS - 1);
    int i = (int)x;
    float f = x - (float)i;
    return p->env[i] * (1.0f - f) + p->env[i + 1] * f;
}

float acxel_render(AcxelEngine *e, float *out, int frames) {
    float peak = 0.0f;
    float nyquist_guard = 0.45f * e->sample_rate;
    for (int n = 0; n < frames; n++) {
        float sum = 0.0f;
        for (int vi = 0; vi < ACXEL_MAX_VOICES; vi++) {
            AcxelVoice *v = &e->voices[vi];
            if (!v->active) continue;
            const AcxelPreset *p = v->preset;
            float env = env_at(p, v->env_pos);
            float voice_sum = 0.0f;
            for (int i = 0; i < ACXEL_PARTIALS; i++) {
                float pfreq = v->freq * p->ratio[i];
                if (pfreq > nyquist_guard) continue;
                /* COLOR tilt: gain scales with partial index. */
                float tilt = powf((float)(i + 1), e->color * 0.45f);
                /* Higher partials decay faster: extra falloff over env time. */
                float decay = expf(-p->decay_power * (float)i * v->env_pos * 0.35f);
                float amp = p->level[i] * tilt * decay;
                if (amp < 0.00005f) continue;
                v->phase[i] += (float)(2.0 * M_PI) * pfreq / e->sample_rate;
                if (v->phase[i] > (float)(2.0 * M_PI)) v->phase[i] -= (float)(2.0 * M_PI);
                voice_sum += amp * sinf(v->phase[i]);
            }
            sum += voice_sum * env * v->velocity * p->gain;
            v->env_pos += v->env_rate;
            if (v->env_pos >= 1.0f) v->active = 0;
        }
        float s = sum * 0.13f; /* headroom for stacked partials, measured no clip */
        out[n] = s;
        float a = fabsf(s);
        if (a > peak) peak = a;
    }
    return peak;
}
