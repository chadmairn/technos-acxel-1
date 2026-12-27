/* Technos Acxel-1 for VIBE FM. MPL-2.0.
   Additive resynthesis instrument inspired by the Technos Acxel
   resynthesizer (Quebec, 1987). Not affiliated with Technos.
   Native Vibe port of the FM-1 firmware of the same name: the
   480x320 screen becomes the Grapher, 32 red LED partial bars you
   draw with touch, pads pick sounds, encoders shape them.
   Engine: 4 voices x 32 sine partials, control-rate levels with
   smoothing, bandlimited partials, soft limiting (0.1.3 fixes). */
#include "vibe.h"
#include "vibe_gfx.h"
#include "vibe_dsp.h"

VIBE_PARALLEL_AUDIO

#define PARTIALS 32
#define BREAKPOINTS 16
#define VOICES 4
#define CTRL 32
#define DELAYN 2048

typedef struct {
  const char *name;
  float ratio[PARTIALS];
  float level[PARTIALS];
  float env[BREAKPOINTS];
  float duration, decay_power, gain;
} Preset;

static const Preset PRESETS[3] = {
  { "BELL",
    {0.5f,1.0f,1.19f,1.5f,2.0f,2.74f,3.36f,4.07f,4.16f,5.43f,6.79f,8.21f,9.5f,11.0f,12.8f,14.9f,17.1f,19.6f,22.4f,25.5f,28.9f,32.6f,36.7f,41.2f,46.1f,51.5f,57.4f,63.9f,71.0f,78.8f,87.3f,96.6f},
    {0.55f,1.0f,0.65f,0.45f,0.8f,0.5f,0.35f,0.55f,0.3f,0.4f,0.28f,0.22f,0.16f,0.12f,0.09f,0.07f,0.05f,0.04f,0.03f,0.024f,0.018f,0.014f,0.011f,0.008f,0.006f,0.005f,0.004f,0.003f,0.002f,0.0015f,0.001f,0.0008f},
    {0.0f,1.0f,0.82f,0.66f,0.54f,0.44f,0.36f,0.29f,0.23f,0.18f,0.14f,0.10f,0.07f,0.045f,0.02f,0.0f},
    4.0f, 0.55f, 1.0f },
  { "VOICE AH",
    {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32},
    {1.0f,0.55f,0.85f,0.8f,0.4f,0.28f,0.35f,0.6f,0.55f,0.32f,0.2f,0.16f,0.22f,0.3f,0.18f,0.1f,0.07f,0.05f,0.04f,0.03f,0.024f,0.019f,0.015f,0.012f,0.01f,0.008f,0.006f,0.005f,0.004f,0.003f,0.0025f,0.002f},
    {0.0f,0.55f,0.9f,1.0f,1.0f,0.98f,0.96f,0.94f,0.92f,0.9f,0.86f,0.8f,0.68f,0.5f,0.25f,0.0f},
    2.5f, 0.12f, 0.5f },
  { "POND DROP",
    {1.0f,2.0f,2.99f,4.16f,5.43f,6.79f,8.21f,9.85f,11.6f,13.4f,15.4f,17.6f,20.0f,22.7f,25.6f,28.8f,32.3f,36.1f,40.2f,44.7f,49.6f,54.9f,60.7f,67.0f,73.8f,81.2f,89.2f,97.9f,107.3f,117.4f,128.3f,140.0f},
    {1.0f,0.5f,0.32f,0.2f,0.13f,0.09f,0.06f,0.042f,0.03f,0.021f,0.015f,0.011f,0.008f,0.006f,0.0045f,0.0034f,0.0026f,0.002f,0.0015f,0.0012f,0.0009f,0.0007f,0.00055f,0.00044f,0.00035f,0.00028f,0.00022f,0.00018f,0.00014f,0.00011f,0.00009f,0.00007f},
    {0.0f,1.0f,0.62f,0.4f,0.27f,0.18f,0.12f,0.08f,0.055f,0.037f,0.025f,0.017f,0.011f,0.007f,0.003f,0.0f},
    1.6f, 0.8f, 1.8f }
};

/* Editable Grapher state, written by events, read by audio as
   single floats. eff_level is the drawn spectrum after MORPH. */
static volatile int preset_idx;
static volatile float p_color, p_time, p_morph, p_noise;
static volatile float eff_level[PARTIALS];
static volatile float eff_env[BREAKPOINTS];
static volatile float eff_ratio[PARTIALS];
static volatile float eff_duration, eff_decay, eff_gain;
static float drawn_level[3][PARTIALS];
static float drawn_env[3][BREAKPOINTS];
static float drawn_ratio[3][PARTIALS];
static float slot_duration[3], slot_decay[3], slot_gain[3];
static int gen_active[3], gen_seed_slot[3], gen_seed_next;
static volatile int page;          /* 0 SOUND grapher, 1 ENV */
static volatile int lfo_on, fx_on, arp_on, seq_on;
static int help, splash_done;
static volatile unsigned audio_frames;
static unsigned splash_start;
static int sel_partial;

