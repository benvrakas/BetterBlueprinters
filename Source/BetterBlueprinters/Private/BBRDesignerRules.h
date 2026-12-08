#pragma once

#include "CoreMinimal.h"

class AFGBuildableBlueprintDesigner;
class AFGHologram;

// The mod's Blueprint Designer rules and the game hooks that apply them.
class FBBRDesignerRules
{
public:
	// Installs the hooks once; later calls do nothing. Not in the editor.
	static void InstallHooks();

	// Whether Location is inside Designer's box widened by BufferCm on the four sides and the top.
	static bool IsInside(const AFGBuildableBlueprintDesigner* Designer, const FTransform& DesignerOffset, const FVector& Location, double BufferCm);

	// Whether Hologram may overlap Designer's edge: every building it places is inside the designer plus buffer zone.
	// OutFirstOutside describes the first building found outside, for the log.
	static bool MayCrossEdge(const AFGHologram* Hologram, const AFGBuildableBlueprintDesigner* Designer, int32& OutOutside, int32& OutTotal,
		FString& OutFirstOutside);
};
