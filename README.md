# Toy Story 3 PC Original Fixes

Fixes for the original PC version of Toy Story 3: The Video Game (2010). Not
for the Complete Edition from 2026, which is a different game program.

- **Frame rate:** no 50 fps limit, with the same jumps, mouse and speed.
- **Flicker:** surfaces on characters no longer flicker through each other.
- **Missing sounds:** the sounds that three Toy Box areas never play are back.
- **Resolutions:** every size of your monitor, at its own refresh rate.
- **Saving:** also works with special characters in the Windows user name.
- **Gamepad:** also works on the title and profile screens.
- **Voice Volume:** a separate slider in *Options > Sound Settings* for the
  voices, which are easily drowned out by the music and sound effects.

Also included: **TS3Settings**, a settings editor for Windows and Linux that
changes all in-game settings (resolution, anti alias, graphic quality, all
three volumes, mouse sensitivity, vibration, invert Y, key bindings) without
starting the game.

This project was called *Toy Story 3 Voice Volume* up to 1.2.0. The files in the
game folder are still named `TS3VoiceVolume`, so updating replaces the old mod.

**Download:** [latest release](https://github.com/NostalgiaRealm/Toy-Story-3-PC-Original-Fixes/releases/latest).
Install instructions are in `README.txt` inside the zip.

## What the mod does

### Voice volume

- The voice slider changes only the voice lines (FMOD event category
  `sfx/dialog`): 0–100% = 0 to 1.667× the original level, default 75% = 1.25×
  (original +25%). Levels above the original go through a gain stage with a
  soft limiter.
- The Sound Effect slider no longer lowers the voices.
- Default Music and Sound Effect volume becomes 75% (was 100%); levels you
  already changed are kept.
- The voice setting is stored in `TS3VoiceVolume.ini` next to the game.

### Missing Toy Box sounds (1.2.0)

The PC version does not load all sound banks in three Toy Box areas, so many
sounds never play there (on Windows too; the console versions have them). The
files are on the disc, and the mod loads them:

- **Sid's Haunted House:** Lightning Rod, ghosts, gargoyles, ambience.
- **Space area:** force fields, cannons, shield, moving discs, ambience.
- **Enchanted Glen:** fairies, birds, cauldron fire, creaking platforms, cave
  ambience.

Set `FixMissingSounds=0` in `TS3VoiceVolume.ini` to turn this off. A few music
tracks that levels ask for (for example `mx_haunted_house`) are not in the PC
music bank and stay missing.

### Frame rate and flicker (new in 1.3.0)

- The game's 50 fps limit is gone. Jumping, falling, the mouse camera and the
  aiming camera are corrected so that they behave as at 50 fps.
- `FrameRateLimit` in `TS3VoiceVolume.ini`: `0` = no limit (at most 500 fps,
  and the display's refresh rate when vsync is on), `50` = original behaviour,
  any other number from 30 to 500 = limit to that rate.
- Surfaces on characters no longer flicker through each other far from the
  centre of a level. `FixFlicker=0` turns this off.

### Resolutions, saving, gamepad and processor (new in 1.4.0)

Each part can be turned off in `TS3VoiceVolume.ini` (0 = original behaviour):

- `MoreResolutions`: the game offers at most eight sizes and never 1920x1080 or
  higher. The mod adds all sizes of the monitor from 1280x720, eight per page
  (`...` = next page), and uses the refresh rate of the desktop. New profiles
  start at the desktop resolution with the best quality.
- `FixSaveFolder`: the game saved nothing, without a warning, when the path of
  the Documents folder has characters outside the Windows language setting.
- `GamepadInStartMenu`: the title and profile screens only worked with the
  mouse. Left stick or d-pad = cursor, A = click (XInput controllers).
- `AllProcessorCores`: the game's main thread is no longer tied to the first
  processor core.

### General

- Game-TS3.exe is patched in memory only; the file on disk is not changed.

## Requirements

- `Game-TS3.exe` version 1.0 (build 2010-05-20) from the original DVD
  (SecuROM 7.41). The mod checks every code location first; with an unknown
  exe it patches nothing and writes the reason to `TS3VoiceVolume.log`.
- [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader)
  (included in the release as `dinput8.dll`).
- Linux (Wine, Lutris, Proton): DLL override `dinput8=n,b`.
- Steam version: not tested.

## Tested

- 1.4.0 (resolutions, saving, gamepad, processor): Linux with Wine only, at
  2560x1440 and 1920x1080, with an emulated Xbox 360 controller, in the menus,
  the Toy Box town and the first story level. Not tested: Windows, a real
  controller, several monitors.
- 1.3.0 (frame rate and flicker): Linux with Wine only. Jumping, walking, the
  dash, riding Bullseye, the mouse and the aiming camera were measured at 50 fps
  and at higher rates up to about 200 fps. Not tested: Windows, controllers,
  vehicles, the shooting gallery and most story levels.
- Windows 10: 1.2.0 works, including the sound fix. TS3Settings was tested
  there with the retail DVD (1.1.1; unchanged since).
- Sound fix: Linux, Wine 12.0-rc2, all three areas compared with the fix on
  and off, plus leaving and re-entering the Haunted House.
- Linux, Wine 11.23: menu, slider, saving, voice routing; TS3Settings on
  Fedora (X11 and Wayland) and under Wine.

## Building

Mod (32-bit ASI, MinGW-w64):

```sh
src/build.sh            # -> build/TS3VoiceVolume.asi
```

TS3Settings (Rust):

```sh
cd settings-tool
cargo build --release   # or ./build-release.sh for Linux + Windows builds
```

## Repository layout

| Path | Contents |
| --- | --- |
| `src/` | Mod source (`ts3voice.c`) and build script |
| `settings-tool/` | TS3Settings (Rust, egui/eframe): GUI and command line |
| `tools-py/ts3save.py` | Save-file helpers (CMP1 container, lookup2 hash) |
| `re/tools/` | Reverse-engineering helpers: signature check (`checksigs.py`), call/string reference finders, `.dct` and Lua 5.1 bytecode readers, Ghidra headless decompile script |

| `docs/` | [RE-NOTES.md](docs/RE-NOTES.md): how the mod hooks the game; [FORMAT.md](docs/FORMAT.md): profile save format |

No game files are included. The reverse-engineering scripts need your own
copy of the game.

## AI disclosure

The mod, TS3Settings and this documentation were written with an AI coding
assistant (Claude) and tested by hand (REAL AI rating: Level 5, Full AI).

## License

0BSD, see [LICENSE](LICENSE); versions up to 1.3.0 were released under MIT.
Ultimate ASI Loader © ThirteenAG (MIT).
TS3Settings uses open-source Rust crates; their licenses are listed in
`THIRD-PARTY-LICENSES.txt` in the release. Toy Story 3: The Video Game is
© Disney / Pixar.
