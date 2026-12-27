# Changelog

## 1.3.0 (2026-12-27)

- The project is now called *Toy Story 3 PC Original Fixes* (was: Toy Story 3 Voice
  Volume). The files keep their names, so updating replaces the old mod.
- New: no 50 fps limit. The game waits until every frame has taken 20 ms; the
  mod removes that. With vsync on, the frame rate follows the display (60, 144,
  240 Hz, ...). The upper limit is 500 fps, because the game's clock counts
  whole milliseconds.
- Parts of the game that depended on the frame rate now behave as at 50 fps:
  - Jumping and falling: without this, jumps get about 3% higher at 180 fps.
  - Mouse camera: without this, the mouse turns the camera about 64% less at
    144 fps.
  - Aiming camera: it slowed down by a fixed part per frame.
- New: surfaces on characters no longer flicker through each other far from the
  centre of a level (for example in the Toy Box Space area). The near plane of
  the camera is 0.4 instead of 0.1.
- New ini settings `FrameRateLimit` (default 0 = no limit; 50 = original
  behaviour) and `FixFlicker` (default 1; 0 = original behaviour). An existing
  `TS3VoiceVolume.ini` can stay as it is.
- Not corrected: thrown objects fly slightly differently at another frame rate
  (the original game has the same between 30 and 50 fps).
- TS3Settings: unchanged.

## 1.2.0 (2026-12-27)

- New: missing Toy Box sounds restored. The PC version forgets to load some
  sound banks in three Toy Box areas, on Windows and Linux alike. The sounds
  are on the disc; the mod now loads them:
  - Sid's Haunted House: Lightning Rod, ghosts, gargoyles, ambience.
  - Space area: force fields, cannons, shield, moving discs, ambience.
  - Enchanted Glen: fairies, birds, cauldron fire, creaking platforms, cave
    ambience.
- New ini setting `FixMissingSounds` (default 1; 0 = original behaviour). An
  existing `TS3VoiceVolume.ini` can stay as it is.
- Not fixed: a few music tracks that levels ask for but that are not in the PC
  music bank (for example `mx_haunted_house`).
- TS3Settings: unchanged.

## 1.1.1 (2026-12-17)

- Mod: no longer checks code inside the SecuROM section of the retail DVD
  exe, which is encrypted on disk. The sound-menu function there is now only
  called (its jump is still verified), and the resolution-list layout check
  moved to `CGameSettings::Apply`. Tested with the retail DVD on Windows 10.
- TS3Settings: release binaries no longer contain build-machine paths
  (`build-release.sh`).

## 1.1.0 (2026-12-17)

- New: TS3Settings, a settings editor for Windows and Linux that changes all
  in-game settings while the game is closed: resolution, anti alias, graphic
  quality, music / sound effect / voice volume, mouse sensitivity, vibration,
  invert Y and the keyboard bindings. GUI plus command line (`--list`,
  `--set NAME=VALUE`, `--profile N|all`). Finds Windows installs and Wine,
  Lutris, Heroic, Bottles, PlayOnLinux and Steam/Proton prefixes on Linux.
  Backs up each save before changing it and refuses to save while the game
  runs.
- Mod: writes the game's resolution list to `TS3VoiceVolume.ini`
  (`[Display]`) when the game starts, so TS3Settings can
  show resolutions by name.

## 1.0.0 (2026-12-17)

- New "Voice Volume" slider in Options > Sound Settings, under Music Volume and
  Sound Effect Volume, using the game's own PC slider graphic. Mouse drag and
  click work like the original two sliders. Label translated into all 15 game
  languages.
- The voice slider controls only the voice lines (FMOD category `sfx/dialog`).
  Range 0-100% = 0-1.667x the original voice level; the default 75% = 1.25x
  (original +25%). Boosts above the original level go through a gain stage
  with a soft limiter to avoid clipping.
- The Sound Effect slider no longer changes voice volume.
- New default Music and Sound Effect volume is 75% (was 100%). Saves that still
  have the untouched 100%/100% levels are lowered to 75% once; custom levels
  are left alone.
- The voice setting is stored in `TS3VoiceVolume.ini`.