enum { PAR_COLOR, PAR_TIME, PAR_MORPH, PAR_NOISE, PAR_PRESET };
static void rebuild_effective(void) {
  int a = preset_idx, b = (preset_idx + 1) % 3;
  float m = p_morph;
  for (int i = 0; i < PARTIALS; i++)
    eff_level[i] = drawn_level[a][i] * (1.0f - m) + drawn_level[b][i] * m;
  for (int i = 0; i < BREAKPOINTS; i++)
    eff_env[i] = drawn_env[a][i] * (1.0f - m) + drawn_env[b][i] * m;
  for (int i = 0; i < PARTIALS; i++)
    eff_ratio[i] = drawn_ratio[a][i] * (1.0f - m) + drawn_ratio[b][i] * m;
  eff_duration = slot_duration[a] * (1.0f - m) + slot_duration[b] * m;
  eff_decay = slot_decay[a] * (1.0f - m) + slot_decay[b] * m;
  eff_gain = slot_gain[a] * (1.0f - m) + slot_gain[b] * m;
}

/* ---- GENERATE / MUTATE: seeded musical random sounds ---- */
static unsigned rng_state;
static float rnd(void) {  /* xorshift32, 0..1 */
  unsigned x = rng_state;
  x ^= x << 13; x ^= x >> 17; x ^= x << 5;
  rng_state = x;
  return (float)((x >> 9) & 0x7FFFFFu) * (1.0f / 8388608.0f);
}
static float rnd_range(float lo, float hi) { return lo + (hi - lo) * rnd(); }
static int next_seed(void) {
  if (!gen_seed_next)  /* first tap: seed from time played, then it increments */
    gen_seed_next = 1000 + (int)((audio_frames / 997u) % 9000u);
  int seed = gen_seed_next;
  gen_seed_next = seed >= 9999 ? 1000 : seed + 1;
  rng_state = (unsigned)seed * 2654435761u ^ 0x9E3779B9u;
  if (!rng_state) rng_state = 0x1234567u;
  return seed;
}
static void finish_generated(int seed) {
  int a = preset_idx;
  float peak = 0.0f, sum = 0.0f;
  for (int i = 0; i < PARTIALS; i++) {
    if (drawn_level[a][i] > peak) peak = drawn_level[a][i];
  }
  if (peak > 0.001f)
    for (int i = 0; i < PARTIALS; i++) drawn_level[a][i] *= 0.95f / peak;
  for (int i = 0; i < PARTIALS; i++) sum += drawn_level[a][i];
  slot_gain[a] = vd_clamp(2.8f / vd_pow(sum + 0.5f, 0.75f), 0.35f, 1.8f);
  gen_active[a] = 1;
  gen_seed_slot[a] = seed;
  p_morph = 0.0f;
  vibe_param_set(PAR_MORPH, 0.0f);
  rebuild_effective();
}
static void generate_sound(void) {
  int a = preset_idx, seed = next_seed();
  int kind = (int)(rnd() * 5.0f);       /* 0 harmonic 1 bell 2 formant 3 pluck 4 pad */
  if (kind > 4) kind = 4;
  float alpha = kind == 4 ? rnd_range(0.9f, 1.7f) :
                kind == 1 ? rnd_range(0.35f, 0.9f) : rnd_range(0.45f, 1.35f);
  float odd_boost = rnd_range(0.7f, 1.6f), even_boost = rnd_range(0.7f, 1.4f);
  float formant1 = rnd_range(2.0f, 7.0f), formant2 = rnd_range(8.0f, 18.0f);
  float formant_amt = kind == 2 ? rnd_range(0.8f, 1.8f) : rnd_range(0.0f, 0.7f);
  float stretch = rnd_range(1.0f, 1.10f);
  float walk = 1.0f;
  for (int i = 0; i < PARTIALS; i++) {
    float n = (float)(i + 1);
    walk *= rnd_range(0.82f, 1.22f);            /* smoothed random walk */
    walk = vd_clamp(walk, 0.45f, 1.8f);
    float lv = vd_pow(n, -alpha) * walk;
    lv *= (i % 2 == 0) ? odd_boost : even_boost;
    float d1 = vd_log2(n / formant1), d2 = vd_log2(n / formant2);
    lv *= 1.0f + formant_amt * vd_pow(2.7182818f, -d1 * d1 * 2.2f)
               + 0.6f * formant_amt * vd_pow(2.7182818f, -d2 * d2 * 2.2f);
    float drop = kind == 1 ? 0.30f : kind == 4 ? 0.12f : 0.16f;
    if (i > 2 && rnd() < drop * (0.4f + n / 32.0f)) lv *= 0.04f;
    drawn_level[a][i] = lv;
    if (kind == 1)  /* inharmonic bell ratios, jittered from the Bell preset */
      drawn_ratio[a][i] = PRESETS[0].ratio[i] * rnd_range(0.985f, 1.015f);
    else if (rnd() < 0.18f)  /* occasional stretched partials */
      drawn_ratio[a][i] = vd_pow(n, stretch);
    else
      drawn_ratio[a][i] = n;
  }
  if (kind == 1 && rnd() < 0.5f) drawn_ratio[a][0] = 0.5f;
  drawn_level[a][0] = vd_clamp(drawn_level[a][0], 0.55f, 1.0f);
  if (rnd() < 0.35f) {  /* beating pair: a near twin of a low partial */
    int i = 1 + (int)(rnd() * 5.0f);
    drawn_ratio[a][i + 1] = drawn_ratio[a][i] * rnd_range(1.0015f, 1.004f);
    drawn_level[a][i + 1] = drawn_level[a][i] * rnd_range(0.4f, 0.8f);
  }
  /* envelope: pluck, bell decay, swell, pad, or sustain */
  int shape = kind == 3 ? 0 : kind == 1 ? 1 : kind == 4 ? 3 : (int)(rnd() * 5.0f);
  if (shape > 4) shape = 4;
  float attack = shape == 2 ? rnd_range(0.25f, 0.45f) :
                 shape == 3 ? rnd_range(0.3f, 0.55f) : rnd_range(0.0f, 0.08f);
  float curve = rnd_range(1.6f, 4.5f);
  float sustain = shape == 4 ? rnd_range(0.55f, 0.9f) :
                  shape == 3 ? rnd_range(0.5f, 0.85f) : rnd_range(0.0f, 0.25f);
  for (int i = 0; i < BREAKPOINTS; i++) {
    float t = (float)i / (float)(BREAKPOINTS - 1), v;
    if (t < attack) v = attack > 0.001f ? t / attack : 1.0f;
    else {
      float u = (t - attack) / (1.0f - attack);
      v = sustain + (1.0f - sustain) * vd_pow(2.7182818f, -curve * u);
      if (shape == 3) v *= 1.0f - u * u * 0.85f;  /* pad closes down */
    }
    drawn_env[a][i] = vd_clamp(v * rnd_range(0.94f, 1.03f), 0.0f, 1.0f);
  }
  drawn_env[a][0] = 0.0f;
  drawn_env[a][BREAKPOINTS - 1] = 0.0f;
  slot_duration[a] = shape == 0 ? rnd_range(1.0f, 2.2f) :
                     shape == 1 ? rnd_range(3.0f, 5.5f) :
                     shape == 3 ? rnd_range(3.5f, 6.0f) : rnd_range(2.0f, 4.0f);
  slot_decay[a] = kind == 1 ? rnd_range(0.35f, 0.8f) :
                  kind == 3 ? rnd_range(0.5f, 1.0f) : rnd_range(0.05f, 0.4f);
  finish_generated(seed);
}
static void mutate_sound(void) {
  int a = preset_idx, seed = next_seed();
  float walk = 1.0f;
  for (int i = 0; i < PARTIALS; i++) {
    walk *= rnd_range(0.88f, 1.14f);
    walk = vd_clamp(walk, 0.6f, 1.6f);
    drawn_level[a][i] = vd_clamp(drawn_level[a][i] * walk, 0.0f, 1.2f);
    if (drawn_level[a][i] < 0.002f && rnd() < 0.25f)
      drawn_level[a][i] = rnd_range(0.01f, 0.08f);  /* wake a quiet partial */
    drawn_ratio[a][i] *= rnd_range(0.9985f, 1.0015f);
  }
  for (int i = 1; i < BREAKPOINTS - 1; i++)
    drawn_env[a][i] = vd_clamp(drawn_env[a][i] + rnd_range(-0.07f, 0.07f), 0.0f, 1.0f);
  slot_duration[a] = vd_clamp(slot_duration[a] * rnd_range(0.88f, 1.14f), 0.6f, 6.5f);
  slot_decay[a] = vd_clamp(slot_decay[a] + rnd_range(-0.08f, 0.08f), 0.0f, 1.2f);
  finish_generated(seed);
}

