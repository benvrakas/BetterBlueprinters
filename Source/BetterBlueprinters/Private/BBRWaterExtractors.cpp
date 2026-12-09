#include "BBRWaterExtractors.h"

#include "BetterBlueprinters.h"
#include "Buildables/FGBuildableBlueprintDesigner.h"
#include "Buildables/FGBuildableWaterPump.h"
#include "Environment/FGRiver.h"
#include "FGBlueprintSubsystem.h"
#include "FGClearanceData.h"
#include "FGConstructDisqualifier.h"
#include "Hologram/FGBlueprintHologram.h"
#include "Hologram/FGWaterPumpHologram.h"
#include "Patching/NativeHookManager.h"
#include "Resources/FGExtractableResourceInterface.h"

namespace
{
	// Protected members and base-class calls of the water extractor hologram.
	using FConfigureActorMethod = void (AFGResourceExtractorHologram::*)(AFGBuildable*) const;
	using FConfigureActorFunction = void (*)(const AFGResourceExtractorHologram*, AFGBuildable*);

	struct FWaterHologramAccess : AFGWaterPumpHologram
	{
		static FConfigureActorMethod ConfigureActorMethod() { return &FWaterHologramAccess::ConfigureActor; }

		static bool& CanBePlacedInDesigner(AFGHologram* Hologram)
		{
			return Hologram->*(&FWaterHologramAccess::mCanBePlacedInBlueprintDesigner);
		}
		static TScriptInterface<IFGExtractableResourceInterface>& SnappedResource(AFGResourceExtractorHologram* Hologram)
		{
			return Hologram->*(&FWaterHologramAccess::mSnappedExtractableResource);
		}
		static void BuildableCheckValidPlacement(AFGWaterPumpHologram* Hologram)
		{
			static_cast<FWaterHologramAccess*>(Hologram)->AFGBuildableHologram::CheckValidPlacement();
		}
		static void BuildableConfigureActor(const AFGResourceExtractorHologram* Hologram, AFGBuildable* Buildable)
		{
			static_cast<const FWaterHologramAccess*>(Hologram)->AFGBuildableHologram::ConfigureActor(Buildable);
		}
	};

	// Placement settings of the water extractor building.
	struct FWaterPumpAccess : AFGBuildableWaterPump
	{
		static float MinimumDepth(const AFGBuildableWaterPump* Pump)
		{
			return Pump->*(&FWaterPumpAccess::mMinimumDepthForPlacement);
		}
		static FVector DepthTraceOffset(const AFGBuildableWaterPump* Pump)
		{
			return Pump->*(&FWaterPumpAccess::mDepthTraceOriginOffset);
		}
	};

	// AFGBuildableWaterPump::TryFindMissingResource traces this far (cm) past the minimum depth.
	constexpr double WaterSearchExtraCm = 100.0;
	// AFGWaterPumpHologram::CheckMinimumDepth: sweep box half size is a quarter of the clearance size, at least
	// 10 cm, and 10 cm high.
	constexpr double DepthBoxScale = 0.25;
	constexpr double DepthBoxMinHalfCm = 10.0;

	bool bWaterHooksInstalled = false;
	FConfigureActorFunction GOriginalConfigureActor = nullptr;

	// The game requires the snapped water when configuring the built extractor (check, crashes); a designer
	// extractor has none, so it gets only the building setup. A blueprint-built extractor finds its water itself in
	// BeginPlay (TryFindMissingResource).
	void ConfigureExtractorActor(const AFGResourceExtractorHologram* Self, AFGBuildable* Buildable)
	{
		if (!Self->IsA<AFGWaterPumpHologram>()
			|| FWaterHologramAccess::SnappedResource(const_cast<AFGResourceExtractorHologram*>(Self)).GetObject())
		{
			GOriginalConfigureActor(Self, Buildable);
			return;
		}
		FWaterHologramAccess::BuildableConfigureActor(Self, Buildable);
		UE_LOG(LogBetterBlueprinters, Verbose, TEXT("Built %s without water (Blueprint Designer)"), *GetNameSafe(Buildable));
	}

	// Last logged water decision of a blueprint hologram, so the Detailed log gets one line per change.
	TWeakObjectPtr<const AFGBlueprintHologram> GLastWaterHologram;
	int32 GLastWaterFailures = -1;

	bool IsInsideDesigner(const AFGHologram* Hologram)
	{
		AFGBlueprintSubsystem* Subsystem = AFGBlueprintSubsystem::Get(Hologram->GetWorld());
		return Subsystem && Subsystem->IsLocationInsideABlueprintDesigner(Hologram->GetActorLocation()) != nullptr;
	}

	enum class EWaterResult : uint8
	{
		Ok,
		NoWater,
		TooShallow,
	};

