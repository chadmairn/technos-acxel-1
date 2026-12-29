# Test Technos Acxel-1 on the FM-1 and iPad

Prepared 2026-12-26. Nothing is flashed yet. Chad calls the flash. GitHub waits until this test passes.

Package ready: `app/build/acxel1-0.1.0.fwsc`, version 0.1.0, 616,895 bytes, identity FM-1_87000100, update loader included, both flash chips accepted (Puya P25Q80 0x856014 and UC25HQ80 0xB36014).
SHA-256: 85da66418611bf1aa2283f3a526de24964fe0b5cb490c6462ee4fb1ab853f3ec
Installer deployed 2026-12-26 to the unlisted page https://spc-ilab.xyz/acxel-install/ with Chad's approval. Not linked from the site index.

## Before anything: chip check and stock return

1. On the Alienware, Windows side, open Chrome or Edge.
2. Plug the FM-1 into the Alienware with a USB-C cable. Turn the FM-1 on.
3. Open The Firmware Hub in the browser: https://thefirmwarehub.com/ and press Connect FM-1. Allow MIDI when the browser asks.
4. Read what it says about your flash chip. Write it down or photograph it for Merlin: Puya P25Q80 (856014) is the older chip, UC25HQ80 (B36014) is the newer one. Our package accepts both, so either answer is fine. We check so we know, not because one blocks us.
5. Confirm the hub page shows the way back: the Back to official V15 section. That is the stock return, ready before we start. Do not press it yet.
6. Stock patterns: Chad said 2026-12-25 the 9/8 pattern can be deleted, it is easy to remake. If anything else on the FM-1 matters, say so before installing, because installing replaces the stock firmware and its saved data.
7. Charge check: FM-1 battery healthy or plugged in. Never unplug USB while it writes.

## Install, only when Chad says go

Route chosen by Chad 2026-12-26: unlisted web installer at https://spc-ilab.xyz/acxel-install/ in Chrome on the Alienware. Page title "Install · Technos Acxel-1", heading "Install Technos Acxel-1", status line reads "Technos Acxel-1 0.1.4" once the package loads, then the Install button enables. No m-bootloader option is offered on this page, on purpose.

1. FM-1 on, USB-C connected directly to the Alienware, other programs using the FM-1 MIDI port closed (Ableton, hub tab can stay but do not press anything there).
2. Open https://spc-ilab.xyz/acxel-install/ in Chrome. Allow MIDI (SysEx) when Chrome asks.
3. Wait for the status line "Technos Acxel-1 0.1.4" and the Install button to enable. Press Install once.
4. A confirm dialog appears. Tick the backup checkbox to enable its Install button, then press Install in the dialog. Cancel stops everything, nothing written.
5. Watch the progress bar. It takes about a minute. Hands off the cable, do not unplug USB while writing.
6. The FM-1 restarts by itself. First screen should be the red LED scroll: FORGET TECHNOLOGY, THINK MUSIC, then spectrum bars. Page status should end at "Done".
7. If it stops midway: replug USB and press Install again on the same page, it resumes. If the FM-1 is not found: data cable, close other MIDI apps and tabs, allow MIDI in Chrome site settings, press Install again.

## FM-1 test checklist

Tick each one, note anything odd in plain words, photograph the screen if it looks wrong.

- [ ] Boot splash scrolls, text readable, spectrum bars follow, total about 4.0 seconds (0.1.3).
- [ ] Press any key during the splash: it skips straight to the playing screen, sound works immediately.
- [ ] GLO opens settings. KNOB 4 left turns splash off, SAVE, power off and on: no splash. GLO plus KNOB 4 right turns it back on.
- [ ] PRESET picks Bell, Voice Ah, Pond drop. Each sounds like itself, no clicks, no distortion at normal MASTER.
- [ ] Keys play, low to high, OCT- and OCT+ shift. Hold a 4-note chord: all four voices sound, no crackle (the 0.1.3 test).
- [ ] K1 COLOR: turn while holding a Bell note, dark to bright sweep is obvious.
- [ ] K2 TIME: Pond drop short and long, pitch stays put while duration changes.
- [ ] USB MIDI: KeyStep or Ableton on the Alienware plays the FM-1 over USB. Mod wheel sweeps COLOR.
- [ ] SAVE, then power off and on: preset and splash setting remembered.
- [ ] Play for five minutes. No freezes, no restarts, screen stays red and readable, colors not washed out.
- [ ] Sound judgment: does Bell sing? Does Voice Ah read as a voice? Is Pond drop a drop? Chad's ears are the gate.

## If anything goes wrong

