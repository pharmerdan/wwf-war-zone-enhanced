# WWF War Zone Enhanced

An unofficial Windows x64 recompilation project for **WWF War Zone, USA Rev 1
(SLUS-00495)**. Supply your own original two-track CUE/BIN disc dump.
OpenBIOS is included; a retail PlayStation BIOS is not required.

## Play the Windows preview

1. Download the Windows ZIP from Releases and extract the entire folder.
2. Run `WWF_War_Zone_Enhanced.exe`.
3. Select the USA Rev 1 CUE and choose **Play**. Keep its referenced BIN tracks
   together. Other revisions are not supported.

The preview starts with OpenGL, original timing, 4:3 and native internal resolution.
Use Settings for controls, display and hotkeys, and Mods for optional enhancements.
Keep the EXE together with its bundled files. Store the extracted folder somewhere
you can write settings and saves.

## Features

- Resizable launcher and cheat editor, with reflowed dashboard and hotkeys.
- Controller bindings and emulator shortcuts on separate pages.
- F1/F10 mouse-operated settings and cheats on OpenGL.
- Independent Infinite Health and Max Move Damage switches for Players 1–4.
- Custom GameShark codes and profiles, bonus wrestler unlock and match-time cheat.
- Smooth 60/120 presentation through interpolation at original gameplay timing.
- Memory cards and save states; F7 opens the save-state menu.

Infinite Health replenishes the green Power Meter. Max Move Damage fills the lower
meter and boosts validated queued strikes. Actual four-player play, extended
grapples and complete match coverage still need further testing.

**Native 60 FPS combat is experimental and is not exposed in this preview.**
Vulkan is experimental. The mouse/editor changes were qualified on OpenGL.
Small windows and long user-created lists retain scrolling so controls stay
accessible. The executable is unsigned.

## Build and source

See [BUILDING.md](BUILDING.md). This repository includes project sources and
patches against pinned upstream PSXRecomp and recomp-ui revisions. Generated
retail game C and original disc files are excluded. Dependency patches reproduce
the integration and launcher changes used by the tested executable.

See [LICENSES.md](LICENSES.md) for component terms. No licence to the original
game code, assets or trademarks is granted by the framework licences. This project
is unofficial and is not affiliated with the game or platform rights holders.
