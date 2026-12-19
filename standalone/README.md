# MultiCountdown (Standalone Windows)

Standalone Windows countdown application for quiz competitions. This project is isolated under `standalone/`; the DigitalClock5 plugin source and build are not modified.

## Milestone 1
- Five independent countdown timers.
- Operator panel with per-timer duration, start, pause, reset, show and hide.
- Global Start All, Pause All, Reset All, Show All and Hide All.
- Separate borderless, transparent, always-on-top audience clock windows.
- Adjustable digit size from the operator panel.
- Local persistence of timer duration, display position/visibility and panel geometry.
- Panel shortcuts: Ctrl+1..Ctrl+5 to start; Alt+1..Alt+5 to pause; Ctrl+Shift+S to start all; Ctrl+Shift+P to pause all.

## Build (Windows, Qt 6.10.3)
Install Qt 6.10.3 with the matching MSVC 2022 64-bit kit and CMake.

```powershell
cmake -S standalone -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH="C:/Qt/6.10.3/msvc2022_64"
cmake --build build --config Release
```

This is an early development milestone, not a final installer. Global shortcuts in this milestone are active while the operator panel has focus; system-wide hotkeys, audio, advanced display styling, monitor recovery, packaging and full-screen presentation validation are planned for later milestones.
