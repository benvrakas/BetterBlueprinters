#include "BBRDesignerRules.h"

#include "BBRSubsystem.h"
#include "BetterBlueprinters.h"
#include "Buildables/FGBuildableBlueprintDesigner.h"
#include "FGBlueprintSubsystem.h"
#include "FGFactoryBlueprintTypes.h"
#include "FGPlayerController.h"
#include "Hologram/FGBlueprintHologram.h"
#include "Hologram/FGHologram.h"
#include "Patching/NativeHookManager.h"

namespace
{
	using FDesigner = AFGBuildableBlueprintDesigner;

	// Slack the game adds around the designer box in IsLocationInsideDesigner.
	constexpr double EdgeTolerance = FDesigner::INTERSECT_THICKNESS;

	// A blueprint load in progress: everything it spawns belongs to Designer, whose load origin moves by LocalShift.
	struct FLoadScope
	{
		TWeakObjectPtr<FDesigner> Designer;
		FVector LocalShift = FVector::ZeroVector;
		bool bActive = false;
	};
	FLoadScope GLoadScope;

	// Last logged edge decision, so the log gets one line per change instead of one per frame. The game checks
	// clearance on worker threads.
	FCriticalSection GLastDecisionLock;
	TWeakObjectPtr<const AFGHologram> GLastHologram;
	TWeakObjectPtr<const FDesigner> GLastDesigner;
	int32 GLastOutside = -1;

	// Half a tile on each horizontal axis whose tile counts differ by an odd number, so the loaded floor grid lines
	// up with the designer's.
	FVector GridShift(const FIntVector& DesignerTiles, const FIntVector& BlueprintTiles)
	{
		const double ShiftX = (DesignerTiles.X - BlueprintTiles.X) % 2 != 0 ? -FDesigner::HALF_TILE_SIZE : 0.0;
		const double ShiftY = (DesignerTiles.Y - BlueprintTiles.Y) % 2 != 0 ? -FDesigner::HALF_TILE_SIZE : 0.0;
		return FVector(ShiftX, ShiftY, 0.0);
	}

	bool Fits(const FIntVector& Blueprint, const FIntVector& Designer)
	{
		return Blueprint.X > 0 && Blueprint.Y > 0 && Blueprint.Z > 0
			&& Blueprint.X <= Designer.X && Blueprint.Y <= Designer.Y && Blueprint.Z <= Designer.Z;
	}

	void LogEdgeDecision(const AFGHologram* Hologram, const FDesigner* Designer, int32 Outside, int32 Total, const FString& FirstOutside)
	{
		if (!UE_LOG_ACTIVE(LogBetterBlueprinters, Verbose))
		{
			return;
		}
		{
			FScopeLock Lock(&GLastDecisionLock);
			if (GLastHologram.Get() == Hologram && GLastDesigner.Get() == Designer && GLastOutside == Outside)
			{
				return;
			}
			GLastHologram = Hologram;
			GLastDesigner = Designer;
			GLastOutside = Outside;
		}
		const double BufferCm = ABBRSubsystem::GetBufferZoneCm(Designer);
		const FIntVector& Tiles = Designer->mDimensions;
		if (Outside == 0)
		{
			UE_LOG(LogBetterBlueprinters, Verbose, TEXT("%s may cross the edge of %s (%dx%dx%d tiles): all %d buildings inside (buffer %.0f cm)"),
				*GetNameSafe(Hologram), *GetNameSafe(Designer), Tiles.X, Tiles.Y, Tiles.Z, Total, BufferCm);
		}
		else
		{
			UE_LOG(LogBetterBlueprinters, Verbose, TEXT("%s refused at the edge of %s (%dx%dx%d tiles): %d of %d buildings outside (buffer %.0f cm); first: %s"),
				*GetNameSafe(Hologram), *GetNameSafe(Designer), Tiles.X, Tiles.Y, Tiles.Z, Outside, Total, BufferCm, *FirstOutside);
		}
	}