/* Note queue: events write, audio reads. Single writer ring. */
#define QN 64
static volatile int q_note[QN];
static volatile float q_vel[QN];
static volatile unsigned q_head, q_tail;
static void queue_note(int note, float vel) {
  unsigned h = q_head;
  if (h - q_tail >= QN) return;
  q_note[h & (QN - 1)] = note;
  q_vel[h & (QN - 1)] = vel;
  VIBE_RELEASE();
  q_head = h + 1;
}

/* ---- audio flow ---- */
typedef struct {
  int active, releasing, note;
  float freq, velocity;
  float phase[PARTIALS], inc[PARTIALS], inc_base[PARTIALS];
  float band[PARTIALS], level[PARTIALS];
  float amp_now[PARTIALS], amp_step[PARTIALS];
  unsigned char plist[PARTIALS];
  int pcount;
  float env_pos, env_rate, env_now, env_step, fade, fade_step;
} Voice;

static float sr;
static Voice voices[VOICES];
static float color_now, time_now, tilt[PARTIALS], tilt_color = 99.0f;
static float gain_now = 1.0f, gain_step, activity_now, activity_step;
static float lfo_phase, fx_phase, fx_mix_now;
static unsigned noise_state = 0x2545F491u;
static float noise_lp, delay_line[DELAYN];
static int delay_pos;
static int held_notes[16], held_count;
static int seq_notes[16], seq_count, seq_step;
static float step_timer;

static float env_at(float pos) {
  if (pos <= 0.0f) return eff_env[0];
  if (pos >= 1.0f) return eff_env[BREAKPOINTS - 1];
  float x = pos * (BREAKPOINTS - 1);
  int i = (int)x;
  float f = x - (float)i;
  f = f * f * (3.0f - 2.0f * f);
  return eff_env[i] * (1.0f - f) + eff_env[i + 1] * f;
}

