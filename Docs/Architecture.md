# Better Blueprinters: how it works

Game behaviour below was read from the shipped game DLL and PDB (game 1.2.5.1, SML 3.12.1).

## The game's rules

### Inside a designer
`AFGBuildableBlueprintDesigner::IsLocationInsideDesigner` transforms the point into the designer's load frame
(`GetOffsetTransform`: actor location + 100 cm up, actor rotation) and tests a box: |x| ≤ tilesX·400 + 10,
|y| ≤ tilesY·400 + 10, −10 ≤ z ≤ tilesZ·800 + 10 (cm). Points on the edge count as inside.

A building joins a designer by its own location: `AFGBlueprintSubsystem::IsLocationInsideABlueprintDesigner`
loops over the designers and calls `IsLocationInsideDesigner`. Holograms call it in `PostHologramPlacement`;
blueprint loading calls it for each building while reading the blueprint archive
(`FBlueprintArchiveObjectTOCProxy::operator<<`). The designer saves the buildings that joined it.

### Crossing the edge
The designer has thin collision boxes on its edges. When a hologram's clearance overlaps one,
`AFGHologram::GetConstructDisqualifierFromClearanceOverlap` reports "Partially overlapping Blueprint Designer"
(`UFGCDIntersectingBlueprintDesigner`). `AFGHologram::ShouldIgnoreClearanceCheckForActor` skips the designer instead
when the hologram's class allows edge placement (`mAllowEdgePlacementInDesignerEvenOnIntersect`) and its
`CanIntersectWithDesigner` passes: the base version checks the hologram's transform with
`IsTransformOnPerimeterOfDesigner`; beams and pillars override it.

`AFGBlueprintHologram` has no edge flag and no override. A blueprint is checked as one block, so any blueprint that
touches the edge is refused, even one made only of walls that are allowed there one by one.

### Loading a blueprint into a designer
`AFGBuildableBlueprintDesigner::LoadBlueprintIntoDesigner` runs on the client (checks, then
`Server_LoadBlueprintInDesigner`) and again on the server, which loads. It requires the blueprint's header
dimensions to equal the designer's `mDimensions` on all three axes; otherwise it returns
`BDLR_IncorrectDimensions`, which the UI shows as "does not fit". The server then clears the designer, takes
`GetOffsetTransform` as the origin and calls `AFGBlueprintSubsystem::LoadStoredBlueprint`. Buildings are stored
relative to the centre of the designer they were saved in.

The designer's load list (`Widget_BlueprintDesigner` → `BPW_BlueprintSelector` → `BPW_BlueprintMenu`) lists every
blueprint; it does not filter by size.

### Building scale in blueprints
A blueprint file is written and read with `FBlueprintArchiveObjectTOCProxy::operator<<(UObject*&)`, once per object.
An actor's record is a `uint32` actor flag (1) followed by `FActorSaveHeader::Serialize`: the object header (class
and path strings, flags), `NeedTransform`, the transform as `FTransform3f` (rotation 4 floats, translation 3, scale
3) and `WasPlacedInLevel` (`uint32`). So the scale is the 12 bytes before the last 4 of the record.

- Saving (`AFGBlueprintSubsystem::WriteBlueprintToArchive`, a `FMemoryWriter` with no name, reported as
  `FMemoryWriter4`): the proxy stores the root component's location and rotation relative to the designer, and the
  scale as the constant (1,1,1) (`GlobalVectorConstants::Float1110`), whatever the building's scale is.
- Loading (`LoadStoredBlueprint`, a `FMemoryReader`; used for the blueprint hologram's preview world, for building a
  placed blueprint and for loading into a designer): the proxy spawns each actor deferred with the stored location
  and rotation (rebased on the load origin) and again scale (1,1,1), then calls `AActor::FinishSpawning` with that
  transform. The stored scale is only read for an actor that already exists (`SetActorTransform`).

Normal save games keep a building's scale; only blueprints drop it. Infinite Nudge scales a building by scaling its
hologram actor, which the building inherits.