	FString DescribeOutside(const UObject* Building, const FTransform& DesignerOffset, const FVector& Location)
	{
		const FVector Local = DesignerOffset.InverseTransformPositionNoScale(Location);
		return FString::Printf(TEXT("%s at %s, designer-local %s"), *GetNameSafe(Building ? Building->GetClass() : nullptr),
			*Location.ToCompactString(), *Local.ToCompactString());
	}

	bool bHooksInstalled = false;
}

bool FBBRDesignerRules::IsInside(const FDesigner* Designer, const FTransform& DesignerOffset, const FVector& Location, double BufferCm)
{
	const FVector Local = DesignerOffset.InverseTransformPositionNoScale(Location);
	const FIntVector& Tiles = Designer->mDimensions;
	const double HalfX = Tiles.X * FDesigner::HALF_TILE_SIZE + EdgeTolerance + BufferCm;
	const double HalfY = Tiles.Y * FDesigner::HALF_TILE_SIZE + EdgeTolerance + BufferCm;
	const double Top = Tiles.Z * FDesigner::TILE_SIZE + EdgeTolerance + BufferCm;
	return FMath::Abs(Local.X) <= HalfX && FMath::Abs(Local.Y) <= HalfY && Local.Z >= -EdgeTolerance && Local.Z <= Top;
}

bool FBBRDesignerRules::MayCrossEdge(const AFGHologram* Hologram, const FDesigner* Designer, int32& OutOutside, int32& OutTotal,
	FString& OutFirstOutside)
{
	OutOutside = 0;
	OutTotal = 0;
	const double BufferCm = ABBRSubsystem::GetBufferZoneCm(Designer);
	FTransform Offset;
	Designer->GetOffsetTransform(Offset);

	if (const AFGBlueprintHologram* Blueprint = Cast<AFGBlueprintHologram>(Hologram))
	{
		for (const TPair<TObjectPtr<AFGBuildable>, TObjectPtr<USceneComponent>>& Pair : Blueprint->mBuildableToNewRoot)
		{
			++OutTotal;
			const USceneComponent* Root = Pair.Value;
			if (!Root)
			{
				if (OutOutside++ == 0)
				{
					OutFirstOutside = FString::Printf(TEXT("%s without a root"), *GetNameSafe(Pair.Key ? Pair.Key->GetClass() : nullptr));
				}
				continue;
			}
			const FVector Location = Root->GetComponentLocation();
			if (!IsInside(Designer, Offset, Location, BufferCm) && OutOutside++ == 0)
			{
				OutFirstOutside = DescribeOutside(Pair.Key, Offset, Location);
			}
		}
		// A blueprint hologram without its buildings can't be checked piece by piece.
		if (OutTotal == 0)
		{
			OutOutside = 1;
			OutFirstOutside = TEXT("no buildings in the blueprint hologram");
		}
		return OutOutside == 0;
	}

	OutTotal = 1;
	const FVector Location = Hologram->GetActorLocation();
	if (!IsInside(Designer, Offset, Location, BufferCm))
	{
		OutOutside = 1;
		OutFirstOutside = DescribeOutside(Hologram, Offset, Location);
	}
	return OutOutside == 0;
}

