# Technos Acxel-1 for VIBE FM

An additive resynthesizer with a drawable Grapher, built for the
VIBE Box Challenge. Inspired by the Technos Acxel resynthesizer
(Quebec, 1987), not affiliated with Technos.

The original Acxel edited sound on a Grapher: over 2,000 red LED
touch plates showing one spectrum at a time. This Vibe puts that
Grapher on the 480x320 screen. Thirty-two partial bars, drawn with
touch while notes ring. The same instrument also runs as FM-1
firmware in this repository.

## Play it

- Keys play. Velocity is loudness.
- Pads 1 to 3, or tap the tabs: Bell, Voice Ah, Pond drop.
- Draw on the red bars to reshape the spectrum live. K2 opens the
  envelope page, draw that too. F4 resets the sound.
- Tap GENERATE (or pad 4) for a new seeded sound, named GEN plus its
  seed number; MUTATE (or pad 5) nudges the current sound sideways.
- Encoders: Color (spectral tilt, dark to bright), Time (duration
  stretches, pitch holds), Morph (melt into the next sound), Noise
  (residual breath, excited by your voice and by audio input).
- K3 LFO vibrato and tremolo. K4 ARP arpeggiates held notes.
  K5 FX chorus. K6 SEQ loops your last 16 notes. REC clears them.
- HOME shows every control. Splash scrolls the original slogan,
  any key skips it.

## What the Vibe adds over the FM-1

The big screen Grapher with touch drawing, pads for sounds, four
encoders with LED rings, audio input exciting the residual noise,
and the same file running in your DAW, the browser, and on the
VIBE Box.

## Build

Needs Zig 0.13.0 and the VIBE FM SDK beside this folder.

    sh ../vibe-sdk/tools/build.sh ../vibe/technos-acxel-1
    node ../vibe-sdk/tools/vibe-check.mjs ../vibe-sdk/build/technos-acxel-1.wasm

Licence MPL-2.0. Built with the VIBE FM SDK.