### Blueprint bounds
`AFGBlueprintHologram::BeginPlay` calls `LoadBlueprintToOtherWorld`, which appends the clearance data of every
building in `AFGBlueprintSubsystem::mBlueprintWorldBuildables`, in that order, to the hologram's `mClearanceData`
(each entry's transform moved into hologram space). BeginPlay then builds `mLocalBounds`:

- union of every valid entry's `ClearanceBox.TransformBy(RelativeTransform)`;
- `Min.Z` set to 0;
- each horizontal half size `h` becomes `h > 50 ? ceil((h − 30) / 100) · 100 : 50` (cm); the height is kept;
- the centre is rounded to the nearest metre (`floor((min + max) / 200 + 0.5) · 100`);
- the result is moved back to `Min.Z = 0`.

It then calls `AlignBuildableRootWithBounds` (its only caller). Everything after that reads `mLocalBounds`: the root
alignment, the bounds mesh, snapping to placed blueprints (`TrySnapToActor`), and `Construct`, which copies it into the
placed `AFGBlueprintProxy` (saved and replicated).

A beam's clearance box (`AFGBuildableBeam::GetBeamClearanceData`) is its class box scaled along local Z by
length / `mLength`: a beam runs along its clearance box's Z axis. A beam built in diagonal mode therefore has a
clearance box whose corners reach past the line the beam follows.

Holograms whose C++ constructor sets `mAllowEdgePlacementInDesignerEvenOnIntersect`: walls, foundations (ramps and
roofs are foundations), conveyor belts, poles (conveyor, power, pipeline), beams, pillars, walkways. Of the 96 vanilla
`Holo_*` assets only `Holo_BeamConnector` and `Holo_Beam_Support` change it.

### Water extractors
- `AFGHologram::SpawnHologramFromRecipe` sets `mCanBePlacedInBlueprintDesigner` on every new hologram: false when the
  recipe's building is a child of a class in `AFGBlueprintSubsystem::mBlacklistedDesignerBuildables` (nothing else
  reads that list). `AFGHologram::PostHologramPlacement` adds `UFGCDNotAllowedInBlueprint` inside a designer when the
  flag is false.
- `AFGWaterPumpHologram::PostHologramPlacement` traces down from the hologram for water (an
  `IFGExtractableResourceInterface` actor) and snaps the hologram to it.
- `AFGWaterPumpHologram::CheckValidPlacement`: `AFGBuildableHologram::CheckValidPlacement`, then
  `AFGResourceExtractorHologram::CheckResourcesAvailable` (no snapped water: the extractor's "needs resource"
  disqualifier) and, with water, `CheckMinimumDepth`: a box sweep (half size a quarter of the clearance size, at least
  10 cm; 10 cm high) on `ECC_WorldStatic` from location + `mDepthTraceOriginOffset` down `mMinimumDepthForPlacement`;
  any hit that is not a river and not the water's class adds `UFGCDResourceIsTooShallow`.
- `AFGResourceExtractorHologram::ConfigureActor` `check`s that a resource is snapped (fatal in the shipped game).
- A built water extractor without water (`mTryFindMissingResource` is set for water extractors) looks for it in
  `AFGBuildableResourceExtractorBase::BeginPlay` (authority) with `AFGBuildableWaterPump::TryFindMissingResource`: a
  line trace by object type, initial overlaps only, from location + `mDepthTraceOriginOffset` down
  `mMinimumDepthForPlacement` + 100 cm; the first unoccupied resource the extractor allows is used. Blueprint-built
  extractors are spawned from the blueprint, not from a hologram, so they always take this path.
- `AFGBlueprintHologram` has no own `CheckValidPlacement`; its `PostHologramPlacement` sets the designer it is in.

## The mod's rules

One test decides everything: **a building belongs to a designer if its location is inside the designer box, widened
by the buffer zone on the four sides and the top.**

- `IsLocationInsideDesigner` hook: if the game says outside and the buffer zone (default 8 m) is above 0, test the
  widened box.
  Membership, blueprint loading and the beam and pillar edge checks follow automatically.
- `AFGHologram::ShouldIgnoreClearanceCheckForActor` hook: if the game would not skip a designer, skip it when every
  building the hologram places is inside that designer (plus buffer). For a blueprint hologram these are the roots in
  `mBuildableToNewRoot`, one per building, placed where the building will be built. For other holograms it is the
  hologram's location. The game runs this check on worker threads (`CheckClearance` uses `ParallelFor` over the
  overlaps), so the Detailed log decision log is guarded by a lock. Holograms with their own override (belts, pipes, lifts, tracks, wires) keep the game's rule.
- `LoadBlueprintIntoDesigner` hook: for the duration of the call
  - a blueprint that fits but is smaller sets the designer's `mDimensions` to the blueprint's, so the size check
    passes and the inside test matches the loaded box; the real size is restored after the call;
  - `GetOffsetTransform` adds half a tile (−400 cm) on each horizontal axis whose tile counts differ by an odd number,
    so the loaded floor grid lines up with the designer's (a 4-tile blueprint centred in a 5-tile designer would
    otherwise sit half a tile off);
  - `IsLocationInsideABlueprintDesigner` returns this designer, so every loaded building joins it, including
    buffer-zone buildings when the buffer has since been made smaller.