static void voice_control(Voice *v) {
  float dur = eff_duration * time_now;
  if (dur < 0.05f) dur = 0.05f;
  v->env_rate = 1.0f / (dur * sr);
  if (v->releasing) v->env_rate *= 4.0f;
  float base = vd_pow(2.7182818f, -eff_decay * v->env_pos * 0.35f);
  float decay = 1.0f;
  v->pcount = 0;
  for (int i = 0; i < PARTIALS; i++) {
    float target = v->level[i] * tilt[i] * decay * v->band[i];
    decay *= base;
    v->amp_step[i] = (target - v->amp_now[i]) * (1.0f / CTRL);
    if (target > 0.00003f || v->amp_now[i] > 0.00003f)
      v->plist[v->pcount++] = (unsigned char)i;
  }
  float env_next = env_at(v->env_pos + v->env_rate * CTRL);
  v->env_step = (env_next - v->env_now) * (1.0f / CTRL);
  if (v->releasing) {
    float step = CTRL / (0.025f * sr);
    v->fade_step = -(step < v->fade ? step : v->fade) * (1.0f / CTRL);
  } else if (v->fade < 1.0f) {
    float step = CTRL / (0.003f * sr);
    float room = 1.0f - v->fade;
    v->fade_step = (step < room ? step : room) * (1.0f / CTRL);
  } else v->fade_step = 0.0f;
}

static void note_on_audio(int note, float vel) {
  Voice *v = 0;
  for (int i = 0; i < VOICES; i++)
    if (!voices[i].active) { v = &voices[i]; break; }
  if (!v) v = &voices[0];
  v->active = 1; v->releasing = 0; v->note = note;
  v->freq = vd_mtof((float)note);
  v->velocity = vel > 0.05f ? vel : 0.8f;
    v->env_pos = 0.0f; v->env_now = env_at(0.0f); v->fade = 0.0f;
  float fade_lo = 0.32f * sr, fade_hi = 0.45f * sr;
  for (int i = 0; i < PARTIALS; i++) {
    float pf = v->freq * eff_ratio[i];
    v->inc_base[i] = pf / sr;
    v->inc[i] = v->inc_base[i];
    v->phase[i] = 0.0f;
    v->level[i] = eff_level[i];
    if (pf <= fade_lo) v->band[i] = 1.0f;
    else if (pf >= fade_hi) v->band[i] = 0.0f;
    else {
      float t = (pf - fade_lo) / (fade_hi - fade_lo);
      v->band[i] = 0.5f + 0.5f * vd_sin(0.25f + 0.5f * t);
    }
    v->amp_now[i] = 0.0f;
  }
  voice_control(v);
  for (int i = 0; i < PARTIALS; i++)
    v->amp_now[i] += v->amp_step[i] * CTRL;
}

static void note_off_audio(int note) {
  for (int i = 0; i < VOICES; i++)
    if (voices[i].active && voices[i].note == note)
      voices[i].releasing = 1;
}

static void control_tick(void) {
  static const float voice_gain[VOICES + 1] = {1.0f,1.0f,0.707f,0.577f,0.5f};
  float k = CTRL / (0.030f * sr);
  if (k > 1.0f) k = 1.0f;
  color_now += (p_color - color_now) * k;
  float target_time = vd_pow(2.0f, p_time);
  time_now += (target_time - time_now) * k;
  if (vd_absf(color_now - tilt_color) > 0.002f) {
    tilt_color = color_now;
    for (int i = 0; i < PARTIALS; i++)
      tilt[i] = vd_pow(2.0f, color_now * 0.45f * vd_log2((float)(i + 1)));
  }
  float lfo_factor = lfo_on ? 1.0f + 0.004f * vd_sin(lfo_phase) : 1.0f;
  int sounding = 0;
  float activity = 0.0f;
  for (int vi = 0; vi < VOICES; vi++) {
    Voice *v = &voices[vi];
    if (!v->active) continue;
    if (v->releasing && v->fade <= 0.001f) { v->active = 0; continue; }
    if (v->env_pos >= 1.02f || (v->env_pos >= 1.0f && v->env_now < 0.001f)) {
      v->active = 0; continue;
    }
    /* live Grapher: held voices follow the drawn or generated spectrum,
       ratios included, so GENERATE reshapes a ringing note at once */
    for (int i = 0; i < PARTIALS; i++) {
      float pf = v->freq * eff_ratio[i];
      v->level[i] = eff_level[i];
      v->inc_base[i] = pf / sr;
      v->inc[i] = v->inc_base[i] * lfo_factor;
      float fade_lo = 0.32f * sr, fade_hi = 0.45f * sr;
      if (pf <= fade_lo) v->band[i] = 1.0f;
      else if (pf >= fade_hi) v->band[i] = 0.0f;
      else {
        float t = (pf - fade_lo) / (fade_hi - fade_lo);
        v->band[i] = 0.5f + 0.5f * vd_sin(0.25f + 0.5f * t);
      }
    }
    voice_control(v);
    if (v->fade > 0.02f) sounding++;
    float a = v->env_now * v->fade;
    if (a > activity) activity = a;
  }
  gain_step = (voice_gain[sounding] - gain_now) * (1.0f / CTRL);
  activity_step = (activity - activity_now) * (1.0f / CTRL);
  fx_mix_now += ((fx_on ? 0.35f : 0.0f) - fx_mix_now) * 0.25f;
}

