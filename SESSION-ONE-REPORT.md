# Technos Acxel-1 firmware, session one report

Date: 2026-12-26. Simulator only. No flashing, no device build install, no GitHub publish, no public links, Chad's Linux box and FM-1 hardware untouched.

## Blocker, honestly stated

fm1-base was cloned recursive from https://github.com/charlesvestal/fm1-base and pinned:

- fm1-base commit: `8d8f4a440b3cad89f0d3b042370120e934e446cb`
- felucca-bsp submodule: `5e54988edf17cb2c189de1c1abbfcbbc92541824`

The cloned content then failed an execution-risk check in this environment, with an explicit instruction not to build, run, or process it without user approval. So the unmodified template host simulator was NOT built, and no fm1-base code was copied or adapted. That step needs Chad's plain go-ahead to proceed with that third-party code.

Work continued by other means: a clean standalone additive engine core was written from scratch in `src/`, shaped to port into an fm1-base app once approval lands. Toolchain on host verified before the block: gcc, Python 3, Pillow 10.2.0 all present.

## What was built

- `src/acxel_engine.c/.h`
  - 4 voices, 32 sine partials per voice, 128 oscillators max.
  - Harmonic ratios, inharmonic ratios for Bell and Pond drop.
  - 16-breakpoint amplitude envelope over normalized time.
  - Higher partials decay faster, per-preset decay power.
  - COLOR spectral tilt, -1 dark to +1 bright, gain scales with partial index.
  - TIME envelope stretch 0.25x to 4x design range, pitch held independent.
  - Skips near-zero partials and partials above 0.45 x sample rate.
  - Factory sets: Bell, Voice Ah (formant bumps), Pond drop. Hand-drawn sketches like the web prototype, not FFT analyses.
- `src/boot_splash.c/.h`
  - Red LED-grid scroll: "FORGET TECHNOLOGY, THINK MUSIC", then 32 spectrum bars.
  - 1.6 seconds total, skippable flag, settings toggle, procedural drawing into RGB565 framebuffer, never blocks audio. Sound first.
- `src/render_demos.c`, `src/splash_test.c`, `Makefile`, `README.md`.

## Exact commands run

```sh
git clone --recursive https://github.com/charlesvestal/fm1-base fm1-base
gcc -O2 -Wall -Wextra -std=c11 -o /tmp/render_demos src/render_demos.c src/acxel_engine.c -lm
gcc -O2 -Wall -Wextra -std=c11 -o /tmp/splash_test src/splash_test.c src/boot_splash.c src/acxel_engine.c -lm
/tmp/render_demos demos
/tmp/splash_test demos
```

Equivalent for Chad: `make demos` in this folder.

## Demos rendered, in demos/

- `bell.wav` 6.0s, peak 0.561: Bell at 220, 329.63, 440 Hz.
- `voice-ah.wav` 6.0s, peak 0.501: Voice Ah at same pitches.
- `pond-drop.wav` 6.0s, peak 0.387: Pond drop at same pitches.
- `bell-color-sweep.wav` 9.0s, peak 0.902: Bell 220 Hz at COLOR -1, 0, +1.
- `pond-drop-time-stretch.wav` 7.0s, peak 0.391: Pond drop 440 Hz fast 0.35x then slow 3x, pitch held.
- `voice-ah-chord-4voice.wav` 5.0s, peak 0.613: four-voice chord, 128 oscillators.
- `boot-splash-350ms.png`, `boot-splash-700ms.png`, `boot-splash-1400ms.png`: splash frames, text scroll readable at 700ms ("THINK MUS..." mid-scroll), spectrum bars at 1400ms. PPM originals alongside.

Levels measured with Python wave module after two gain fixes. No clipping in final renders. Timbre not yet judged by Chad's ears, that is the next gate.

## CPU numbers, host

Naive implementation, sinf plus powf plus expf per partial per sample, gcc -O2, this VM:

- 1 voice, 32 partials: about 0.19 s CPU for 4.0 s audio, about 4.8% of realtime.
- 4 voices, 128 oscillators: about 0.72 to 0.79 s CPU for 4.0 s audio, about 18 to 20% of realtime.

Interpretation: on host this is comfortable. The JieLi AC791N in the FM-1 is far slower than this VM, so host numbers do not prove device viability. They do show the algorithm shape is sane: cost scales linearly with voices, no blowups. Device port must optimize before judging: sine table lookup instead of sinf, COLOR tilt and decay precomputed at control rate instead of powf/expf per sample, envelope at control rate. Those three changes remove nearly all transcendental math from the inner loop. With them, 32 partials x 4 voices looks plausible; without them, likely too heavy. Fallback stands: 24 partials or 3 voices, decided by measurement on hardware or emulator profiling, not hope.

