# Mirror Mirror

A free audio plugin that compares your track to a reference track and tells you in plain
English what is different, live while the track plays. By RBS Mastering.

**Status: phase 4 (dashboard, stereo tools, TEST and Roast).**

- Three big buttons (keys **1 2 3**, **A** = quick A/B) switch between your track, the reference
  and the pre-master with a 30 ms crossfade, so switching never clicks. **Loudness match** turns the
  louder one down, so you compare sound, not volume.
- Up to 3 reference tracks (WAV, AIFF, MP3, FLAC): drag them onto the plugin. Click the waveform to
  jump, drag to mark a loop, or pick 10 s, 30 s, 8 or 16 bars. References play while the DAW plays.
- **Listen:** STEREO, MONO, MID or SIDE, and one frequency band alone, on your track, the reference
  or the pre-master. MONO and MID are the same signal, (L+R)/2 on both sides; SIDE is (L-R)/2.
  These tools never touch the measurements or an offline export, and a project always opens in stereo.
- **Dashboard:** views (tabs) made of windows. Each window has a menu for what it shows and whose audio.
  Drag its title to move it (drop it on another window to swap), drag the corner to resize, or use
  the icons to duplicate, detach (also to a second screen) and close. Saved with the DAW project.
  - *Tonal balance:* six bands, up = more than the reference, down = less. Green = close, orange = far.
  - *Levels:* loudness, true peak, dynamics (PLR) and width, plus live LUFS (BS.1770-4 / EBU R128).
  - *Correlation:* overall and per band, so you see which range is out of phase.
  - *Panorama:* where the sound sits; outside the L and R lines is out of phase.
  - *Notes:* live hints, and **TEST**: listens for up to 30 s (or one pass of the reference's loop) and
    lists up to 5 differences with what to try. **ROAST MODE** keeps the numbers and the advice, minus the mercy.
- Windows compare with the reference (its loop, or the whole song) or with the pre-master (before/after).
  Your side uses your last 8 seconds, so loop a section in the DAW to compare like with like.
- **Pre-master:** put a second Mirror Mirror *first* on the master bus and choose
  Setup > Start of chain. The copy at the end then plays the pre-master, lined up automatically
  (the chain's latency is measured, up to about 170 ms at 48 kHz).

## Download a test build

Every push is built by GitHub Actions. Open the **Actions** tab, pick the latest green
"Build" run, and download `MirrorMirror-macOS` or `MirrorMirror-Windows` at the bottom.

Install:

- **Windows:** copy `Mirror Mirror.vst3` to `C:\Program Files\Common Files\VST3\`.
  The build is not signed yet; if Windows warns, choose "More info", then "Run anyway".
- **macOS:** double-click `Mirror Mirror (macOS).zip` inside the download, then copy `Mirror Mirror.vst3` to `~/Library/Audio/Plug-Ins/VST3/` and
  `Mirror Mirror.component` to `~/Library/Audio/Plug-Ins/Components/`.
  The build is not signed yet, so remove the quarantine flag once in Terminal:
  `xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"Mirror Mirror.vst3" ~/Library/Audio/Plug-Ins/Components/"Mirror Mirror.component"`

Then rescan plugins in your DAW. Insert Mirror Mirror as the last plugin on the master bus
(and, for pre-master comparison, a second copy as the first plugin, set to Setup > Start of chain).

## Build from source

Requirements: CMake 3.22+, a C++17 compiler (Xcode on macOS, Visual Studio 2022 on Windows).
JUCE and Catch2 are downloaded automatically during configure.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release      # DSP unit tests
```

Only the DSP tests (fast, no JUCE): add `-DMM_BUILD_PLUGIN=OFF`.

## Layout

- `dsp/` plain C++ audio code (loudness, true peak, bands, correlation, listening tools, notes, resampling,
  chain-delay detection, lock-free ring). No JUCE, real-time safe where it runs on the audio thread.
- `tests/` unit tests that feed known signals (EBU Tech 3341 cases, BS.1770 reference values).
- `plugin/` the JUCE plugin: processor (audio thread), editor (UI), reference loading and
  the pre-master link between two copies.
- `.github/workflows/build.yml` builds macOS (universal) and Windows, runs the tests and pluginval.

## Licence notes

JUCE is used under its free licence tier (the plugin earns no revenue).
