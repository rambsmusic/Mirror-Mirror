# Mirror Mirror

A free audio plugin that compares your track to a reference track and tells you in plain
English what is different, live while the track plays. By RBS Mastering.

**Status: phase 1 (skeleton).** The plugin passes audio through untouched and shows live
loudness (momentary, short-term, integrated LUFS) and true peak (dBTP), measured per
ITU-R BS.1770-4 / EBU R128.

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

Then rescan plugins in your DAW. Insert Mirror Mirror as the last plugin on the master bus.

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

- `dsp/` plain C++ measurement code (loudness, true peak). No JUCE, real-time safe.
- `tests/` unit tests that feed known signals (EBU Tech 3341 cases, BS.1770 reference values).
- `plugin/` the JUCE plugin: processor (audio thread) and editor (UI).
- `.github/workflows/build.yml` builds macOS (universal) and Windows, runs the tests and pluginval.

## Licence notes

JUCE is used under its free licence tier (the plugin earns no revenue).