	// The water a built extractor at Transform would take: AFGBuildableWaterPump::TryFindMissingResource's trace.
	AActor* FindWater(const UWorld* World, const AFGBuildableWaterPump* Pump, const FTransform& Transform, const AActor* Ignored)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BBRWaterSearch), false, Ignored);
		Params.bFindInitialOverlaps = true;
		Params.bIgnoreBlocks = true;
		const FVector Start = Transform.GetLocation() + Transform.TransformVector(FWaterPumpAccess::DepthTraceOffset(Pump));
		const FVector End = Start - FVector(0.0, 0.0, FWaterPumpAccess::MinimumDepth(Pump) + WaterSearchExtraCm);
		TArray<FHitResult> Hits;
		World->LineTraceMultiByObjectType(Hits, Start, End, FCollisionObjectQueryParams::DefaultObjectQueryParam, Params);
		for (const FHitResult& Hit : Hits)
		{
			AActor* Actor = Hit.GetActor();
			IFGExtractableResourceInterface* Resource = Cast<IFGExtractableResourceInterface>(Actor);
			if (!Resource || Resource->IsOccupied())
			{
				continue;
			}
			TScriptInterface<IFGExtractableResourceInterface> ResourceInterface;
			ResourceInterface.SetObject(Actor);
			ResourceInterface.SetInterface(Resource);
			if (Pump->IsAllowedOnResource(ResourceInterface))
			{
				return Actor;
			}
		}
		return nullptr;
	}

	// AFGWaterPumpHologram::CheckMinimumDepth: nothing but Water's kind or a river within the minimum depth below.
	bool IsDeepEnough(const UWorld* World, const AFGBuildableWaterPump* Pump, const FTransform& Transform, const AActor* Water,
		const AActor* Ignored, FString& OutBlocker)
	{
		TArray<FFGClearanceData> Clearance;
		Pump->GetClearanceData_Implementation(Clearance);
		double HalfX = DepthBoxMinHalfCm;
		double HalfY = DepthBoxMinHalfCm;
		for (const FFGClearanceData& Entry : Clearance)
		{
			const FVector Size = Entry.GetTransformedClearanceBox().GetSize();
			HalfX = FMath::Max(HalfX, Size.X * DepthBoxScale);
			HalfY = FMath::Max(HalfY, Size.Y * DepthBoxScale);
		}
		const FCollisionShape Shape = FCollisionShape::MakeBox(FVector(HalfX, HalfY, DepthBoxMinHalfCm));

		FCollisionQueryParams Params(FCollisionQueryParams::DefaultQueryParam);
		Params.AddIgnoredActor(Ignored);
		const FVector Start = Transform.GetLocation() + Transform.TransformVector(FWaterPumpAccess::DepthTraceOffset(Pump));
		const FVector End = Start - FVector(0.0, 0.0, FWaterPumpAccess::MinimumDepth(Pump));
		TArray<FHitResult> Hits;
		World->SweepMultiByChannel(Hits, Start, End, Transform.GetRotation(), ECC_WorldStatic, Shape, Params);
		for (const FHitResult& Hit : Hits)
		{
			const AActor* Actor = Hit.GetActor();
			if (!Actor || Actor->IsA<AFGRiver>() || Actor->IsA(Water->GetClass()))
			{
				continue;
			}
			OutBlocker = GetNameSafe(Actor->GetClass());
			return false;
		}
		return true;
	}

	EWaterResult CheckWater(const AFGBlueprintHologram* Hologram, const AFGBuildableWaterPump* Pump, const FTransform& Transform,
		FString& OutBlocker)
	{
		const UWorld* World = Hologram->GetWorld();
		const AActor* Water = FindWater(World, Pump, Transform, Hologram);
		if (!Water)
		{
			return EWaterResult::NoWater;
		}
		return IsDeepEnough(World, Pump, Transform, Water, Hologram, OutBlocker) ? EWaterResult::Ok : EWaterResult::TooShallow;
	}

	// Outside designers every water extractor in the blueprint must stand where one could be built by hand.
	void CheckBlueprintWater(AFGBlueprintHologram* Hologram)
	{
		if (Hologram->GetBlueprintDesigner())
		{
			return;
		}
		int32 Pumps = 0;
		int32 Failures = 0;
		bool bNoWater = false;
		bool bTooShallow = false;
		FString FirstFailure;
		for (const TPair<TObjectPtr<AFGBuildable>, TObjectPtr<USceneComponent>>& Pair : Hologram->mBuildableToNewRoot)
		{
			const AFGBuildableWaterPump* Pump = Cast<AFGBuildableWaterPump>(Pair.Key);
			const USceneComponent* Root = Pair.Value;
			if (!Pump || !Root)
			{
				continue;
			}
			++Pumps;
			FString Blocker;
			const FTransform Transform = Root->GetComponentTransform();
			const EWaterResult Result = CheckWater(Hologram, Pump, Transform, Blocker);
			if (Result == EWaterResult::Ok)
			{
				continue;
			}
			bNoWater |= Result == EWaterResult::NoWater;
			bTooShallow |= Result == EWaterResult::TooShallow;
			if (Failures++ == 0)
			{
				FirstFailure = Result == EWaterResult::NoWater
					? FString::Printf(TEXT("no water below %s"), *Transform.GetLocation().ToCompactString())
					: FString::Printf(TEXT("%s within the minimum depth below %s"), *Blocker, *Transform.GetLocation().ToCompactString());
			}
		}
		if (Pumps == 0)
		{
			return;
		}
		if (bNoWater)
		{
			Hologram->AddConstructDisqualifier(UFGCDNeedsWaterVolume::StaticClass());
		}
		if (bTooShallow)
		{
			Hologram->AddConstructDisqualifier(UFGCDResourceIsTooShallow::StaticClass());
		}

		if (UE_LOG_ACTIVE(LogBetterBlueprinters, Verbose) && (GLastWaterHologram.Get() != Hologram || GLastWaterFailures != Failures))
		{
			GLastWaterHologram = Hologram;
			GLastWaterFailures = Failures;
			if (Failures == 0)
			{
				UE_LOG(LogBetterBlueprinters, Verbose, TEXT("Blueprint %s: all %d water extractors over deep enough water"),
					*Hologram->mBlueprintDescName, Pumps);
			}
			else
			{
				UE_LOG(LogBetterBlueprinters, Verbose, TEXT("Blueprint %s: %d of %d water extractors refused; first: %s"),
					*Hologram->mBlueprintDescName, Failures, Pumps, *FirstFailure);
			}
		}
	}
}