void FBBRDesignerRules::InstallHooks()
{
	if (WITH_EDITOR || bHooksInstalled)
	{
		return;
	}
	bHooksInstalled = true;

	// Widens the designer's inside test by the buffer zone. Building membership, blueprint loading and the beam and
	// pillar edge checks all use this test.
	SUBSCRIBE_METHOD(FDesigner::IsLocationInsideDesigner, [](auto& Scope, const FDesigner* Self, const FVector& Location)
	{
		if (Scope(Self, Location))
		{
			return;
		}
		const double BufferCm = ABBRSubsystem::GetBufferZoneCm(Self);
		if (BufferCm <= 0.0)
		{
			return;
		}
		FTransform Offset;
		Self->GetOffsetTransform(Offset);
		if (IsInside(Self, Offset, Location, BufferCm))
		{
			Scope.Override(true);
		}
	});

	// Lets a hologram overlap a designer's edge when every building it places is inside the designer.
	SUBSCRIBE_UOBJECT_METHOD(AFGHologram, ShouldIgnoreClearanceCheckForActor, [](auto& Scope, const AFGHologram* Self, AActor* Actor)
	{
		if (Scope(Self, Actor))
		{
			return;
		}
		const FDesigner* Designer = Cast<FDesigner>(Actor);
		if (!Designer || !Self)
		{
			return;
		}
		int32 Outside = 0;
		int32 Total = 0;
		FString FirstOutside;
		const bool bMayCross = MayCrossEdge(Self, Designer, Outside, Total, FirstOutside);
		LogEdgeDecision(Self, Designer, Outside, Total, FirstOutside);
		if (bMayCross)
		{
			Scope.Override(true);
		}
	});

	// Moves the load origin of a smaller blueprint onto the designer's floor grid.
	SUBSCRIBE_METHOD_AFTER(FDesigner::GetOffsetTransform, [](const FDesigner* Self, FTransform& OutTransform)
	{
		if (GLoadScope.bActive && GLoadScope.Designer.Get() == Self && !GLoadScope.LocalShift.IsZero())
		{
			OutTransform.AddToTranslation(OutTransform.GetRotation().RotateVector(GLoadScope.LocalShift));
		}
	});

	// Everything spawned while a blueprint loads into a designer belongs to that designer.
	SUBSCRIBE_METHOD(AFGBlueprintSubsystem::IsLocationInsideABlueprintDesigner, [](auto& Scope, AFGBlueprintSubsystem* Self, const FVector& Location)
	{
		if (GLoadScope.bActive && GLoadScope.Designer.IsValid())
		{
			Scope.Override(GLoadScope.Designer.Get());
		}
	});

	// Loads blueprints smaller than the designer, and keeps every loaded building in the designer.
	SUBSCRIBE_METHOD(FDesigner::LoadBlueprintIntoDesigner, [](auto& Scope, FDesigner* Self, UFGBlueprintDescriptor* Descriptor, AFGPlayerController* Controller)
	{
		if (!Self || !Descriptor || GLoadScope.bActive)
		{
			return;
		}
		const FIntVector DesignerTiles = Self->mDimensions;
		const FIntVector BlueprintTiles = Descriptor->GetDimensionsOnInstance();
		const bool bSmaller = BlueprintTiles != DesignerTiles && Fits(BlueprintTiles, DesignerTiles);

		GLoadScope.Designer = Self;
		GLoadScope.LocalShift = bSmaller ? GridShift(DesignerTiles, BlueprintTiles) : FVector::ZeroVector;
		GLoadScope.bActive = true;
		if (bSmaller)
		{
			Self->mDimensions = BlueprintTiles;
		}

		const EBlueprintDesignerLoadResult Result = Scope(Self, Descriptor, Controller);

		Self->mDimensions = DesignerTiles;
		GLoadScope = FLoadScope();

		UE_LOG(LogBetterBlueprinters, Log, TEXT("Load %s (%dx%dx%d tiles) into %s (%dx%dx%d tiles, %s): result %d%s"),
			*GetNameSafe(Descriptor), BlueprintTiles.X, BlueprintTiles.Y, BlueprintTiles.Z,
			*GetNameSafe(Self), DesignerTiles.X, DesignerTiles.Y, DesignerTiles.Z,
			Self->HasAuthority() ? TEXT("server") : TEXT("client"), static_cast<int32>(Result),
			bSmaller ? *FString::Printf(TEXT(", smaller blueprint, origin shift %s"), *GridShift(DesignerTiles, BlueprintTiles).ToCompactString()) : TEXT(""));
		Scope.Override(Result);
	});

	UE_LOG(LogBetterBlueprinters, Log, TEXT("Blueprint Designer hooks installed"));
}
