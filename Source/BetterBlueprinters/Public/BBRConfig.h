#pragma once

#include "CoreMinimal.h"
#include "Configuration/ModConfiguration.h"
#include "BBRConfig.generated.h"

// The mod's page in the Mods menu and in Satisfactory Mod Manager.
UCLASS()
class BETTERBLUEPRINTERS_API UBBRConfig : public UModConfiguration
{
	GENERATED_BODY()

public:
	UBBRConfig();

	// Largest buffer zone, in meters.
	static constexpr float MaxBufferZoneMeters = 32.0f;
	// Buffer zone of a new installation, in meters.
	static constexpr float DefaultBufferZoneMeters = 8.0f;

	// This machine's buffer zone setting in meters, or the default when the configuration isn't registered.
	static float ReadBufferZoneMeters(const UObject* WorldContext);
	// Whether this machine's detailed log setting is on.
	static bool ReadDetailedLogging(const UObject* WorldContext);
	// Sets and saves this machine's buffer zone setting (clamped); returns the stored value, or a negative value if
	// the configuration isn't registered.
	static float WriteBufferZoneMeters(const UObject* WorldContext, float Meters);
	// Raises the log category to Verbose while detailed logging is on; otherwise keeps its startup verbosity.
	static void ApplyLogging(bool bDetailedLogging);
	// Rebuilds the default configuration with SML's Blueprint property classes, which carry the Mods menu widgets.
	// Call before SML registers the configuration.
	static void UseSMLEditorClasses();
};
