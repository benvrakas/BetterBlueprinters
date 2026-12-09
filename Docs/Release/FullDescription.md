## Better Blueprinters

Ever built a blueprint of walls and found you can't put it on the edge of a Blueprint Designer, even though every
one of those walls goes there fine when you place it by hand? Or wanted to open an old Mk.1 blueprint in your new
Mk.3 designer?

### Blueprints on the designer edge

Walls, beams, pillars and other buildings centred on their middle can stand on a designer's edge, half in and half
out. A **blueprint** of them could not: the game checks a blueprint as one block, and any blueprint touching the edge
turned red.

With this mod a blueprint follows the same rule as its pieces: it can go wherever **every building in it** has its
centre inside the designer (plus the buffer zone below). Wall sets, railings, beam frames and pillar rows can now sit
on the edge like the single pieces.

### Buffer zone

Around each designer there is a **buffer zone**, 8 m by default (0 to 32 m in the mod's settings). Buildings whose
centre is within that distance outside the designer (on the four sides or above it) count as inside: you can build
them there, they become part of the designer, and they are **saved into the blueprint**. Set it to 0 for the
designer's normal size.

A blueprint saved with buffer-zone buildings is bigger than its designer, so give it room when you place it.

### Smaller blueprints in bigger designers

Load any blueprint that fits into a bigger designer, for example a Mk.1 blueprint into a Mk.2 or Mk.3 designer. It
loads centred and lined up with the designer's floor grid. Saving it from the bigger designer makes it a blueprint of
that bigger size. Blueprints bigger than the designer still don't fit.

### Scaled buildings keep their scale

Buildings you scaled with **Infinite Nudge** (or another mod that scales buildings) keep their size in a blueprint:
in the saved file, in the hologram, when you build it and when you load it back into a designer. The game on its own
saves every blueprint building at normal size. Blueprints without scaled buildings are saved exactly as before, and
a scaled blueprint still loads without this mod, just at normal size.

### Edge pieces don't widen the blueprint

Beams, pillars and walkways can stand centred on a designer's edge, but the game made the blueprint's box big enough
for their full width, and for the square corners of diagonal beams that stick past the walls they brace. Tiled copies
snapped with a gap. With this mod these pieces count for the blueprint's box by their **centre line**, so walls in
tiled copies meet. Walls, foundations, belts, poles and machines count in full as before.

A piece centred on a tile line is shared with the next copy, which places its own piece in the same spot, so build
edge pieces on one side of a tiling pattern only. This applies to blueprints placed after installing; ones already
built keep their box.

### Water extractors in blueprints

Water extractors can be built in a Blueprint Designer, on its floor like any other machine, and saved into
blueprints. Out in the world the blueprint follows the hand-placement rule: it turns red unless **every** water
extractor in it sits over water that is deep enough. Once built, the extractors pump the water below them.

### Multiplayer

Install it on the host or dedicated server and on every player's game. The host's or server's buffer zone applies to
everyone. Admins of a dedicated server change it from their own Mods menu; the server saves it and announces it in
chat.

### Source

[github.com/benvrakas/BetterBlueprinters](https://github.com/benvrakas/BetterBlueprinters). Bug reports and questions
go to its [issues](https://github.com/benvrakas/BetterBlueprinters/issues).