## Verified

- Engine compiles clean with -Wall -Wextra, no warnings.
- All six WAVs render, correct durations, no clipping, peaks above.
- Splash draws, scrolls, spectrum phase works, skip and disable flags return inactive as designed.
- CPU bench runs at 1 and 4 voices.

## Not verified

- fm1-base template host simulator: not built, blocked as above.
- Engine inside fm1-base app structure, screen, keys, encoders, MIDI: not done.
- Browser emulator: not built, needs fm1-base plus Emscripten.
- Device CPU on JieLi chip: unknown until port and profile.
- Sound quality by ear: awaiting Chad listening to demos.
- Boot splash on real FM-1 screen: frames are 240x240 assumed from spec notes, confirm against template once unblocked.

## Next step needing Chad

Approve proceeding with the cloned fm1-base code so the template host simulator can be built and the engine ported in. Until then, listen to demos/ and judge Bell, Voice Ah, and Pond drop.

## Update, approval landed, fm1-base integration done

Chad approved building with fm1-base code 2026-12-26. Exact commands:

```sh
cd fm1-base && python3 tools/build.py template --host
template/build/host/template_host template/tests/basic.txt template/build/host
python3 tools/build.py ../app --host
cd .. && app/build/host/acxel1_host app/tests/basic.txt demos/app
```

- Unmodified template: host build OK, basic.txt passed, WAVs and screenshots produced, render 0.0% realtime host CPU.
- Acxel-1 app in `app/`, based on template: engine and splash as o2 units, PRESET picks Bell/Voice Ah/Pond drop, K1 COLOR, K2 TIME, OCT shifts, GLO toggles splash, SAVE stores settings, keys and USB MIDI play, mod wheel sweeps COLOR.
- Animated boot splash on the device screen itself: red LED-grid scroll "FORGET TECHNOLOGY, THINK MUSIC" then 32 spectrum bars, 1.6 s, drawn every frame in 60-row strips, skippable by key/button/encoder, toggleable via GLO and saved, audio render never waits on it. Simulator screenshots at 200/500/900/1400 ms in `demos/app/`, all four frames differ by hash, scroll text readable mid-scroll at 500 ms, spectrum phase at 1400 ms.
- App test passed: splash_done, note 60 from key and MIDI, peaks -20.5 dBFS, preset/color/time changes, splash toggle off, save, reboot keeps preset and splash setting. Render 2.4% of realtime host CPU over 5.5 s simulated.
- Browser emulator: `--web` needs Zig, not installed here, not installed per session scope. Blocker recorded, not attempted further.
- Repo-ready: `app/` firmware, `companion/` placeholder, README, LICENSE (MPL-2.0), .gitignore. Not published, not flashed, no device install, box and hardware untouched.

Still not verified: device CPU on JieLi chip, real FM-1 screen, browser emulator, timbre by Chad's ears.

## Update, device build done, test prep ready (2026-12-26)

Chad wants to test on the real FM-1 and iPad before any GitHub push. Nothing flashed, nothing published.

