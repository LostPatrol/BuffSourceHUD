<!-- Player-facing purpose, installation, and build instructions. -->
# Buff Source HUD

See which dwarves are providing your Hold the Line damage resistance and, when the source is clear, your passive Shield Link recharge. Small emblems use the original class colours in the Buff area. Simultaneous Hold the Line providers each get an emblem, including teammates of the same class.

## Install

Import the ZIP from GitHub Releases into MINT and load it on the player who wants the HUD. The Pak reads the game's replicated perk stats. Other players can use the original game.

The Shield Link emblem follows its passive icon when one teammate qualifies and you have no local Shield Link perk. The mod adds a Hold the Line entry when a teammate's aura reaches you.

## Build

On Windows, use UE 4.27.2, the Visual Studio C++ build tools, and PowerShell 7.4 or later.

```powershell
./scripts/Build-Pak.ps1
```

The installable ZIP appears in `dist/`. The mod resolves the perk assets and class emblems from your installed copy of Deep Rock Galactic.
