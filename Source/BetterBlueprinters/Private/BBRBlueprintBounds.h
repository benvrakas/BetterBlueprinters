#pragma once

#include "CoreMinimal.h"

// Blueprint hologram bounds that count diagonal beams by their centre line, so tiled blueprints meet edge to edge.
class FBBRBlueprintBounds
{
public:
	static void InstallHooks();
};
