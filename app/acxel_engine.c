/* Technos Acxel-1 additive engine. See header. */
#include "acxel_engine.h"
#include <stddef.h>
#include "fastmath.h"  /* fm1-base: no libm headers on device */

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


/* 0.1.3 chord crackle work. On the real FM-1 single notes sang and
   4-note chords crackled. The old inner loop ran a polynomial sine
   plus an amp smoothing step and two branches for every partial of
   every voice, every sample: 128 sines a sample in a chord, plus
   powf and expf per partial per voice every 32 samples. On the
   JieLi chip that risks missing the 5.8 ms render deadline, and a
   missed deadline is crackle. Fixes, single-note timbre kept:
   - 1024-entry sine table with linear interpolation, uint32 phase
     accumulators that wrap by themselves (branchless inner loop).
   - Only partials loud enough to hear are in the render list; the
     list is rebuilt at control rate, not tested per sample.
   - Amp, envelope, fade and voice gain move as per-sample linear
     ramps set at control rate (one add each, no smoothing maths).
   - COLOR tilt is cached for all voices and rebuilt only while the
     COLOR knob is actually moving; partial decay is one expf per
     voice per control block, then iterative multiplies.
   - Active-voice gain scaling, smoothed: 1 voice x1.00 (unchanged),
     2 x0.71, 3 x0.58, 4 x0.50 (1/sqrt(n)), so chords stop slamming the soft
     limiter. Limiter itself kept: 0.9*tanh, ceiling below full.
   LFO (vibrato at control rate, tremolo per sample), chorus (one
   modulated delay read a sample) and residual noise (xorshift plus
   one-pole) are each a handful of operations a sample. */

#define CTRL_BLOCK 32
#define SINE_BITS 10
#define SINE_SIZE (1 << SINE_BITS)
static float sine_table[SINE_SIZE + 1];
static int sine_ready;

static inline float sine_lookup(uint32_t phase)
{
    uint32_t idx = phase >> (32 - SINE_BITS);
    float frac = (float)((phase >> (32 - SINE_BITS - 10)) & 0x3FFu) *
                 (1.0f / 1024.0f);
    float a = sine_table[idx];
    return a + (sine_table[idx + 1] - a) * frac;
}
static inline float sine_cycles(float cycles)
{
    return sine_lookup((uint32_t)(cycles * 4294967296.0f));
}

static void zero_bytes(void *p, unsigned n)
{
    unsigned char *b = (unsigned char *)p;
    for (unsigned i = 0; i < n; i++) b[i] = 0;
}

void acxel_init(AcxelEngine *e, float sample_rate) {
    zero_bytes(e, sizeof(*e));
    e->sample_rate = sample_rate;
    e->color = 0.0f;
    e->color_now = 0.0f;
    e->time_stretch = 1.0f;
    e->time_now = 1.0f;
    e->tilt_color = 99.0f;           /* force first tilt build */
    e->gain_now = 1.0f;
    e->noise_state = 0x2545F491u;
    e->lfo_rate = 5.0f;
    e->lfo_depth = 0.4f;
    e->fx_mix = 0.35f;
    e->fx_rate = 0.8f;
    for (int i = 0; i < ACXEL_PARTIALS; i++) {
        e->tilt[i] = 1.0f;
        e->log_partial[i] = fm_log2f((float)(i + 1));
    }
    if (!sine_ready) {
        for (int i = 0; i <= SINE_SIZE; i++)
            sine_table[i] = fm_sinf((float)i * (float)(2.0 * M_PI) /
                                    (float)SINE_SIZE);
        sine_ready = 1;
    }
}

static void voice_increments(AcxelEngine *e, AcxelVoice *v) {
    const AcxelPreset *p = v->preset;
    float fade_lo = 0.32f * e->sample_rate;
    float fade_hi = 0.45f * e->sample_rate;
    for (int i = 0; i < ACXEL_PARTIALS; i++) {
        float pfreq = v->freq * p->ratio[i] *
                      fm_exp2f(p->beat[i] * (1.0f / 1200.0f));
        v->inc_base[i] = (uint32_t)(pfreq / e->sample_rate *
                                    4294967296.0f);
        v->inc[i] = v->inc_base[i];
        if (pfreq <= fade_lo) v->band[i] = 1.0f;
        else if (pfreq >= fade_hi) v->band[i] = 0.0f;
        else {
            float t = (pfreq - fade_lo) / (fade_hi - fade_lo);
            v->band[i] = 0.5f + 0.5f * fm_cosf((float)M_PI * t);
        }
    }
}

void acxel_refresh(AcxelEngine *e) {
    for (int vi = 0; vi < ACXEL_MAX_VOICES; vi++)
        if (e->voices[vi].active) voice_increments(e, &e->voices[vi]);
}

