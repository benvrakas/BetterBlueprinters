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

Turn on **Detailed log** in the mod's settings (on a dedicated server: `"DetailedLogging": true` in
`FactoryGame/Configs/BetterBlueprinters.cfg`, read at server start) to log each edge decision, once per change of
hologram, designer or number of buildings outside. Previews are checked on the placing player's game and again on
the server when building, so look in both logs:

- `<hologram> may cross the edge of <designer> (XxYxZ tiles): all N buildings inside (buffer B cm)`
- `<hologram> refused at the edge of <designer> (XxYxZ tiles): K of N buildings outside (buffer B cm); first: <class>
  at <world location>, designer-local <x, y, z>`. Designer-local is relative to the centre of the floor top; inside
  means |x| and |y| ≤ tiles·400 + 10 + buffer and −10 ≤ z ≤ tiles·800 + 10 + buffer (cm).

A blueprint hologram with 0 buildings means its building list was empty on that machine; it stays refused.

## In-game checks

- Wall blueprint centred on a designer edge: green, builds, saves; loading it back puts the walls on the edge.
- A blueprint with a building whose centre is outside the designer plus buffer zone: still red.
- Buffer zone 8 m (the default): build a foundation just outside the designer edge; it shows up in the designer's cost list and in
  the saved blueprint.
- Mk.1 blueprint into a Mk.2 and a Mk.3 designer: loads on the floor grid; save; the blueprint becomes the bigger size.
- A blueprint bigger than the designer: still "does not fit".