1. No sound: MASTER up first. The voice plays while a key is held.
2. Installer cannot find the FM-1: Chrome or Edge only, allow MIDI, close other programs using the port, try another USB cable.
3. FM-1 does not start after install: it enters SAFE MODE after two failed starts. No sound, but USB works, so the web installer can still reach it. Press PLAY to try starting again, or install again, or put stock back from the same page.
4. Update mode by hand: hold REC while switching on. Without m-bootloader that is the chip's own update mode and only the rescue tool reaches it. Stop and ask Merlin before this step.
5. Nothing here bricks the FM-1 in normal use: the bootloader is never overwritten, and stock V15 can always go back.

## Return to stock

1. Chrome or Edge, FM-1 connected by USB, on.
2. The Firmware Hub, Connect FM-1, Back to official V15 section, install.
3. FM-1 restarts into stock. Confirm keys, presets, and speaker work.
4. Tell Merlin it is back, and what the test verdict was.

## iPad test, companion prototype

Page checked live 2026-12-26: https://spc-ilab.xyz/mini-acxel/ loads, title Technos Acxel-1, Grapher, WAV dropdown, and sample buttons present. Open it in Safari on the iPad. Note: Safari has no Web MIDI, so touch keys are the instrument on iPad. That is expected, not a bug.

- [ ] Page loads, red Grapher visible, tap a key to wake the engine, sound comes out.
- [ ] Draw on the Grapher spectrum with a finger: partial bars follow, sound changes while a key is held.
- [ ] Draw the 16-point envelope: attack and decay shape the note.
- [ ] TIME slider stretches the sound, pitch stays. COLOR slider darkens and brightens. MORPH melts A into B.
- [ ] Add a WAV file dropdown opens. Try Music Box Pond excerpt and Calm Weather excerpt buttons: each analyzes, then plays from the touch keys.
- [ ] Choose a WAV file from the iPad: a short single note or voice works best, half a second to 4 seconds. Hear original, hear resynthesis.
- [ ] Slide across touch keys: glissando, chords with multiple fingers.
- [ ] Verdict: does drawing sound on the iPad feel like the Grapher idea? What is fiddly?

## After the test

Pass on FM-1 and iPad means: prepare the GitHub repo, Chad token push, Pages on, release with the .fwsc, then Firmware Hub submission. Fail means fix first, publish later. Either way, report the chip type, splash behavior, and sound verdict to Merlin.

## Update 0.1.1, noise fix (2026-12-26 evening)

0.1.0 installed and played on Chad's FM-1. Verdict: sounds pretty good, some noise riding with the notes. 0.1.1 targets that noise: partial levels computed at control rate instead of per sample (far less chip load), COLOR, TIME and envelope smoothed, partials fade out near the top of hearing instead of switching off, notes fade in and out, output soft limited with more headroom instead of hard clipping. Same installer page, refresh it, status should read ACXEL1 0.1.1, press Install the same way. Settings and splash choice carry over. Judge: is the grit gone, especially on high Bell notes and Pond drop?

## Update 0.1.2, full title and slower splash (2026-12-26 evening)

Chad feedback on 0.1.0/0.1.1: title read as just Acxel, slogan scrolled too fast to read. 0.1.2 fixes both, on top of the 0.1.1 noise fixes. Full Technos Acxel-1 title everywhere: platform boot screen, main screen header, LED title over the spectrum bars, installer page, firmware.json. Splash is now 3.0 seconds total: slogan scroll about 2.2 seconds, spectrum bars with title about 0.8 seconds. Still skippable by any key, button or encoder, GLO toggle and SAVE persistence unchanged, audio never blocked.

Same installer page https://spc-ilab.xyz/acxel-install/ , refresh it, title should read "Install Technos Acxel-1" and status "Technos Acxel-1 0.1.2", press Install the same way. Identity FM-1_87000102, package app/build/acxel1-0.1.2.fwsc, SHA-256 2970fc2c065e5d0407eed9eabe597add37bbdeec593176da09851e4aa8797346. Judge: can you read the whole slogan comfortably, and does the full title show on boot and main screens? Simulator frames in demos/app-0.1.2/ (400/1100/1800/2600 ms).

## Update 0.1.3, slower splash, chord fix, every control works (2026-12-26 evening)

Chad feedback on 0.1.2: single notes great, 4-note chords noisy and crackly, slogan still a little fast, and FX, ARP, SEQ, SEL, ENV, LFO, EDIT, ALGORITHM, KNOB 3 and KNOB 4 did nothing. 0.1.3 answers all of it.

