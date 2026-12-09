#include "BBRModules.h"

#include "BBRBlueprintBounds.h"
#include "BBRBlueprintScale.h"
#include "BBRConfig.h"
#include "BBRDesignerRules.h"
#include "BBRRemoteCallObject.h"
#include "BBRSubsystem.h"
#include "BBRWaterExtractors.h"

UBBRGameInstanceModule::UBBRGameInstanceModule()
{
	bRootModule = true;
	ModConfigurations.Add(UBBRConfig::StaticClass());
	RemoteCallObjects.Add(UBBRRemoteCallObject::StaticClass());
}

void UBBRGameInstanceModule::DispatchLifecycleEvent(ELifecyclePhase Phase)
{
	// SML registers the configuration during initialization; its editor classes must be in place first.
	if (Phase == ELifecyclePhase::INITIALIZATION)
	{
		UBBRConfig::UseSMLEditorClasses();
		FBBRDesignerRules::InstallHooks();
		FBBRBlueprintScale::InstallHooks();
		FBBRBlueprintBounds::InstallHooks();
		FBBRWaterExtractors::InstallHooks();
	}
	Super::DispatchLifecycleEvent(Phase);
}

UBBRGameWorldModule::UBBRGameWorldModule()
{
	bRootModule = true;
	ModSubsystems.Add(ABBRSubsystem::StaticClass());
}
