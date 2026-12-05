# Go Game — CS160 Final Project (Group 59)

A desktop Go (Weiqi / Baduk) game written in **C++20** with **SFML 3.0.2**, built with CMake + Ninja.

| Member | Student ID | Main responsibility |
|---|---|---|
| Van Le Trong Hiep | 26125023 | Core game & board systems |
| Vu Hoang Anh Quan | 26125063 | AI & application systems |

Class 26A01 — CS160 Introduction to Computer Science, VNUHCM – University of Science.

## Features

- **Full Go rules** on 9×9, 13×13 and 19×19 boards: captures, suicide prohibition, positional superko (Zobrist hashing), game ends after two consecutive passes.
- **Chinese area scoring** with configurable komi (default 7.5) and an interactive review step for marking dead stones.
- **Game modes:** Player vs Player, and Player vs AI (Easy / Medium / Hard; you can play Black or White). The AI runs on a background thread so the UI never freezes.
- **Controls:** Pass, Undo, Redo, Reset, New Game, Save, Load, Settings, Exit. Recent-moves list with Go coordinates (A–T, skipping I).
- **Save / load** games as human-readable `.gosave` files (validated on load).
- **Customization:** 5 board themes, 3 stone styles, 3 sound-effect themes, 3 music tracks, separate mute toggles and volume sliders. Settings are stored in `settings.cfg`.

## Project structure

```
include/, src/   Source code
  gocore         Headless game logic: Board, Position, Game, Scoring, Evaluator, AI, SaveManager, Settings
  GoGame         SFML presentation: BoardView, Theme, Gui, UI, Screens, Audio, main.cpp
assets/          Fonts and audio (sound themes, music)
tests/           Automated unit and integration test suites (47 CTest cases)
docs/            Report (Report.pdf), work division, AI usage declaration
videos/          Demo video and design-algorithm video
settings.cfg     Saved user preferences
```

## Build and run (Windows, MSYS2 UCRT64)

1. Install [MSYS2](https://www.msys2.org/), open the **UCRT64** terminal and install the toolchain:

   ```bash
   pacman -Syu
   pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake \
                      mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-sfml
   ```

2. Add `C:\msys64\ucrt64\bin` to your Windows `PATH` (so CMake finds SFML and the `.exe` finds the SFML DLLs).

3. From the project root:

   ```powershell
   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
   cmake --build build
   .\build\GoGame.exe
   ```

   Run from the project root so `assets/`, `saves/` and `settings.cfg` are found.

**Troubleshooting**

- `Could not find SFMLConfig.cmake` → check `PATH`, or pass `-DSFML_DIR=C:/msys64/ucrt64/lib/cmake/SFML`.
- App exits silently with code `-1073741515` → SFML DLLs are missing; add `ucrt64\bin` to `PATH` or copy `libsfml-*.dll` next to the `.exe`.

## How to play

1. Click **New Game**, choose board size, mode (PvP or vs AI), AI difficulty and your color.
2. Click an intersection to place a stone (a ghost preview shows where it will go). Black moves first.
3. Use **Pass** when you have no useful move. After both players pass, the game enters scoring: click groups to mark them dead, then accept to see the final score.
4. **Undo / Redo / Reset** at any time; **Save / Load** to keep or resume a game; **Settings** for themes, sounds and music.

## Testing

The submission is not pre-built; build the project first, then run the full CTest suite (47/47 suites passing) from the project root:

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure -j 4
```

To run an individual test binary directly (also from the project root):

```powershell
.\build\t04_tests.exe        # Board & Go rules
.\build\t06_tests.exe        # Position, moves & Positional Superko
.\build\t12_tests.exe        # AI difficulty tiers
.\build\scoring_ui_tests.exe # Scoring & UI integration
```

Test design, all test cases and their results are documented in **Section 6 of [docs/Report.pdf](docs/Report.pdf)**.

## Documents and demo

- Report: [docs/Report.pdf](docs/Report.pdf)
- Work division: [docs/WorkDivision.pdf](docs/WorkDivision.pdf)
- AI usage declaration: [docs/AI_Declaration.pdf](docs/AI_Declaration.pdf)
- Feature demo video: <https://youtu.be/YEuCYoOUUNY>
- Design / algorithm video: [videos/design_video/design_algorithm.mp4](videos/design_video/design_algorithm.mp4)