static float env_at(const AcxelPreset *p, float pos) {
    if (pos <= 0.0f) return p->env[0];
    if (pos >= 1.0f) return p->env[ACXEL_BREAKPOINTS - 1];
    float x = pos * (ACXEL_BREAKPOINTS - 1);
    int i = (int)x;
    float f = x - (float)i;
    f = f * f * (3.0f - 2.0f * f);   /* smoothstep, no slope steps */
    return p->env[i] * (1.0f - f) + p->env[i + 1] * f;
}

/* Control-rate voice update: targets, ramps, render list. */
static void voice_control(AcxelEngine *e, AcxelVoice *v) {
    const AcxelPreset *p = v->preset;
    float dur = p->duration * e->time_now;
    if (dur < 0.05f) dur = 0.05f;
    v->env_rate = 1.0f / (dur * e->sample_rate);
    if (v->releasing) v->env_rate *= 4.0f;
    if (v->held && !v->releasing) v->env_rate = 0.0f; /* parked */
    /* decay of partial i is base^i: one expf, then multiplies */
    float base = fm_expf(-p->decay_power * v->env_pos * 0.35f);
    float decay = 1.0f;
    v->pcount = 0;
    for (int i = 0; i < ACXEL_PARTIALS; i++) {
        float target = p->level[i] * e->tilt[i] * decay * v->band[i];
        decay *= base;
        v->amp_target[i] = target;
        v->amp_step[i] = (target - v->amp_now[i]) * (1.0f / CTRL_BLOCK);
        if (target > 0.00003f || v->amp_now[i] > 0.00003f)
            v->plist[v->pcount++] = (uint8_t)i;
    }
    if (v->held && !v->releasing) {
        /* glide to sustain over about 120 ms, no level jump */
        float k = CTRL_BLOCK / (0.120f * e->sample_rate);
        v->env_step = (v->env_sustain - v->env_now) * k *
                      (1.0f / CTRL_BLOCK);
    } else {
        float env_next = env_at(p, v->env_pos + v->env_rate * CTRL_BLOCK);
        v->env_step = (env_next - v->env_now) * (1.0f / CTRL_BLOCK);
    }
    if (v->releasing) {
        float step = CTRL_BLOCK / (0.025f * e->sample_rate);
        v->fade_step = -(step < v->fade ? step : v->fade) *
                       (1.0f / CTRL_BLOCK);
    } else if (v->fade < 1.0f) {
        float step = CTRL_BLOCK / (0.003f * e->sample_rate);
        float room = 1.0f - v->fade;
        v->fade_step = (step < room ? step : room) * (1.0f / CTRL_BLOCK);
    } else
        v->fade_step = 0.0f;
}

void acxel_note_on(AcxelEngine *e, const AcxelPreset *preset, float freq, float velocity) {
    AcxelVoice *v = NULL;
    for (int i = 0; i < ACXEL_MAX_VOICES; i++) {
        if (!e->voices[i].active) { v = &e->voices[i]; break; }
    }
    if (!v) v = &e->voices[0]; /* steal oldest slot, fade-in covers it */
    zero_bytes(v, sizeof(*v));
    v->active = 1;
    v->freq = freq;
    v->velocity = velocity;
    v->preset = preset;
    voice_increments(e, v);
    voice_control(e, v);
    for (int i = 0; i < ACXEL_PARTIALS; i++) v->amp_now[i] = v->amp_target[i];
}

void acxel_note_off(AcxelEngine *e, float freq) {
    for (int i = 0; i < ACXEL_MAX_VOICES; i++) {
        AcxelVoice *v = &e->voices[i];
        if (v->active && v->freq > freq * 0.99f && v->freq < freq * 1.01f)
            { v->releasing = 1; v->held = 0; }
    }
}

void acxel_voice_hold(AcxelEngine *e, float freq, int on) {
    for (int i = 0; i < ACXEL_MAX_VOICES; i++) {
        AcxelVoice *v = &e->voices[i];
        if (!v->active || v->freq <= freq * 0.99f ||
            v->freq >= freq * 1.01f)
            continue;
        if (on && !v->releasing) {
            v->held = 1;
            /* sustain near where it already is: no jump either way */
            float lvl = v->env_now;
            if (lvl < 0.45f) lvl = 0.45f;
            if (lvl > 0.85f) lvl = 0.85f;
            v->env_sustain = lvl;
        } else
            v->held = 0;
    }
}

void acxel_note_off_all(AcxelEngine *e) {
    for (int i = 0; i < ACXEL_MAX_VOICES; i++) e->voices[i].active = 0;
}