void vibe_on_audio(const float *in, float *out_l, float *out_r, int frames) {
  while (q_tail != q_head) {
    unsigned t = q_tail;
    VIBE_ACQUIRE();
    int note = q_note[t & (QN - 1)];
    float vel = q_vel[t & (QN - 1)];
    q_tail = t + 1;
    if (vel > 0.0f) note_on_audio(note, vel);
    else note_off_audio(note);
  }
  float lfo_inc = 5.0f / sr, fx_inc = 0.8f / sr;
  for (int n = 0; n < frames; n++) {
    if ((n & (CTRL - 1)) == 0) control_tick();
    /* ARP and SEQ step at 120 BPM eighth notes */
    if (arp_on || seq_on) {
      step_timer += 1.0f / sr;
      if (step_timer >= 0.25f) {
        step_timer = 0.0f;
        if (arp_on && held_count > 0) {
          note_on_audio(held_notes[seq_step % held_count], 0.8f);
          seq_step++;
        } else if (seq_on && seq_count > 0) {
          note_on_audio(seq_notes[seq_step % seq_count], 0.8f);
          seq_step++;
        }
      }
    }
    float sum = 0.0f;
    for (int vi = 0; vi < VOICES; vi++) {
      Voice *v = &voices[vi];
      if (!v->active) continue;
      float vs = 0.0f;
      for (int j = 0; j < v->pcount; j++) {
        int i = v->plist[j];
        v->phase[i] += v->inc[i];
        if (v->phase[i] >= 1.0f) v->phase[i] -= 1.0f;
        v->amp_now[i] += v->amp_step[i];
        vs += v->amp_now[i] * vd_sin(v->phase[i]);
      }
      sum += vs * v->env_now * v->fade * v->velocity * eff_gain;
      v->env_now += v->env_step;
      v->fade += v->fade_step;
      v->env_pos += v->env_rate;
    }
    gain_now += gain_step;
    activity_now += activity_step;
    sum *= gain_now;
    if (lfo_on) {
      float trem = 1.0f - 0.12f * (0.5f + 0.5f * vd_sin(lfo_phase + 0.25f));
      sum *= trem;
      lfo_phase += lfo_inc;
      if (lfo_phase >= 1.0f) lfo_phase -= 1.0f;
    }
    /* residual noise, excited by the voice and by audio input */
    float excite = activity_now;
    if (in) {
      float a = vd_absf(in[n]);
      if (a > excite) excite = a;
      sum += in[n] * 0.15f * p_noise;
    }
    if (p_noise > 0.001f && excite > 0.001f) {
      unsigned s = noise_state;
      s ^= s << 13; s ^= s >> 17; s ^= s << 5;
      noise_state = s;
      float white = (float)((s >> 9) & 0x7FFFu) * (1.0f / 16384.0f) - 1.0f;
      noise_lp += (white - noise_lp) * 0.18f;
      sum += noise_lp * p_noise * 0.10f * excite;
    }
    delay_line[delay_pos] = sum;
    if (fx_mix_now > 0.001f) {
      float len = sr * (0.007f + 0.003f * vd_sin(fx_phase));
      float read = (float)delay_pos - len;
      if (read < 0.0f) read += DELAYN;
      int r0 = (int)read;
      float frac = read - (float)r0;
      float wet = delay_line[r0] * (1.0f - frac) +
                  delay_line[(r0 + 1) & (DELAYN - 1)] * frac;
      sum = sum * (1.0f - 0.35f * fx_mix_now) + wet * 0.55f * fx_mix_now;
      fx_phase += fx_inc;
      if (fx_phase >= 1.0f) fx_phase -= 1.0f;
    }
    delay_pos = (delay_pos + 1) & (DELAYN - 1);
    float s = 0.9f * vd_tanh(sum * 0.144f);
    out_l[n] = s;
    out_r[n] = s;
  }
  audio_frames += (unsigned)frames;
}

/* ---- control flow ---- */
static const vibe_param PARAMS[] = {
  { "color",  "Color",  -1.0f, 1.0f, 0.0f, "", 0, 0 },
  { "time",   "Time",   -2.0f, 2.0f, 0.0f, "", 0, 0 },
  { "morph",  "Morph",   0.0f, 1.0f, 0.0f, "", 0, 0 },
  { "noise",  "Noise",   0.0f, 1.0f, 0.0f, "", 0, 0 },
  { "preset", "Preset",  0.0f, 2.0f, 0.0f, "", 3, 0 }
};
static const char *const GROUPS[] = {
  "A - Spectrum", "A - Spectrum", "A - Spectrum", "A - Spectrum", "A - Spectrum"
};
static const char *const HELP[] = {
  "KEYS", "play, velocity is loudness",
  "PADS 1-3", "Bell, Voice Ah, Pond drop",
  "DRAW", "touch the red bars: draw partials",
  "GENERATE", "tap it or pad 4: a new sound, GEN plus seed",
  "MUTATE", "tap it or pad 5: nudge the sound sideways",
  "ENC 1-4", "Color, Time, Morph, Noise",
  "K1 SOUND", "Grapher spectrum page",
  "K2 ENV", "envelope page, draw it too",
  "K3 LFO", "vibrato and tremolo on/off",
  "K4 ARP", "arpeggiate held notes",
  "K5 FX", "chorus on/off",
  "K6 SEQ", "loop your last 16 notes",
  "HOME", "this overview"
};

