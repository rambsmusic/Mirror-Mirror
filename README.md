# Mirror Mirror

A free audio plugin that compares your track to a reference track and tells you in plain
English what is different, live while the track plays. By RBS Mastering.

**Status: phase 2 (reference + A/B).**

- Live loudness (momentary, short-term, integrated LUFS) and true peak (dBTP) of your track,
  measured per ITU-R BS.1770-4 / EBU R128.
- Up to 5 reference tracks (WAV, AIFF, MP3, FLAC): drag them onto the plugin or click **+ ADD**.
  Each is converted to the session's sample rate and measured once (integrated LUFS, true peak).
  The selected reference plays along while the DAW plays; click its waveform to jump.
- Three big buttons (keys **1 2 3**, **A** = quick A/B) switch between your track, the reference
  and the pre-master with a 30 ms crossfade, so switching never clicks.
- **Loudness match** (on by default): whichever is louder is turned down to the other's level,
  so you compare sound, not volume. During an offline export the audio always passes untouched.
- **Pre-master:** put a second Mirror Mirror *first* on the master bus and set it to
  START OF CHAIN (button at the bottom). The copy at the end of the chain then plays the pre-master, lined up
  automatically with the master (the chain's latency is measured, up to about 170 ms at 48 kHz).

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
(and, for pre-master comparison, a second copy as the first plugin, set to START OF CHAIN).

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

- `dsp/` plain C++ audio code (loudness, true peak, crossfading, loudness match, resampling,
  chain-delay detection, lock-free ring). No JUCE, real-time safe where it runs on the audio thread.
- `tests/` unit tests that feed known signals (EBU Tech 3341 cases, BS.1770 reference values).
- `plugin/` the JUCE plugin: processor (audio thread), editor (UI), reference loading and
  the pre-master link between two copies.
- `.github/workflows/build.yml` builds macOS (universal) and Windows, runs the tests and pluginval.

## Licence notes

JUCE is used under its free licence tier (the plugin earns no revenue).
