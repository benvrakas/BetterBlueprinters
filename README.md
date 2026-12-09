# Better Blueprinters

Satisfactory mod (SML) for the Blueprint Designer:

- Blueprints can be placed wherever their buildings could be placed one at a time, so a blueprint of walls, beams or
  pillars fits on the designer's edge like the single pieces do.
- Optional buffer zone around each designer: buildings in it count as inside and are saved into the blueprint.
- Blueprints smaller than the designer load into it, lined up with its floor grid.
- Scaled buildings (Infinite Nudge) keep their scale in blueprints.
- Beams, pillars and walkways count for a blueprint's box by their centre line, so tiled blueprints meet without gaps.
- Water extractors can be built in designers; their blueprints need deep enough water under every extractor.

- How it works and the reverse-engineered game behaviour: [Docs/Architecture.md](Docs/Architecture.md)
- Logs: [Docs/Debugging.md](Docs/Debugging.md)
- Mod page texts: [Docs/Release](Docs/Release)

## Build

From `D:\SFMod\Tools\BuildScripts` (see its README.md):

- `sfmod editor`: editor build (needed once so other mods can still be packaged)
- `sfmod package BetterBlueprinters local`: Windows client test zip
- `sfmod package BetterBlueprinters`: release zips (Windows client, Windows and Linux server)
- `sfmod release BetterBlueprinters`: GitHub release of the packaged zips

Output: `SatisfactoryModLoader\Saved\ArchivedPlugins\BetterBlueprinters\`.

Icon: `python Tools/make_icon.py`.