static void set_preset(int idx) {
  preset_idx = idx;
  p_morph = 0.0f;
  vibe_param_set(PAR_MORPH, 0.0f);
  vibe_param_set(PAR_PRESET, (float)idx);
  rebuild_effective();
  for (int i = 0; i < 16; i++)
    vibe_led_pad(i, i == 3 || i == 4 ? 0xFFB03A : 0xFF2A1A,
                 i == idx ? 1.0f : (i < 5 ? 0.3f : 0.0f));
}

void vibe_on_init(float sample_rate) {
  sr = sample_rate;
  color_now = 0.0f; time_now = 1.0f;
  p_color = 0.0f; p_time = 0.0f; p_morph = 0.0f; p_noise = 0.0f;
  for (int p = 0; p < 3; p++)
    for (int i = 0; i < PARTIALS; i++) drawn_level[p][i] = PRESETS[p].level[i];
  for (int p = 0; p < 3; p++)
    for (int i = 0; i < BREAKPOINTS; i++) drawn_env[p][i] = PRESETS[p].env[i];
  for (int p = 0; p < 3; p++) {
    for (int i = 0; i < PARTIALS; i++) drawn_ratio[p][i] = PRESETS[p].ratio[i];
    slot_duration[p] = PRESETS[p].duration;
    slot_decay[p] = PRESETS[p].decay_power;
    slot_gain[p] = PRESETS[p].gain;
    gen_active[p] = 0;
  }
  gen_seed_next = 0;
  for (int i = 0; i < PARTIALS; i++) tilt[i] = 1.0f;
  vibe_notes(VIBE_NOTES);
  vibe_params(PARAMS, 5);
  vibe_param_groups(GROUPS);
  vibe_editor_accent(0xFF2A1A);
  vf_mode(VF_ON_HOLD);
  vibe_label(VB_F1, "BELL");
  vibe_label(VB_F2, "VOICE");
  vibe_label(VB_F3, "POND");
  vibe_label(VB_F4, "RESET");
  vibe_label(VB_F5, "LFO");
  vibe_label(VB_F6, "FX");
  set_preset(0);
  splash_start = audio_frames;
}

static void held_add(int note) {
  for (int i = 0; i < held_count; i++) if (held_notes[i] == note) return;
  if (held_count < 16) held_notes[held_count++] = note;
}
static void held_remove(int note) {
  for (int i = 0; i < held_count; i++)
    if (held_notes[i] == note) {
      held_notes[i] = held_notes[--held_count];
      return;
    }
}

/* Grapher geometry, shared by draw and touch */
#define GX 24
#define GY 78
#define GW 432
#define GH 150
static void grapher_touch(int x, int y) {
  if (x < GX || x >= GX + GW || y < GY - 10 || y >= GY + GH + 10) return;
  float t = 1.0f - (float)(y - GY) / (float)GH;
  t = vd_clamp(t, 0.0f, 1.0f);
  if (page == 0) {
    int i = (x - GX) * PARTIALS / GW;
    if (i < 0) i = 0;
    if (i >= PARTIALS) i = PARTIALS - 1;
    sel_partial = i;
    /* log-ish draw: top of the bar is 1, bottom is silence */
    drawn_level[preset_idx][i] = t * t;
  } else {
    int i = (x - GX) * BREAKPOINTS / GW;
    if (i < 0) i = 0;
    if (i >= BREAKPOINTS) i = BREAKPOINTS - 1;
    drawn_env[preset_idx][i] = t;
  }
  rebuild_effective();
}