Blueprints saved from a designer take the designer's dimensions, so a small blueprint saved again from a bigger
designer becomes a blueprint of the bigger size.

Building scale (`BBRBlueprintScale.cpp`): **a blueprint building keeps the scale it had in the designer.**

- `operator<<` is hooked directly with `FNativeHookManagerInternal::RegisterHookFunction` (SML's `TCallScope`
  can't hold a reference return type), resolving the virtual call with a sample proxy over an empty writer.
- Saving an actor whose scale isn't (1,1,1): after the game writes the record, the hook checks that the record
  starts with actor flag 1 and that the scale bytes are exactly 1.0f ×3, then writes the building's scale there.
  Any other layout or archive is left alone and logged as a warning. Unscaled blueprints are byte-for-byte unchanged,
  and the game without the mod reads a scaled blueprint as before (unscaled).
- Loading: before the game reads a record, the hook reads the actor flag and `FActorSaveHeader` itself and seeks
  back. A scale other than (1,1,1) is kept for the next `AActor::FinishSpawning` on that thread, which is the
  spawned actor's own (deferred spawning registers no other actor in between); that call gets the scale multiplied
  in. Construction then builds the actor at its scale. The pending scale is dropped when the record is done, so an
  actor found instead of spawned doesn't pass it on.

Blueprint bounds (`BBRBlueprintBounds.cpp`): **an architectural piece the game lets sit centred on a designer edge
counts for the blueprint's box by its centre line.**

- Edge piece: the building's `mHologramClass` default object has `mAllowEdgePlacementInDesignerEvenOnIntersect`
  (the flag the game's edge check reads), except walls, foundations, conveyor belts and poles. In vanilla that leaves
  beams, pillars and walkways; modded pieces with the flag are included.
- Hook before `AlignBuildableRootWithBounds`: gets the clearance data of each blueprint-world building again to know
  which `mClearanceData` entries are edge pieces. Each such entry goes into the union as its centre line: the box's
  longest local axis through the box centre (Z on a tie), in hologram space. All directions across the line count as
  0, including height. All other entries go in as boxes, and the game's rounding is applied.
- Self-check first: the union of all boxes with the same rounding must equal the game's `mLocalBounds`, and the entry
  count must equal the buildings' total; otherwise the game's bounds stay and a warning is logged.
- Edge pieces on a tile line are shared lines: the next copy puts its own piece in the same spot (the user's choice;
  patterns are made tileable by the player). A flat beam on top of a blueprint sticks out above the box by half its
  thickness. Clearance checks are unchanged; only the box used for size, snapping and spacing changes.
- Blueprint proxies placed before keep the bounds they were built with.

Water extractors (`BBRWaterExtractors.cpp`): **in a designer a water extractor is a machine on the floor; a blueprint
with water extractors is placed only where each of them could be placed by hand.**

- After `SpawnHologramFromRecipe`, a water extractor hologram gets `mCanBePlacedInBlueprintDesigner` = true.
- Water extractor hologram inside a designer (location test of `IsLocationInsideABlueprintDesigner`, the game's own,
  buffer zone included): `PostHologramPlacement` runs only `AFGBuildableHologram`'s (no snapping down to water under
  the designer, snapped water cleared); `CheckValidPlacement` runs only `AFGBuildableHologram`'s.
- `ConfigureActor` of a water extractor hologram without snapped water runs only `AFGBuildableHologram`'s, so building
  one in a designer doesn't hit the game's check. With water it is unchanged.
- After `AFGBlueprintHologram::PostHologramPlacement`, outside designers: for each water extractor in
  `mBuildableToNewRoot`, at its root's world transform, the game's `TryFindMissingResource` trace must find water
  (else `UFGCDNeedsWaterVolume`) and the `CheckMinimumDepth` sweep must be clear (else `UFGCDResourceIsTooShallow`).
  The built extractor then finds the same water in BeginPlay.

## Settings in multiplayer

The buffer zone is a Mods menu setting (key `BufferZoneMeters`; 1.0.0 used `BufferZone` with a 0 m default, which
is ignored now so existing installations get the 8 m default). `ABBRSubsystem` (spawned on the server, replicated) carries the host's or
server's value to every player, so previews and the server's checks agree. It re-reads the server's setting every
second. On a dedicated server, an admin's change in their own Mods menu is sent with
`UBBRRemoteCallObject::Server_SetBufferZone` two seconds after the last edit; the server checks `IsServerAdmin`,
saves its configuration and announces the change in chat.

The mod has to be on the server and on every player's game: the server checks construction and loads blueprints.
