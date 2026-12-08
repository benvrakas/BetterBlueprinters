#pragma once

#include "CoreMinimal.h"

// Keeps each building's scale (from Infinite Nudge or any other mod that scales buildings) when a blueprint is saved
// and when it is loaded into a designer, previewed or built.
class FBBRBlueprintScale
{
public:
	// Installs the hooks once; later calls do nothing. Not in the editor.
	static void InstallHooks();
};
