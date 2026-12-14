# FUP · fep's usual picks — by Fep

8 audio plugins (VST3 · AU · Standalone, Mac/Windows/Linux) with a pedal-style UI, Normal + TECH mode,
factory presets and a **FEP'S PICKS** preset category. Plugin UIs are in English; the installer app and
the website are in Spanish and English.

| Plugin | What it does | Footswitch |
|---|---|---|
| **SNAP** | real-time pitch correction (key/scale, speed, natural, vibrato, formant) | ROBOT |
| **SCULPT** | capture a take, drag each note (pitch center, drift, glide) — Melodyne-style workflow | CAPTURE |
| **STATIK** | radio / walkie / phone / megaphone voice (SQUAWK family) | ROGER BEEP |
| **CORO** | voice or synth → choir / stadium crowd / kids' choir | BIG |
| **SWELL** | pick a passage → reverse-reverb riser that ends where it starts (+ save/drag WAV) | CAPTURE |
| **CHOP** | tempo stutter, hold or auto | STUTTER |
| **PULSE** | tempo LFO: pump, tremolo, filter, pan, vibrato | HALF TIME |
| **SPACIO** | reverb: room, plate, hall, cathedral, shimmer | FREEZE |

## Folders
```
CMakeLists.txt        builds the 8 plugins + FUP Installer (JUCE 8.0.6, downloaded automatically)
shared/               common processor, pedal UI, fonts, DSP (YIN, PSOLA, FDN reverb...)
plugins/<Name>.cpp    each plugin: parameters, presets, DSP, its screen
installer-app/        FUP Installer (ES/EN), installs whatever is in its Payload folder
packaging/            mac .dmg, windows .exe, linux .tar.gz builders
tests/                headless checks (DSP, presets, bypass, state, UI screenshots) + VST3 host check
web/                  the website (static, ready for Vercel)
.github/workflows/    builds everything on Mac + Windows + Linux and publishes the downloads
```

## Get the installers (no Mac or PC needed)
1. Create a GitHub repo called `fep-usual-picks` (or change `REPO` in `web/app.js`) and push this folder.
2. Push a tag: `git tag v1.0.0 && git push --tags`.
3. GitHub Actions builds everything (~40 min) and creates a Release with:
   `FUP-Installer-macOS.dmg`, `FUP-Installer-Windows.exe`, `FUP-Installer-Linux.tar.gz`
   and one per plugin: `FUP-Snap-macOS.dmg`, `FUP-Snap-Windows.exe`, ...
4. The website download buttons point to `releases/latest/download/<file>`, so they work as soon as the Release exists.

## Build on your own Mac
```
cmake -S . -B build -G Xcode
cmake --build build --config Release
bash packaging/mac/package.sh build        # -> dist/*.dmg
```
Windows: `cmake -S . -B build -G "Visual Studio 17 2022" -A x64`, `cmake --build build --config Release`,
then `.\packaging\windows\package.ps1` (needs Inno Setup 6).

## Signing
Without an Apple Developer ID the Mac installer shows "unverified developer" once
(System Settings → Privacy & Security → Open Anyway). With one, set `DEVELOPER_ID_APP` and
`NOTARY_PROFILE` (also as GitHub secrets) and `package.sh` signs + notarizes. Windows unsigned → SmartScreen
"More info → Run anyway".

## Pro Tools
AAX needs Avid's AAX SDK (`-DAAX_SDK_PATH=...`) and PACE/iLok signing for retail Pro Tools. Not included.

## Tests (Linux)
```
cmake -S . -B build-test -DFUP_PLUGINS=OFF -DFUP_INSTALLER_APP=OFF -DFUP_TESTS=ON && cmake --build build-test
xvfb-run -a build-test/FupTests_artefacts/Release/FupTests verify-out
```

Fonts: Archivo and JetBrains Mono (SIL Open Font License, see `shared/fonts`).
