/* Render Acxel-1 demo WAVs and measure render CPU.
   Usage: render_demos <output_dir> */
#define _POSIX_C_SOURCE 199309L
#include "acxel_engine.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>

#define SR 44100

static void write_wav(const char *path, const float *samples, int frames) {
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(1); }
    int data_bytes = frames * 2;
    fwrite("RIFF", 1, 4, f);
    int riff = 36 + data_bytes; fwrite(&riff, 4, 1, f);
    fwrite("WAVEfmt ", 1, 8, f);
    int fmt = 16; fwrite(&fmt, 4, 1, f);
    short audio_fmt = 1, channels = 1; fwrite(&audio_fmt, 2, 1, f); fwrite(&channels, 2, 1, f);
    int sr = SR; fwrite(&sr, 4, 1, f);
    int byte_rate = SR * 2; fwrite(&byte_rate, 4, 1, f);
    short block = 2, bits = 16; fwrite(&block, 2, 1, f); fwrite(&bits, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&data_bytes, 4, 1, f);
    for (int i = 0; i < frames; i++) {
        float s = samples[i];
        if (s > 1.0f) s = 1.0f;
        if (s < -1.0f) s = -1.0f;
        short v = (short)(s * 32767.0f);
        fwrite(&v, 2, 1, f);
    }
    fclose(f);
}

static float *render_notes(const AcxelPreset *preset, const float *freqs, int nfreqs,
                           float color, float time_stretch, float seconds, int *out_frames) {
    int frames = (int)(seconds * SR);
    float *buf = calloc(frames, sizeof(float));
    AcxelEngine e;
    acxel_init(&e, SR);
    e.color = color;
    e.time_stretch = time_stretch;
    /* Stagger notes 0.9s apart so each pitch is audible. */
    for (int i = 0; i < nfreqs; i++) {
        int start = (int)(i * 0.9f * SR);
        if (start >= frames) break;
        acxel_note_on(&e, preset, freqs[i], 0.9f);
        int chunk = frames - start;
        float *tmp = calloc(chunk, sizeof(float));
        acxel_render(&e, tmp, chunk);
        for (int n = 0; n < chunk; n++) buf[start + n] += tmp[n];
        free(tmp);
        acxel_note_off_all(&e);
    }
    *out_frames = frames;
    return buf;
}

static double bench(int voices, const AcxelPreset *preset) {
    AcxelEngine e;
    acxel_init(&e, SR);
    float freqs[4] = {220.0f, 261.63f, 329.63f, 392.0f};
    for (int i = 0; i < voices; i++) acxel_note_on(&e, preset, freqs[i], 0.9f);
    int frames = SR * 4;
    float *buf = malloc(frames * sizeof(float));
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    acxel_render(&e, buf, frames);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    free(buf);
    return (t1.tv_sec - t0.tv_sec) + (t1.tv_nsec - t0.tv_nsec) / 1e9;
}

int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : "demos";
    char path[512];
    int frames;
    float pitches[3] = {220.0f, 329.63f, 440.0f};

    const AcxelPreset *presets[3] = {&acxel_preset_bell, &acxel_preset_voice_ah, &acxel_preset_pond_drop};
    const char *names[3] = {"bell", "voice-ah", "pond-drop"};
    for (int i = 0; i < 3; i++) {
        float *buf = render_notes(presets[i], pitches, 3, 0.0f, 1.0f, 6.0f, &frames);
        snprintf(path, sizeof(path), "%s/%s.wav", dir, names[i]);
        write_wav(path, buf, frames);
        printf("wrote %s\n", path);
        free(buf);
    }
    /* COLOR sweep: bell at 220, dark then neutral then bright. */
    {
        float one[1] = {220.0f};
        float colors[3] = {-1.0f, 0.0f, 1.0f};
        int total = SR * 9;
        float *buf = calloc(total, sizeof(float));
        for (int i = 0; i < 3; i++) {
            float *part = render_notes(&acxel_preset_bell, one, 1, colors[i], 1.0f, 3.0f, &frames);
            memcpy(buf + i * SR * 3, part, SR * 3 * sizeof(float));
            free(part);
        }
        snprintf(path, sizeof(path), "%s/bell-color-sweep.wav", dir);
        write_wav(path, buf, total);
        printf("wrote %s\n", path);
        free(buf);
    }
    /* TIME stretch: pond drop at 440, fast then slow, pitch held. */
    {
        float one[1] = {440.0f};
        float *fast = render_notes(&acxel_preset_pond_drop, one, 1, 0.0f, 0.35f, 2.0f, &frames);
        float *slow = render_notes(&acxel_preset_pond_drop, one, 1, 0.0f, 3.0f, 5.0f, &frames);
        int total = SR * 7;
        float *buf = calloc(total, sizeof(float));
        memcpy(buf, fast, SR * 2 * sizeof(float));
        memcpy(buf + SR * 2, slow, SR * 5 * sizeof(float));
        snprintf(path, sizeof(path), "%s/pond-drop-time-stretch.wav", dir);
        write_wav(path, buf, total);
        printf("wrote %s\n", path);
        free(fast); free(slow); free(buf);
    }
    /* Four-voice chord, 128 oscillators. */
    {
        float chord[4] = {220.0f, 261.63f, 329.63f, 392.0f};
        int total = SR * 5;
        float *buf = calloc(total, sizeof(float));
        AcxelEngine e; acxel_init(&e, SR);
        for (int i = 0; i < 4; i++) acxel_note_on(&e, &acxel_preset_voice_ah, chord[i], 0.8f);
        acxel_render(&e, buf, total);
        snprintf(path, sizeof(path), "%s/voice-ah-chord-4voice.wav", dir);
        write_wav(path, buf, total);
        printf("wrote %s\n", path);
        free(buf);
    }

    double t1 = bench(1, &acxel_preset_bell);
    double t4 = bench(4, &acxel_preset_bell);
    printf("BENCH 1 voice 32 partials: %.3f s CPU for 4.0 s audio (%.1f%% of realtime, host)\n",
           t1, t1 / 4.0 * 100.0);
    printf("BENCH 4 voices 128 oscillators: %.3f s CPU for 4.0 s audio (%.1f%% of realtime, host)\n",
           t4, t4 / 4.0 * 100.0);
    return 0;
}