void vibe_on_event(const vibe_event *e) {
  int fid, r = vf_event(e, &fid);
  if (r == VF_PRESS && fid == 10) { splash_done = 1; generate_sound(); return; }
  if (r == VF_PRESS && fid == 11) { splash_done = 1; mutate_sound(); return; }
  if (r != 0) return;
  if (!splash_done && e->type != VIBE_EV_TOUCH) splash_done = 1;
  if (e->type == VIBE_EV_NOTE) {
    if (e->down) {
      held_add(e->id);
      if (seq_count < 16) seq_notes[seq_count++] = e->id;
      else {
        for (int i = 1; i < 16; i++) seq_notes[i - 1] = seq_notes[i];
        seq_notes[15] = e->id;
      }
      if (!arp_on) queue_note(e->id, e->value);
    } else {
      held_remove(e->id);
      queue_note(e->id, 0.0f);
    }
  }
  if (e->type == VIBE_EV_PAD && e->down && e->id < 3) set_preset(e->id);
  if (e->type == VIBE_EV_PAD && e->down && e->id == 3) generate_sound();
  if (e->type == VIBE_EV_PAD && e->down && e->id == 4) mutate_sound();
  if (e->type == VIBE_EV_PARAM) {
    if (e->id == PAR_COLOR) p_color = e->value;
    if (e->id == PAR_TIME) p_time = e->value;
    if (e->id == PAR_MORPH) { p_morph = e->value; rebuild_effective(); }
    if (e->id == PAR_NOISE) p_noise = e->value;
    if (e->id == PAR_PRESET) set_preset((int)(e->value + 0.5f));
  }
  if (e->type == VIBE_EV_ENCODER) {
    float d = e->value;
    if (e->id == VE_1) { p_color = vd_clamp(p_color + d * 0.05f, -1.0f, 1.0f); vibe_param_set(PAR_COLOR, p_color); }
    if (e->id == VE_2) { p_time = vd_clamp(p_time + d * 0.1f, -2.0f, 2.0f); vibe_param_set(PAR_TIME, p_time); }
    if (e->id == VE_3) { p_morph = vd_clamp(p_morph + d * 0.05f, 0.0f, 1.0f); vibe_param_set(PAR_MORPH, p_morph); rebuild_effective(); }
    if (e->id == VE_4) { p_noise = vd_clamp(p_noise + d * 0.05f, 0.0f, 1.0f); vibe_param_set(PAR_NOISE, p_noise); }
    if (e->id == VE_DATA) {
      sel_partial = (sel_partial + (d > 0 ? 1 : -1) + PARTIALS) % PARTIALS;
    }
  }
  if (e->type == VIBE_EV_BUTTON && e->down) {
    if (e->id == VB_HOME) help = !help;
    else if (e->id == VB_RETURN) { help = 0; page = 0; }
    else if (e->id == VB_F1) set_preset(0);
    else if (e->id == VB_F2) set_preset(1);
    else if (e->id == VB_F3) set_preset(2);
    else if (e->id == VB_F4) {
      for (int i = 0; i < PARTIALS; i++) {
        drawn_level[preset_idx][i] = PRESETS[preset_idx].level[i];
        drawn_ratio[preset_idx][i] = PRESETS[preset_idx].ratio[i];
      }
      for (int i = 0; i < BREAKPOINTS; i++) drawn_env[preset_idx][i] = PRESETS[preset_idx].env[i];
      slot_duration[preset_idx] = PRESETS[preset_idx].duration;
      slot_decay[preset_idx] = PRESETS[preset_idx].decay_power;
      slot_gain[preset_idx] = PRESETS[preset_idx].gain;
      gen_active[preset_idx] = 0;
      rebuild_effective();
    }
    else if (e->id == VB_F5 || e->id == VB_K3) lfo_on = !lfo_on;
    else if (e->id == VB_F6 || e->id == VB_K5) fx_on = !fx_on;
    else if (e->id == VB_K1) page = 0;
    else if (e->id == VB_K2) page = 1;
    else if (e->id == VB_K4) arp_on = !arp_on;
    else if (e->id == VB_K6 || e->id == VB_PLAY) seq_on = !seq_on;
    else if (e->id == VB_STOP) { seq_on = 0; arp_on = 0; }
    else if (e->id == VB_REC) seq_count = 0;
  }
  if (e->type == VIBE_EV_TOUCH &&
      (e->id == VIBE_TOUCH_DOWN || e->id == VIBE_TOUCH_MOVE)) {
    splash_done = 1;
    int x = VIBE_TOUCH_X(e), y = VIBE_TOUCH_Y(e);
    if (e->id == VIBE_TOUCH_DOWN && y >= 4 && y < 36 && x >= 318) generate_sound();
    else if (e->id == VIBE_TOUCH_DOWN && y >= 4 && y < 36 && x >= 244 && x < 312) mutate_sound();
    else if (y >= 40 && y < 68) {
      if (x < 160) set_preset(0);
      else if (x < 320) set_preset(1);
      else set_preset(2);
    } else grapher_touch(x, y);
  }
}

/* ---- draw ---- */
#define RED 0xFF2A1A
#define DARKRED 0x5A0F08
#define INK 0xF2E8E4
#define DIM 0x9A7A72
#define BG 0x120404

static void draw_splash(float t) {
  vg_clear(0x000000);
  if (t < 3.2f) {
    /* slogan scroll, LED style: dotted red text moving left */
    const char *s = "FORGET TECHNOLOGY, THINK MUSIC";
    int w = vg_text_width(s, VG_BIG);
    float p = t / 3.2f;
    int x = 480 - (int)(p * (float)(480 + w));
    vg_text(s, x, 130, VG_BIG, RED, VG_LEFT);
    for (int i = 0; i < 48; i++)
      for (int j = 0; j < 4; j++)
        vg_circle(10.0f + i * 10.0f, 110.0f + j * 34.0f, 1.6f, DARKRED);
  } else {
    vg_text("TECHNOS", 240, 70, VG_BIG, RED, VG_CENTER);
    vg_text("ACXEL-1", 240, 100, VG_BIG, RED, VG_CENTER);
    for (int i = 0; i < PARTIALS; i++) {
      float lv = eff_level[i];
      float h = 8.0f + 90.0f * (lv > 1.0f ? 1.0f : lv);
      int x = GX + i * GW / PARTIALS;
      vg_rect(x + 2, 250 - (int)h, GW / PARTIALS - 4, (int)h, RED);
    }
  }
}