static void control_tick(AcxelEngine *e) {
    static const float voice_gain[ACXEL_MAX_VOICES + 1] =
        {1.0f, 1.0f, 0.707f, 0.577f, 0.5f};
    float k_slow = CTRL_BLOCK / (0.030f * e->sample_rate);
    if (k_slow > 1.0f) k_slow = 1.0f;
    e->color_now += (e->color - e->color_now) * k_slow;
    e->time_now += (e->time_stretch - e->time_now) * k_slow;
    if (fm_fabsf(e->color_now - e->tilt_color) > 0.002f) {
        e->tilt_color = e->color_now;
        for (int i = 0; i < ACXEL_PARTIALS; i++)
            e->tilt[i] = fm_exp2f(e->color_now * 0.45f * e->log_partial[i]);
    }
    /* vibrato: scale increments at control rate, inner loop unchanged */
    if (e->lfo_on) {
        float factor = 1.0f + e->lfo_depth * 0.01f *
                       sine_cycles(e->lfo_phase);
        for (int vi = 0; vi < ACXEL_MAX_VOICES; vi++) {
            AcxelVoice *v = &e->voices[vi];
            if (!v->active) continue;
            for (int j = 0; j < v->pcount; j++) {
                int i = v->plist[j];
                v->inc[i] = (uint32_t)((float)v->inc_base[i] * factor);
            }
        }
    }
    int sounding = 0;
    float activity = 0.0f;
    for (int vi = 0; vi < ACXEL_MAX_VOICES; vi++) {
        AcxelVoice *v = &e->voices[vi];
        if (!v->active) continue;
        if (v->releasing && v->fade <= 0.001f) { v->active = 0; continue; }
        if (!v->held && (v->env_pos >= 1.02f ||
            (v->env_pos >= 1.0f && v->env_now < 0.001f))) {
            v->active = 0;
            continue;
        }
        voice_control(e, v);
        if (v->fade > 0.02f) sounding++;
        float a = v->env_now * v->fade;
        if (a > activity) activity = a;
    }
    e->gain_step = (voice_gain[sounding] - e->gain_now) *
                   (1.0f / CTRL_BLOCK);
    e->activity_step = (activity - e->activity_now) * (1.0f / CTRL_BLOCK);
    e->fx_mix_now += (e->fx_mix - e->fx_mix_now) * 0.25f;
}

float acxel_render(AcxelEngine *e, float *out, int frames) {
    float peak = 0.0f;
    float lfo_inc = e->lfo_rate / e->sample_rate;
    float fx_inc = e->fx_rate / e->sample_rate;
    for (int n = 0; n < frames; n++) {
        if ((n & (CTRL_BLOCK - 1)) == 0) control_tick(e);
        float sum = 0.0f;
        for (int vi = 0; vi < ACXEL_MAX_VOICES; vi++) {
            AcxelVoice *v = &e->voices[vi];
            if (!v->active) continue;
            float voice_sum = 0.0f;
            for (int j = 0; j < v->pcount; j++) {
                int i = v->plist[j];
                v->phase[i] += v->inc[i];
                v->amp_now[i] += v->amp_step[i];
                voice_sum += v->amp_now[i] * sine_lookup(v->phase[i]);
            }
            sum += voice_sum * v->env_now * v->fade * v->velocity *
                   v->preset->gain;
            v->env_now += v->env_step;
            v->fade += v->fade_step;
            v->env_pos += v->env_rate;
        }
        e->gain_now += e->gain_step;
        e->activity_now += e->activity_step;
        sum *= e->gain_now;
        if (e->lfo_on) {
            float trem = 1.0f - e->lfo_depth * 0.30f *
                         (0.5f + 0.5f * sine_cycles(e->lfo_phase + 0.25f));
            sum *= trem;
            e->lfo_phase += lfo_inc;
            if (e->lfo_phase >= 1.0f) e->lfo_phase -= 1.0f;
        }
        if (e->noise_level > 0.001f && e->activity_now > 0.001f) {
            uint32_t s = e->noise_state;
            s ^= s << 13; s ^= s >> 17; s ^= s << 5;
            e->noise_state = s;
            float white = (float)((s >> 9) & 0x7FFFu) * (1.0f / 16384.0f) -
                          1.0f;
            e->noise_lp += (white - e->noise_lp) * 0.18f;
            sum += e->noise_lp * e->noise_level * 0.10f * e->activity_now;
        }
        /* chorus: delay line always written so toggling FX on is clean */
        e->delay[e->delay_pos] = sum;
        if (e->fx_on && e->fx_mix_now > 0.001f) {
            float len = e->sample_rate * (0.007f + 0.003f *
                        sine_cycles(e->fx_phase));
            float read = (float)e->delay_pos - len;
            if (read < 0.0f) read += ACXEL_DELAY;
            int r0 = (int)read;
            float frac = read - (float)r0;
            float wet = e->delay[r0] * (1.0f - frac) +
                        e->delay[(r0 + 1) & (ACXEL_DELAY - 1)] * frac;
            sum = sum * (1.0f - 0.35f * e->fx_mix_now) +
                  wet * 0.55f * e->fx_mix_now;
            e->fx_phase += fx_inc;
            if (e->fx_phase >= 1.0f) e->fx_phase -= 1.0f;
        }
        e->delay_pos = (e->delay_pos + 1) & (ACXEL_DELAY - 1);
        /* soft limit: small-signal level as before, ceiling 0.9 */
        float s = 0.9f * fm_tanhf(sum * 0.144f);
        out[n] = s;
        float a = fm_fabsf(s);
        if (a > peak) peak = a;
    }
    return peak;
}
