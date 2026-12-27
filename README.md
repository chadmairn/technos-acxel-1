# Technos Acxel-1

Additive resynthesizer firmware project for the M-VAVE FM-1, inspired by the Technos Acxel (1987), not affiliated. Inspired-by name with not-affiliated note, Chad decision Dec 26.

Status, 2026-12-27: FM-1 firmware 0.1.3 installed and tested by Chad on real hardware, verdict pretty awesome. Firmware 0.1.4 adds GENERATE (hold SEL on the main page about a second for a seeded musical random spectrum and envelope, GEN plus seed as its name, SAVE keeps it, PRESET resets), host simulator tests pass, installer updated at the unlisted page, Chad flashes it himself. Native Vibe port built and vibe-check passed, entering the VIBE Box Challenge Dec 27. GitHub push and hub submission are Chad steps Dec 27. Test sheet: TEST-ON-FM1.md, Vibe steps: vibe/TOMORROW.md.

## What exists

- `src/acxel_engine.c/.h`: 4 voices, 32 sine partials per voice, harmonic or inharmonic ratios, 16-breakpoint amplitude envelope, higher partials decay faster, COLOR spectral tilt, TIME envelope stretch with pitch held. Factory partial sets: Bell, Voice Ah, Pond drop (hand-drawn sketches, not FFT analyses).
- `src/boot_splash.c/.h`: red LED-grid boot splash scrolling "Forget Technology, think music", then 32 spectrum bars under a TECHNOS / ACXEL-1 LED title. 4.0 seconds (3.2 s scroll, 0.8 s bars), skippable, toggleable, draws only, never blocks audio.
- `src/render_demos.c`: renders demo WAVs and measures render CPU at 1 and 4 voices.
- `src/splash_test.c`: renders splash frames as PPM.
- `demos/`: rendered WAVs and splash frames from session one.
- `fm1-base/`: clone of https://github.com/charlesvestal/fm1-base at commit `8d8f4a440b3cad89f0d3b042370120e934e446cb`, submodule felucca-bsp at `5e54988edf17cb2c189de1c1abbfcbbc92541824`. Pinned.
- `app/`: the Acxel-1 fm1-base app. `companion/`: Grapher companion placeholder.

## Build and run

Host simulator (needs python3 with Pillow and a C compiler):

```sh
cd fm1-base && python3 tools/build.py ../app --host && cd ..
app/build/host/acxel1_host app/tests/basic.txt demos/app
```

That renders splash frames, spectrum screenshot and demo WAVs into `demos/app/`.
Standalone core demos: `make demos`. Browser emulator (`--web`) needs Zig. Device build: `cd fm1-base && sh tools/setup_toolchain.sh --only jieli,ac79-sdk && python3 tools/build.py ../app`.

## Next steps

1. Chad listens to demos and judges timbre.
2. Optimize engine for JieLi chip: sine table lookup, COLOR tilt and decay at control rate instead of per sample.
3. Browser emulator build so Chad can play it.
4. No flashing without Chad's explicit approval, stock patterns recorded, flash chip checked, V15 return ready.

License: MPL-2.0, matching fm1-base.
