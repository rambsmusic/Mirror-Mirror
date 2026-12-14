# Mirror Mirror: project brief

A free audio plugin that compares your track to a reference track (and to your own pre-master), and tells you in plain English what is different, live while the track plays.

Owner: Ram (RBS Mastering). Ram is a producer and mastering engineer, not a programmer. Explain things to him simply, in Hebrew, with everyday analogies. Propose a plan before big changes; no trial and error.

## Product decisions (final)

- Free for everyone. No payments, no license keys, no store.
- Mac + Windows. VST3 on both, AU on Mac. AAX later (v2).
- English UI and English text.
- NO AI / no network in v1. Everything runs locally inside the plugin. No server, no signup.
- Real AI summaries are a possible v2 (user's own Claude key, or built-in with a monthly spending cap).
- Original design, dark "night studio" style (dark background, purple accents, subtle). Do NOT copy the look, layout, wording or branding of Mastering The Mix REFERENCE or ADPTR Metric AB.

## v1 features

1. Load up to 5 reference tracks by drag and drop (WAV, AIFF, MP3).
2. Instant A/B switch: Your track / Reference / Pre-master. Three big buttons + a keyboard shortcut. Click-free switching.
3. Automatic loudness matching (louder signal is turned down) so comparisons are fair.
4. Live meters vs the reference: integrated/short-term LUFS, True Peak, dynamics (PLR), stereo width. Each shows the difference with a color (green = close, orange = far).
5. 6-band tonal comparison: sub, bass, low-mid, mid, high-mid, air. One column per band: you vs reference.
6. Live hints in words: a narrow strip showing up to 3 short hints, most important first, e.g. "Missing low end compared to the reference", "Top end is harsher", "Less dynamic than the reference". A hint appears only when the difference is large and stable (e.g. over 2 dB for 2 seconds) so it doesn't flicker.
7. "Analyze 30 seconds" button: plays 30s (ideally the drop), ranks the biggest differences, shows up to 5 findings, each = what is different, why it matters, what to try. Written from a bank of pre-written phrasings, several variants per finding so it doesn't sound robotic.
8. Roast mode toggle: same findings and numbers, but the text is cynical and funny ("Your bass is so shy it needs a permission slip. 3 dB under the reference."). "Copy roast" button for sharing on Instagram.
9. Before/after mode: compare the pre-master mix to the master with the same analysis, to show what the mastering chain actually did.

## v2 ideas (not now)

Loop-locking matching sections (drop vs drop), streaming-normalization preview, smart warnings (mono sub, clipping after MP3), genre target curves, ear-training mode, real AI summary, AAX.

## Tech

- C++ with JUCE (free tier, the plugin earns no revenue). VST3 SDK is MIT licensed since Oct 2025.
- Loudness and True Peak per ITU-R BS.1770 / EBU R128 so numbers match DAW meters.
- Real-time safe audio thread: no allocation or locks in processBlock; analysis results passed to the UI via lock-free structures.
- Unit tests for the DSP with test signals of known values (sine at known level, pink noise, etc.).
- GitHub Actions builds macOS (universal: Apple Silicon + Intel) and Windows on every push, and runs pluginval.
- Distribution: download page on the RBS site (Netlify). Beta can ship unsigned (Windows: "More info" then "Run anyway"; Mac: allow manually in settings). Apple Developer account ($99/yr) only before a wide Mac release.
- Ram tests in Cubase (his chain: clipper -> Waves L2 -> limiter). Before release, 5-10 producers test in other DAWs (Ableton, FL, Logic) on both systems.

## Phases (Ram approves at the end of each)

1. Skeleton: plugin loads on Mac and Windows, passes audio, shows live LUFS and True Peak. CI builds both.
2. Reference + A/B: drag and drop references, instant switching, automatic loudness match.
3. Metrics + live hints: 6 bands, dynamics, stereo, colored differences, word hints, before/after mode.
4. Smart summary + Roast: "Analyze 30 seconds", phrasing bank, Roast mode, copy button.
5. Ready to distribute: installers for Mac and Windows, download page, beta with 5-10 producers.
