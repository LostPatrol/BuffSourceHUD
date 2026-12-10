<!-- Player-facing purpose, installation, and build instructions. -->
# Buff Source HUD

![Buff Source HUD cover](media/cover.png)

See which teammates are affecting your dwarf. Small emblems use the original lobby colours and sit along the bottom-right of the effect icon. Each confirmed teammate gets an emblem, including multiple teammates of the same class.

## Install

Import the ZIP from GitHub Releases into MINT. Use the same Pak on the host and everyone who wants the expanded HUD.

- **With the host running the Pak**, the HUD uses the game's source records for Hold the Line, passive Shield Link, Shield Link overcharge, protection inside Gunner shield generators, and Fat Boy radiation.
- **With only the receiving player running the Pak**, the HUD shows nearby Hold the Line providers and passive Shield Link when one teammate qualifies and you have no local Shield Link perk.

Source badges also appear on Status Effect Duration Indicator (SEDI) 1.7.0.

## Build

On Windows, use UE 4.27.2, the Visual Studio C++ build tools, and PowerShell 7.4 or later.

```powershell
./scripts/Build-Pak.ps1
```

The installable ZIP appears in `dist/`. The mod resolves the perk assets and class emblems from your installed copy of Deep Rock Galactic.
