# Debugging Better Blueprinters

Log category: `LogBetterBlueprinters`, in `%LOCALAPPDATA%\FactoryGame\Saved\Logs\FactoryGame.log` (dedicated
server: `FactoryGame/Saved/Logs/FactoryGame.log`).

- `Blueprint Designer hooks installed` at startup: the mod is active.
- `Settings subsystem started (server|client), buffer zone N m`: the buffer zone in force when the world loaded.
- `Buffer zone A m -> B m` (server) / `Server buffer zone is N m` (client): the setting changed.
- `Admin X set the buffer zone to N m`, `Ignored buffer zone ... not a server admin`: changes sent from a client.
- `Load <blueprint> (XxYxZ tiles) into <designer> (XxYxZ tiles, server|client): result R`: every blueprint load.
  R is `EBlueprintDesignerLoadResult` (0 success, 2 cannot afford, 4 missing recipes, 5 does not fit).
  `smaller blueprint, origin shift (X, Y, Z)` marks a smaller blueprint and the grid shift used.
- `Blueprint building scale hooks installed` at startup.
- `Saved blueprint <name> with N scaled buildings`: a save that kept scaled buildings (server, or host).
- `Loaded <blueprint> for the hologram|into a designer|into the world: N of M buildings scaled`: a load that gave N
  buildings their saved scale. The hologram preview loads on the placing player's game, building and designer loads
  on the server.
- `Blueprint bounds hooks installed` at startup.
- `Blueprint <name> bounds: N edge-piece boxes counted by centre line, AxBxC cm -> DxExF cm`: the hologram's box
  was changed (placing player's game and server). Warnings `... game bounds kept` name why the game's box was kept
  (clearance boxes don't match the buildings, or the game's rounding changed). Detailed log adds the old and new box.
- `Water extractor hooks installed` at startup.
- Warnings `Blueprint save uses archive ...`, `Blueprint load uses archive ...` or `Blueprint actor record has an
  unexpected layout ...`: the game's blueprint format changed; scale is left out instead of written in the wrong
  place.

Turn on **Detailed log** in the mod's settings (on a dedicated server: `"DetailedLogging": true` in
`FactoryGame/Configs/BetterBlueprinters.cfg`, read at server start) to log each edge decision, once per change of
hologram, designer or number of buildings outside. Previews are checked on the placing player's game and again on
the server when building, so look in both logs:

- `<hologram> may cross the edge of <designer> (XxYxZ tiles): all N buildings inside (buffer B cm)`
- `<hologram> refused at the edge of <designer> (XxYxZ tiles): K of N buildings outside (buffer B cm); first: <class>
  at <world location>, designer-local <x, y, z>`. Designer-local is relative to the centre of the floor top; inside
  means |x| and |y| ≤ tiles·400 + 10 + buffer and −10 ≤ z ≤ tiles·800 + 10 + buffer (cm).

A blueprint hologram with 0 buildings means its building list was empty on that machine; it stays refused.

Detailed log also adds `Saved <building> with scale (X, Y, Z)` and `Spawned <building> with scale (X, Y, Z)` for each
scaled building.
Detailed log also adds, for blueprints with water extractors, `Blueprint <name>: all N water extractors over deep
enough water` or `Blueprint <name>: K of N water extractors refused; first: no water below <location>` / `... first:
<class> within the minimum depth below <location>` (once per change), and `Built <extractor> without water (Blueprint
Designer)` for each water extractor built in a designer.

## In-game checks

- Wall blueprint centred on a designer edge: green, builds, saves; loading it back puts the walls on the edge.
- A blueprint with a building whose centre is outside the designer plus buffer zone: still red.
- Buffer zone 8 m (the default): build a foundation just outside the designer edge; it shows up in the designer's cost list and in
  the saved blueprint.
- Mk.1 blueprint into a Mk.2 and a Mk.3 designer: loads on the floor grid; save; the blueprint becomes the bigger size.
- A blueprint bigger than the designer: still "does not fit".
- Infinite Nudge: scale a foundation, a wall and a machine in a designer (one uniform, one on a single axis); save the
  blueprint. Its hologram shows them scaled; built, they keep the scale (also after a save and reload of the game);
  loaded back into a designer, too. An unscaled blueprint behaves as before.
- Edge pieces: walls with a diagonal beam whose centre line ends on the wall top and whose corner sticks out; save
  it. The blueprint's box ends at the wall top and sides, and the next copy snaps against it with the walls touching.
  A pillar row or walkway along a tile edge: the box edge runs through their centres. A wall-only, foundation-only or
  machine-only blueprint has the same box as without the mod.
- Water extractors: build one on a designer floor (green, builds, no crash); save the blueprint. Its hologram is red
  over land ("requires deep water") and in shallow water ("not deep enough"), green where a hand-placed extractor would
  be green; built there, the extractors pump water. Loading the blueprint back into a designer works.
