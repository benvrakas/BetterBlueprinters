#pragma once

#include "CoreMinimal.h"

// Blueprint hologram bounds that count centred edge pieces (beams, pillars, walkways...) by their centre line, so
// tiled blueprints meet edge to edge.
class FBBRBlueprintBounds
{
public:
	static void InstallHooks();
};