void FBBRWaterExtractors::InstallHooks()
{
	if (WITH_EDITOR || bWaterHooksInstalled)
	{
		return;
	}
	bWaterHooksInstalled = true;

	// The game marks water extractor holograms as not allowed in designers (its designer blacklist) right here.
	SUBSCRIBE_METHOD_AFTER(AFGHologram::SpawnHologramFromRecipe, [](AFGHologram* const& Hologram, TSubclassOf<UFGRecipe> Recipe,
		AActor* Owner, const FVector& Location, APawn* Instigator, const TFunction<void(AFGHologram*)>& PreSpawn)
	{
		if (Hologram && Hologram->IsA<AFGWaterPumpHologram>())
		{
			FWaterHologramAccess::CanBePlacedInDesigner(Hologram) = true;
		}
	});

	// In a designer the extractor places like any machine: no snapping down to water under the designer.
	SUBSCRIBE_UOBJECT_METHOD(AFGWaterPumpHologram, PostHologramPlacement, [](auto& Scope, AFGWaterPumpHologram* Self,
		const FHitResult& HitResult, bool bCallForChildren)
	{
		if (!IsInsideDesigner(Self))
		{
			return;
		}
		Scope.Cancel();
		Self->AFGBuildableHologram::PostHologramPlacement(HitResult, bCallForChildren);
		FWaterHologramAccess::SnappedResource(Self) = nullptr;
	});

	// In a designer only the ordinary building checks apply; water and depth are checked when the blueprint is placed.
	SUBSCRIBE_UOBJECT_METHOD(AFGWaterPumpHologram, CheckValidPlacement, [](auto& Scope, AFGWaterPumpHologram* Self)
	{
		if (!Self->GetBlueprintDesigner())
		{
			return;
		}
		Scope.Cancel();
		FWaterHologramAccess::BuildableCheckValidPlacement(Self);
	});

	// ConfigureActor is protected, so the SML macros can't name it; the hook is registered directly, the water
	// extractor hologram's default object resolving the virtual call.
	FNativeHookManagerInternal::RegisterHookFunction(TEXT("AFGResourceExtractorHologram::ConfigureActor"),
		ConvertFunctionPointer(FWaterHologramAccess::ConfigureActorMethod()), GetDefault<AFGWaterPumpHologram>(),
		reinterpret_cast<void*>(&ConfigureExtractorActor), reinterpret_cast<void**>(&GOriginalConfigureActor));

	SUBSCRIBE_UOBJECT_METHOD_AFTER(AFGBlueprintHologram, PostHologramPlacement, [](AFGBlueprintHologram* Self,
		const FHitResult& HitResult, bool bCallForChildren)
	{
		CheckBlueprintWater(Self);
	});

	UE_LOG(LogBetterBlueprinters, Log, TEXT("Water extractor hooks installed"));
}
