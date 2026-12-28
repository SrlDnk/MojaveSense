[English](../README.md) · [Русский](../README.ru.md)

# Building MojaveSense 1.1

## Windows build

Use Visual Studio with Desktop development with C++, the x86 MSVC toolchain and a Windows SDK. The game is 32-bit. The build uses C++17 and links the runtime statically. It does not need a game install, an NVSE SDK checkout or a controller.

Run from the repository root in PowerShell.

```powershell
.\src\build.cmd
Push-Location build
.\tests.exe --mcm
.\tests.exe --render-all
Pop-Location
py -3 tools\test_bank.py
py -3 tools\package.py --game "C:\Games\Fallout New Vegas"
```

The build script runs the basic suite automatically. The Python scripts use the standard library only. Use Python 3.10 or later. Release files go to `dist`. The English translation is ASCII and the Russian source is UTF-8. Packaging converts Russian to Windows-1251 for the game.

## Release archives

The two main ZIPs contain the game folder layout, including the XInput bridge, the xNVSE plugin and the PlayStation prompts. Only the MCM translation changes between EN and RU. GitHub provides source archives for the release tag.

Packaging reads the button layout from the local game archive in Data. Optional HUD patches can be built with the corresponding UI mods unpacked locally. Each folder below contains a textures directory.

```powershell
py -3 tools\package.py --game "C:\Games\Fallout New Vegas" --vui "C:\Mods\Vanilla UI Plus" --clean "C:\Mods\Clean Vanilla Hud"
```

The FOMOD bundles the selected layouts, both translations and the two Root files. Its build checks every language, layout and deployment combination against the manual install.

The build tool generates the button sheet and terminal decals from the project glyphs. It checks all 22 button mappings and writes a new binding table with the appropriate HUD coordinates. Each patch contains only that table. The other HUD files and the original texture sheets stay with their respective mods. The SHA256SUMS.txt file covers all generated ZIPs.

## Test a local bank

```powershell
.\build\banktool.exe --game-dir "C:\Games\Fallout New Vegas" --data "C:\Games\Fallout New Vegas\Data" --cache-dir .\build\scratch --verify
.\build\banktool.exe --game-dir "C:\Games\Fallout New Vegas" --data "C:\Games\Fallout New Vegas\Data" --cache-dir .\build\scratch
```

Pass your trusted game directory to `--game-dir` to use its 32-bit `libvorbisfile.dll`. The mod finds that directory automatically. Without the decoder, new Vorbis files are skipped and the WAV and procedural paths remain available.

The first command decodes the available sources and renders the known effects through the four-channel mixer. Both speaker channels must stay silent. The second command should report `generated=0` and `saved=0` on unchanged data. The tool writes only `MojaveSense-test-v5.bin` to the scratch directory. It never sends output to a controller.

For an offline MO2 check, replace `--data ...` with `--roots roots.txt`. List the base Data directory followed by enabled mod directories in ascending priority, one absolute path per line, UTF-8. Add `--no-extra` to exercise the curated list alone. This approximates the virtual filesystem. The live game sees MO2's own file view. Archive overrides from custom INI lists can differ.

`tests.exe --catalog` is an optional regression check for maintainers with a private `catalog.tsv`. It expects one curated cue number or -1, a tab and a sound path per line. The distributable test suite uses generated WAV and BSA fixtures instead.

To test Vorbis with a local sample, run `py -3 tools/test_bank.py --game-dir "C:\Games\Fallout New Vegas" --ogg-sample "C:\Audio\test.ogg"`. Use a short non-silent mono or stereo Vorbis sound, under 12 seconds. The test packs it in a temporary BSA, checks loose overrides, both file extensions, fallback, missing decoder and truncated input. No sample is included in this repository.

## Bank internals

- `src/field_ids.h` holds event keys and families. `src/auto_ids.h` contains reviewed inclusions and exclusions. `src/auto_sfx.h` handles names the list doesn't cover.
- `src/sources.h` resolves loose files and BSA 103/104 entries. Both WAV and Ogg Vorbis entries can be stored uncompressed or with zlib compression. A loose file wins over an archive entry at the same path.
- `src/vorbis.h` uses the [Vorbisfile callbacks](https://xiph.org/vorbis/doc/vorbisfile/ov_open_callbacks.html) and [ov_read](https://xiph.org/vorbis/doc/vorbisfile/ov_read.html) on the background worker. It accepts a single Vorbis stream at 8–96 kHz, with one or two channels. It decodes to temporary in-memory PCM. The game libraries are never packaged.
- `src/world.h` filters mixer voices before they reach USB or Bluetooth. Gunfire and reloads of other characters are ignored. `src/sfx.h` adds the position of each voice relative to the listener. It scales the event by distance and pans it. Voices flagged as first person belong to the player and pass while the weapon is being handled. `claim` in `src/auto_sfx.h` lists the sounds that count only when the player caused them, such as lock picks, terminals, blocks and jams.
- `src/oneshots.h` sets limits for short effects shared across WAV and Ogg Vorbis versions of a sound. Variations in one group share a cooldown.
- `src/envelopes.h` and `src/auto_wave.h` convert samples to 16 bytes per 10 ms: three band energies, balance, ten 1 kHz samples of the 35–240 Hz band at unit level, pitch and roughness. The reader caps each input at 24 MiB. Known effects use up to 120 seconds. The scanner accepts up to 2,048 unfamiliar one-shots of up to 30 seconds each. It analyzes only the first 1.4 seconds and limits playback separately.
- `src/indexer.h` builds the cache on a background worker. It compares archive metadata and checks loose file contents. When an archive changes it can reuse an envelope if the underlying audio still matches. Bump `format` when changing how envelopes are encoded or shaped.
- `src/voices.h` supplies brief procedural effects during startup. `src/field.h` plays the bank and `src/waves.h` renders shots and mixes two haptic channels at 48 kHz. The output filter follows the measured response of the actuator, which peaks at 60 Hz. A decoded silent file stays silent.
- `src/moments.h` renders events the game reports as facts instead of sounds: a blade that landed, a block, a broken limb, a stagger, a single cartridge. `src/profiles.cpp` gets hits from the xNVSE `onhit` event and reads their numbers one frame later.
- `src/body.h` renders swimming, landing, heartbeat and Geiger clicks from the player state.
- `src/trigger.h` builds the R2 pull and kick for one weapon. The class sets the pattern. Damage, weight, magazine size, rate of fire and form ID set the details.
- `src/dynamics.h` times the kick. The R2 lever starts moving after about 20 ms and needs about 70 ms for its full travel. Pushes shorter than 50 ms barely move it, and without a release of about 40 ms it never falls back.
- `src/profiles.cpp` reads weapon, menu and scene state through the xNVSE plugin and the supported game runtime. The XInput bridge and the plugin must come from the same release.

Keep sound banks, game files, controller logs and machine-specific paths out of the repository and release uploads.

HUD compatibility credits include BmanBlazer for the compass and condition meter layout and Axonis for Vanilla UI Plus alignment and oHUD support. No third-party HUD artwork is bundled.