Splash is now 4.0 seconds total: slogan scroll about 3.2 seconds, spectrum bars with title about 0.8 seconds. Still skippable by any key, button or encoder, audio never blocked.

Chord crackle: the engine now uses a sine table instead of working out every sine from scratch, skips partials too quiet to hear, and turns each added voice down a little (4 voices at half level) so chords stop slamming the limiter. Single notes measure identical to before on the host. Judging the crackle on the real FM-1 is the main test.

Same installer page https://spc-ilab.xyz/acxel-install/ , refresh it, title should read "Install Technos Acxel-1" and status "Technos Acxel-1 0.1.3", press Install the same way. Identity FM-1_87000103, package app/build/acxel1-0.1.3.fwsc, SHA-256 e651e024c2ac95be3ccfdadde3053ccc73a810796dd6db16407c46d11bdfe6bb. Old 0.1.1 and 0.1.2 packages stay on the server as rollback. Settings from 0.1.2 carry over. Page screenshots and test recordings are in demos/app-0.1.3/.

### Control map, plain words

KNOB 1 is always COLOR and KNOB 2 is always TIME. KNOB 3 and KNOB 4 follow the page on screen, and the bottom of the screen names them. SELECT picks a partial (or a settings item or envelope point on those pages). PRESET picks Bell, Voice Ah or Pond drop and resets edits and morph. SAVE keeps everything, including your edited sound. HOME is panic silence and back to the main page. OCT- and OCT+ shift octave.

- Main page: KNOB 3 MORPH melts the sound toward the next preset, KNOB 4 NOISE adds breathy residual noise under held notes.
- EDIT: press to cycle Amplitude, Integer, Beating, then done. KNOB 3 picks partial 1 to 32 (white bar), KNOB 4 sets its level, its integer harmonic number, or its beating detune in cents. Edits sound right away, even on held notes.
- SEL: partial select page. KNOB 3 or SELECT picks the partial, KNOB 4 sets its level.
- ENV: envelope page, curve on screen. KNOB 3 picks one of 16 points, KNOB 4 sets its level.
- LFO: press toggles vibrato and tremolo together. KNOB 3 rate, KNOB 4 depth.
- FX: press toggles a simple chorus. KNOB 3 mix, KNOB 4 rate.
- ARP: press toggles the arpeggiator. Hold keys and they climb in order. KNOB 3 tempo, KNOB 4 gate (how much of each step sounds).
- SEQ: the last 16 notes you played are remembered while REC is lit. SEQ or PLAY plays them back in a loop, press again to stop. KNOB 3 tempo, KNOB 4 gate. REC toggles remembering on and off.
- ALGORITHM knob: turn to cycle morph pairs, Bell to Voice, Voice to Pond, Pond to Bell. KNOB 3 morph amount, KNOB 4 noise. Changing pair changes the base preset and resets edits.
- GLO: settings page. Press GLO to open, press again to move down the list, once more after tune to leave. KNOB 3 also picks the item, KNOB 4 changes it: splash on or off, brightness 25 to 100 percent, MIDI channel (OMNI or 1 to 16), master tune in cents. SAVE keeps them.

### 0.1.3 checklist

- [ ] Splash readable start to finish, about 4 seconds, any key skips it.
- [ ] Single Bell note sounds like 0.1.2. Then hold a 4-note chord: clean, no crackle, a little fuller than one note but not louder by much.
- [ ] EDIT amplitude: hold a note, raise partial 3, hear it grow. Integer and beating pages change the sound too.
- [ ] ENV: pull a middle point down, held note dips.
- [ ] LFO on: held note wobbles. FX on: held note widens. Both off again cleanly.
- [ ] ARP: hold three keys, they climb. SEQ: play a few notes, press SEQ, they loop.
- [ ] ALGORITHM plus KNOB 3: Bell melts into Voice.
- [ ] GLO: brightness changes the screen, splash off plus SAVE survives a power cycle.
- [ ] Five minutes of playing, chords included: no freezes, no crackle.

## Update 0.1.4, GENERATE: hold SEL (2026-12-27)

One new control, nothing else changed. On the main page, press SEL and keep holding it for about a second. The screen first shows HOLD SEL: GENERATE, then flips back to the main page with a brand new sound. A short tap on SEL is still the partial select page, exactly as before.

The new sound is a musical random spectrum and envelope: mostly harmonic partials with formant bumps, sometimes a little inharmonic stretch like a bell or a piano string, sometimes a slow swell, sometimes a pluck. Its name is GEN plus a seed number, for example GEN7703, shown at the top right where BELL, VOICE AH and POND DROP usually sit. The main page also shows a HOLD SEL: GENERATE hint. Notes you are already holding change to the new sound while you hold them. Hold SEL again for another sound. Each hold makes one sound, release and hold again for the next.