void vibe_on_draw(uint16_t *fb) {
  vg_begin(fb);
  if (help) { vg_controls("TECHNOS ACXEL-1", HELP, 13); return; }
  if (!splash_done) {
    float t = (float)(audio_frames - splash_start) / sr;
    if (t >= 4.0f) splash_done = 1;
    else { draw_splash(t); return; }
  }
  vg_clear(BG);
  vg_text("TECHNOS ACXEL-1", 12, 8, VG_BIG, RED, VG_LEFT);
  /* GENERATE and MUTATE, tappable, pads 4 and 5 do the same */
  vg_round(244, 5, 68, 30, 6, 0x2A0E0A);
  vg_frame(244, 5, 68, 30, 1, 0xFFB03A);
  vg_text("MUTATE", 278, 12, VG_SMALL, 0xFFB03A, VG_CENTER);
  vg_round(318, 5, 152, 30, 6, 0xFFB03A);
  vg_text("GENERATE", 394, 10, VG_MED, 0x000000, VG_CENTER);
  /* preset tabs, tappable */
  for (int i = 0; i < 3; i++) {
    int x = 10 + i * 156;
    vg_round(x, 41, 148, 26, 5, i == preset_idx ? RED : 0x2A0E0A);
    if (gen_active[i]) {
      char label[16], num[8];
      const char *ns = vg_itoa(gen_seed_slot[i], num);
      int li = 0;
      label[li++] = 'G'; label[li++] = 'E'; label[li++] = 'N'; label[li++] = ' ';
      while (*ns && li < 14) label[li++] = *ns++;
      label[li] = 0;
      vg_text(label, x + 74, 46, VG_MED,
              i == preset_idx ? 0x000000 : 0xFFB03A, VG_CENTER);
    } else {
      vg_text(PRESETS[i].name, x + 74, 46, VG_MED,
              i == preset_idx ? 0x000000 : DIM, VG_CENTER);
    }
  }
  /* the Grapher */
  vg_frame(GX - 4, GY - 4, GW + 8, GH + 8, 1, DARKRED);
  if (page == 0) {
    for (int i = 0; i < PARTIALS; i++) {
      float lv = eff_level[i];
      float vis = lv > 1.0f ? 1.0f : vd_sqrt(lv);
      int h = (int)(vis * GH);
      int x = GX + i * GW / PARTIALS;
      int bw = GW / PARTIALS - 3;
      /* LED dots */
      for (int y = GY + GH - 6; y > GY + GH - h; y -= 9)
        vg_circle((float)(x + bw / 2), (float)y, 3.0f,
                  i == sel_partial ? 0xFFB03A : RED);
      if (h < 4) vg_circle((float)(x + bw / 2), (float)(GY + GH - 4), 2.0f, DARKRED);
    }
    char buf[16];
    vg_text("PARTIAL", GX, GY + GH + 8, VG_SMALL, DIM, VG_LEFT);
    vg_text(vg_itoa(sel_partial + 1, buf), GX + 62, GY + GH + 8, VG_SMALL, INK, VG_LEFT);
    vg_text("draw the spectrum", 468, GY + GH + 8, VG_SMALL, DIM, VG_RIGHT);
  } else {
    for (int i = 0; i < BREAKPOINTS - 1; i++) {
      float x0 = GX + (float)i * GW / (BREAKPOINTS - 1);
      float x1 = GX + (float)(i + 1) * GW / (BREAKPOINTS - 1);
      float y0 = GY + GH - eff_env[i] * GH;
      float y1 = GY + GH - eff_env[i + 1] * GH;
      vg_line(x0, y0, x1, y1, 3.0f, RED);
      vg_circle(x0, y0, 5.0f, 0xFFB03A);
    }
    vg_text("draw the envelope", 468, GY + GH + 8, VG_SMALL, DIM, VG_RIGHT);
  }
  /* four values */
  static const char *const NAMES[4] = { "COLOR", "TIME", "MORPH", "NOISE" };
  float vals[4];
  vals[0] = (p_color + 1.0f) * 0.5f;
  vals[1] = (p_time + 2.0f) * 0.25f;
  vals[2] = p_morph;
  vals[3] = p_noise;
  vf_begin();
  vf_button(10, 318, 5, 152, 30);
  vf_button(11, 244, 5, 68, 30);
  for (int i = 0; i < 4; i++) {
    int x = 10 + i * 118;
    vg_text(NAMES[i], x + 55, 252, VG_SMALL, DIM, VG_CENTER);
    vg_round(x, 270, 110, 8, 4, 0x2A0E0A);
    vg_round(x, 270, (int)(110.0f * vals[i]), 8, 4, RED);
    vf_encoder(VE_1 + i, x, 246, 110, 38);
    vibe_led_ring(VE_1 + i, vals[i], i < 2);
  }
  vf_end(0xFFB03A);
  /* soft key captions */
  static const char *const SOFT[6] = { "BELL", "VOICE", "POND", "RESET", "LFO", "FX" };
  for (int i = 0; i < 6; i++) {
    int on = (i < 3 && i == preset_idx) || (i == 4 && lfo_on) || (i == 5 && fx_on);
    vg_text(SOFT[i], 40 + i * 80, 292, VG_BOLD, on ? RED : DIM, VG_CENTER);
  }
}
