# 1.4.0

- Pillars, walkways and straight beams now count for a blueprint's box by their centre line too (1.2.0 did this for
  diagonal beams only), in every direction. Walls, foundations, belts, poles and machines count in full as before.
  Pieces centred on a tile line are shared with the next copy.

# 1.3.0

- Water extractors can be built in Blueprint Designers and saved into blueprints. A blueprint with water extractors can
  only be placed where every extractor in it is over deep enough water, the same rule as placing one by hand; built,
  they pump the water below them.

# 1.2.0

- Diagonal beams count for a blueprint's box by their centre line instead of their full width, so tiled blueprints
  with diagonal beams meet edge to edge instead of snapping with a gap. Straight beams are unchanged. Blueprints
  already built keep their box. Suggested by Zambie.

# 1.1.1

- Fixed a crash at game start in 1.1.0 (client and server).

# 1.1.0

- Scaled buildings (Infinite Nudge) keep their scale in blueprints: when saved, in the hologram, when built and when
  loaded into a designer. Blueprints saved before 1.1.0 never stored the scale, so their buildings stay at normal
  size.

# 1.0.1

- The buffer zone is 8 m by default (was 0). Installations of 1.0.0 also switch to 8 m.
- With "Detailed log" on, each designer edge decision now names the first building found outside the designer and
  where it is relative to the designer.

# 1.0.0

- First release: blueprints can go on the Blueprint Designer edge wherever every building in them could; optional
  buffer zone around the designer (saved into blueprints); blueprints smaller than the designer load into it, lined up
  with its floor grid.
