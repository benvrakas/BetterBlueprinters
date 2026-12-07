#pragma once

#include "CoreMinimal.h"
#include "Module/GameInstanceModule.h"
#include "Module/GameWorldModule.h"
#include "BBRModules.generated.h"

// Root game instance module: registers the configuration and the remote call object, and installs the hooks.
UCLASS()
class BETTERBLUEPRINTERS_API UBBRGameInstanceModule : public UGameInstanceModule
{
	GENERATED_BODY()

public:
	UBBRGameInstanceModule();

	virtual void DispatchLifecycleEvent(ELifecyclePhase Phase) override;
};

// Root game world module: registers the settings subsystem.
UCLASS()
class BETTERBLUEPRINTERS_API UBBRGameWorldModule : public UGameWorldModule
{
	GENERATED_BODY()

public:
	UBBRGameWorldModule();
};