SAVE keeps the generated sound, seed and all, through a power cycle. Hand edits on top of a generated sound (EDIT, SEL, ENV pages) also save and come back. Turning PRESET leaves GENERATE and lands on a factory sound. Turning ALGORITHM to a different morph pair also leaves it. KNOB 3 MORPH still melts a generated sound toward the next factory preset. Settings from 0.1.3 carry over. The 0.1.2 and 0.1.3 packages stay on the server as rollback.

Same installer page https://spc-ilab.xyz/acxel-install/ , refresh it, title should read "Install Technos Acxel-1" and status "Technos Acxel-1 0.1.4", press Install the same way. Identity FM-1_87000104, package app/build/acxel1-0.1.4.fwsc, SHA-256 fb36bede44003a18a4a4d91f9b04430f468e29992db5005bd9ca53c1231bf1ba. Simulator screens and recordings are in demos/app-0.1.4/, test script app/tests/generate.txt.

### 0.1.4 checklist

- [ ] Main page shows HOLD SEL: GENERATE. Short tap SEL still opens the partial page.
- [ ] Hold SEL about a second: screen flips back to main, top right reads GEN plus a number, spectrum bars change.
- [ ] Hold a note down, hold SEL with the other hand: the held note becomes the new sound without retriggering.
- [ ] Hold SEL a few more times: each sound is different, none is silent, none blasts or crackles, chords included.
- [ ] Like one, press SAVE, power off and on: same GEN number, same sound.
- [ ] Turn PRESET: back to a factory sound, GEN name gone.
- [ ] Five minutes of playing: no freezes, single notes and chords as clean as 0.1.3.

## Update 0.1.5, Grapher drives the FM-1 (2026-12-28)

Why: in the Chrome test the sequence sounded on the FM-1 but drawing sounded in Chrome, because the page only listened to MIDI and the firmware only listened to the mod wheel. Now they talk both ways.

Flash first: same installer page https://spc-ilab.xyz/acxel-install/ , refresh it, status should read "Technos Acxel-1 0.1.5", press Install the same way. Identity FM-1_87000105. Rollbacks 0.1.2 to 0.1.4 stay on the server.

### Chrome test, plain steps

1. FM-1 on, USB-C into the Alienware, plain TRS headphones in the FM-1.
2. Play a few notes on the FM-1, press SEQ so they loop. Sound from the FM-1, hands free.
3. Chrome: open https://spc-ilab.xyz/mini-acxel/ and scroll to the Keys panel. Click Connect MIDI, allow MIDI when Chrome asks.
4. Under MIDI OUTPUT, choose the FM-1 (it may already be chosen). Keep FM-1 sound only ticked: the page goes silent on purpose, all sound comes from the FM-1.
5. Draw across the red bars. The looping sequence changes timbre as you draw, and the FM-1 screen bars move too.
6. Tap GENERATE, then MUTATE, while the sequence loops. New sounds from the FM-1, GEN name on its screen.
7. Drag COLOR, TIME, MORPH and NOISE. Each one moves the FM-1 sound.
8. HOLD: play a chord on the FM-1 keys, tap HOLD in Chrome, let go of the keys. The chord keeps ringing while you draw. Tap HOLD again to release.
9. Like a sound? Press SAVE on the FM-1. Power off and on: it comes back.

If drawing still sounds in Chrome, check two things: MIDI OUTPUT says the FM-1 (not No MIDI output), and FM-1 sound only is ticked. If the FM-1 does not follow at all, confirm the installer status said 0.1.5 before you pressed Install, and that no other MIDI program is holding the FM-1.

CC map for other controllers: CC20-51 partials 1-32, CC52-67 envelope 1-16, CC70 COLOR, CC71 TIME, CC72 MORPH, CC73 NOISE, CC74 GENERATE (seed in CC75 and CC76 first), CC77 MUTATE, CC78 HOLD (127 on, 0 off), CC1 mod wheel COLOR.

## Update 0.1.6, HOLD sustain in firmware (2026-12-29)

Flash: installer https://spc-ilab.xyz/acxel-install/ , refresh, status "Technos Acxel-1 0.1.6", Install. Identity FM-1_87000106. Rollback: 0.1.5 package stays on the server and in app/build.
Test: iPad bridge or Chrome Grapher, chord, HOLD, let go, wait 10 seconds, draw. Chord keeps ringing at steady level, no glitch, no retrigger breath. HOLD again releases. Companion keeper removed; on 0.1.5 HOLD still latches but fades.