- Toolchain: `tools/setup_toolchain.sh --only jieli,ac79-sdk` fetched the pinned JieLi Linux toolchain and the three AC79 SDK files into `fm1-base/.toolchain/` (163 MB), hash-checked against `tools/toolchain.lock`. No Chad credentials needed.
- First device build failed on three porting issues, all fixed in `app/`: libm/string headers do not exist on device (engine now uses fm1-base `fastmath.h` fm_sinf/fm_powf/fm_expf/fm_fabsf, manual memset/strlen), and a variable named `splash` clashed with fm1-base's boot splash function (renamed `boot_splash_state`). Host simulator retested after the fixes: basic.txt passes, render 3.5% realtime host CPU.
- Device build: `cd fm1-base && python3 tools/build.py ../app` (default target is the device; there is no --device flag). Package `app/build/acxel1.fwsc`, 616,895 bytes, identity FM-1_8700, update loader ota.bin 13,739 bytes included, app image 91,508 bytes, RAM .data+.bss 29,500 of 98,304, pool 73,816 of 344,064. SHA-256 7fa688614037bfb4d75b99781310ef9649aaaff7dcc208c786ec0cf106229f9e. Build checks passed: ram_text, no soft-double, register access clean.
- Both flash chips accepted: fm1-base `device/fm1_flash_ok.h` accepts Puya P25Q80 0x856014 and UC25HQ80 0xB36014, loader and rescue included. Generated `app/build/firmware.json` lists flash ["856014", "B36014"], name Technos Acxel-1 (title added to fm1.toml), screenshot docs/img/screen-spectrum.png copied to repo root docs/img/.
- iPad companion verified live by fetch 2026-12-26: https://spc-ilab.xyz/mini-acxel/ loads, Grapher, WAV dropdown, sample excerpts, touch keys, no Web MIDI in Safari noted on page.
- Chad test sheet: `TEST-ON-FM1.md` (chip check via hub Connect, V15 return ready, install only on Chad's go, FM-1 checklist, rescue path, return to stock, iPad checklist). No em dashes.

Verified: device package builds and passes build checks, host test still passes, companion page loads.
Not verified: package on real hardware, device CPU headroom in performance, real screen colors, USB MIDI from KeyStep/Ableton, iPad touch feel, timbre by Chad's ears. Flash remains Chad's explicit call.

## Update, 0.1.1 noise fix (2026-12-26 evening)

0.1.0 installed on Chad's real FM-1 via unlisted installer, splash and Bell/Voice Ah/Pond confirmed by video. Verdict: pretty good, noise riding with notes, quiet floor about -50 dB in phone video, so not hiss. Likely causes in code: powf/expf/sinf per partial per sample (chip load, buffer crackle risk), hard clipping at full MASTER, abrupt partial cutoff at 0.45*sr, unsmoothed COLOR/envelope steps.

Fixes in app/acxel_engine.c and app/app.c: partial amps at control rate every 32 samples with per-sample one-pole smoothing, phase increments and Nyquist fade factors precomputed at note on (cosine fade 0.32 to 0.45 sr), COLOR/TIME one-pole smoothed about 30 ms, envelope smoothstep breakpoints plus smoothing, 3 ms note fade-in, 25 ms release fade, engine soft limit 0.9*tanh, app gain 8.3M to 7.2M with soft ceiling. Host render 2.4% to 0.8% of realtime, basic.txt passes. Before/after WAVs in demos/before-0.1.0 and demos/after-0.1.1 (Bell high, Voice Ah, Pond, COLOR jump mid-note): peaks and band energies nearly unchanged, top band 2 to 4 dB lower, levels preserved.

Release 0.1.1 built, identity FM-1_87000101, package 616,895 bytes, SHA-256 f933be51b2c63ad788244edf2dec87a189d1ddb35033bb251b154f0752bb06f8. Installer updated locally and deployed to unlisted https://spc-ilab.xyz/acxel-install/, live index and package fetched, hash matches. Chad presses Install himself, not flashed from here. Noise verdict on hardware pending Chad's ears.

## Update, 0.1.2 full title and slower splash (2026-12-26 evening)

Chad feedback: firmware title read as just Acxel, splash slogan scrolled too fast. Changes on top of 0.1.1: APP_NAME "TECHNOS ACXEL-1" (platform boot, crash, safe-mode screens; big-font width 233 of 240 px), main header "TECHNOS ACXEL-1" in FONT_B beside preset name (fits, verified in simulator screenshot), usb_product "Technos Acxel-1", installer page title/heading/status all Technos Acxel-1 (status reads "Technos Acxel-1 0.1.2"), firmware.json name already Technos Acxel-1. fm1.toml name stays ACXEL1 as the package id, title carries the display name. Splash 1.6 s to 3.0 s: scroll 2.2 s (was 1.0 s), then 0.8 s spectrum bars under a two-line LED "TECHNOS / ACXEL-1" title (new A, D, X, dash, 1 glyphs). Skippable, GLO toggle, SAVE persistence, audio unblocked, all unchanged. Screen cleared on splash exit so no LED dots linger in strip gaps. src/ splash copy synced.

Verified: host build and basic.txt pass (splash_done after 3.2 s, keys, MIDI, presets, COLOR, TIME, splash toggle off, save, reboot persistence), render 0.6 to 0.7% realtime host CPU. Simulator frames demos/app-0.1.2/splash-400ms/1100ms/1800ms/2600ms.png all differ, slogan readable mid-scroll at 1100 ms ("...HNOLOGY, T..."), title plus bars at 2600 ms, spectrum.png header shows full title beside BELL. Release 0.1.2 built, identity FM-1_87000102, package 616,895 bytes, SHA-256 2970fc2c065e5d0407eed9eabe597add37bbdeec593176da09851e4aa8797346, all build checks passed. Installer deployed to unlisted https://spc-ilab.xyz/acxel-install/ (index and firmware/acxel1-0.1.2.fwsc via scp to chad-box, site index untouched, not linked anywhere), live page fetched with title "Install · Technos Acxel-1", server package hash matches local build, server index meta version 0.1.2 product FM-1_87000102. Old 0.1.1 package left on server unlinked as rollback. Chad's FM-1 not flashed from here; he presses Install himself. Hardware verdict on readability and title pending his eyes.

## Update, 0.1.3 splash, chord crackle, every control mapped (2026-12-26 evening)

Chad on 0.1.2 hardware: single notes great, 4-note chords noisy/crackly, slogan still a little fast, dead controls FX ARP SEQ SEL ENV LFO EDIT ALGORITHM KNOB3 KNOB4, GLO only splash toggle.

Splash: 3.0 s to 4.0 s (scroll 3.2 s, bars/title 0.8 s), skippable, audio unblocked, src/ copy synced. GLO is now a settings page (splash, brightness via plat_backlight with fm1.toml backlight = true, MIDI channel omni/1-16, master tune cents; KNOB3 pick, KNOB4 change, GLO press cycles items and exits, SAVE persists; 0.1.2 settings migrate, new fields default).

Chord crackle: profiled by reading the loop and host measurement. Old inner loop: polynomial fm_sinf plus amp smoothing plus two branches per partial per voice per sample (128 sines/sample in a chord), powf/expf per partial per voice every 32 samples, chord sum slamming the tanh limiter, second tanh in app_render. Fixes in app/acxel_engine.c: 1024-entry sine table with linear interpolation, uint32 phase accumulators (branchless wrap), per-voice render list of audible partials rebuilt at control rate, amp/env/fade/gain as per-sample linear ramps, COLOR tilt cached across voices and rebuilt only while COLOR moves, decay one expf per voice per block then iterative multiplies, active-voice gain 1/sqrt(n) smoothed (1 voice unchanged), app-level tanh removed (engine limiter kept, clamp as safety). Host render on the same chord script 2.2% to 0.5% of realtime; controls script 0.3%. WAV measurements (Bell, host, demos/app-0.1.3/): single note peak 0.0783, RMS 0.0176, identical before and after; 4-note chord before peak 0.1519 RMS 0.0338, after peak 0.0952 (-20.4 dBFS) RMS 0.0172, zero clipped samples either way. FX chorus WAV peak 0.0835, LFO 0.0916, ARP and SEQ 0.0619, all no clipping. Chorus is one modulated delay read a sample, LFO vibrato scales increments at control rate, noise is xorshift plus one-pole: no feature needed simplifying for CPU, but device CPU headroom is still only proven by Chad playing chords on hardware.

Controls, all mapped with a screen page and value each: EDIT cycles Amplitude/Integer/Beating (KNOB3 partial, KNOB4 value, all three fully working, sounding voices refresh phase increments on ratio/beating edits), SEL partial highlight plus KNOB4 level, ENV 16-point curve KNOB3 point KNOB4 level, LFO toggle vibrato+tremolo KNOB3 rate KNOB4 depth, FX toggle chorus KNOB3 mix KNOB4 rate, ARP held notes up KNOB3 tempo KNOB4 gate, SEQ last 16 played notes loop KNOB3 tempo KNOB4 gate (PLAY duplicates SEQ, REC toggles remembering), ALGORITHM cycles morph pairs Bell to Voice to Pond to Bell KNOB3 morph, default page KNOB3 MORPH KNOB4 residual noise, SELECT picks partial/item/point, GLO settings as above. Edits, morph, FX/LFO/ARP/SEQ settings persist via SAVE in the extended settings struct. PRESET or ALGORITHM pair change resets edits, stated in the test sheet.

Verified: host build clean, app/tests/basic.txt passes (splash timing, keys, MIDI, presets, COLOR/TIME/MORPH/NOISE, GLO splash off, save, reboot persistence), new app/tests/controls.txt passes every control expectation including backlight level 12 at 75 percent and reboot persistence of splash/brightness/MIDI channel/tune. Page screenshots in demos/app-0.1.3/ (play, edit x3, sel, env, lfo, fx, arp, seq, algorithm, glo, splash frames), inspected visually, readable. Release 0.1.3 built, identity FM-1_87000103, package 616,895 bytes, SHA-256 e651e024c2ac95be3ccfdadde3053ccc73a810796dd6db16407c46d11bdfe6bb, RAM .data+.bss 46,668 of 98,304, all build checks passed. Installer deployed to unlisted https://spc-ilab.xyz/acxel-install/ (index meta 0.1.3/FM-1_87000103 plus firmware/acxel1-0.1.3.fwsc via scp to chad-box, site index untouched, 0.1.1 and 0.1.2 packages left as rollback), live page fetched with title "Install · Technos Acxel-1", server package hash matches local build. make_site.py could not regenerate the page (needs web emulator/Zig), so the existing installer page meta line was updated in place, same shape as prior releases, boot null so still no m-bootloader option.

Not verified: anything on real hardware. Chord crackle verdict, splash readability at 4.0 s, brightness steps, and every new control under Chad's fingers wait for his install. Nothing flashed from here, no GitHub, no Firmware Hub.
