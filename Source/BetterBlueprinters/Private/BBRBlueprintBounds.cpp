#include "BBRBlueprintBounds.h"

#include "BetterBlueprinters.h"
#include "Buildables/FGBuildable.h"
#include "FGBlueprintSubsystem.h"
#include "Buildables/FGBuildableConveyorBelt.h"
#include "Buildables/FGBuildableFoundation.h"
#include "Buildables/FGBuildablePoleBase.h"
#include "Buildables/FGBuildableWall.h"
#include "FGClearanceData.h"
#include "Hologram/FGBlueprintHologram.h"
#include "Patching/NativeHookManager.h"

namespace
{
	// Protected members of the blueprint hologram the bounds are built from and written to.
	struct FBoundsAccess : AFGBlueprintHologram
	{
		static FBox& LocalBounds(AFGBlueprintHologram* Hologram) { return Hologram->*(&FBoundsAccess::mLocalBounds); }
		static const TArray<FFGClearanceData>& Clearance(const AFGBlueprintHologram* Hologram)
		{
			return Hologram->*(&FBoundsAccess::mClearanceData);
		}
		static bool AllowsEdgePlacement(const AFGHologram* Hologram)
		{
			return Hologram->*(&FBoundsAccess::mAllowEdgePlacementInDesignerEvenOnIntersect);
		}
	};

	// Bounds closer than this (cm) count as the same.
	constexpr double SameBoundsCm = 0.01;

	bool bBoundsHooksInstalled = false;

	// The game's rounding of the clearance union in AFGBlueprintHologram::BeginPlay: floor at Z 0, centre on the
	// nearest metre, horizontal half sizes up to whole metres (30 cm slack, at least 50 cm), height kept.
	FBox RoundLikeGame(FBox Union)
	{
		Union.Min.Z = 0.0;
		const FVector Half = (Union.Max - Union.Min) * 0.5;
		const auto RoundHalf = [](double Value)
		{
			return Value > 50.0 ? FMath::CeilToDouble((Value - 30.0) * 0.01) * 100.0 : 50.0;
		};
		const FVector RoundedHalf(RoundHalf(Half.X), RoundHalf(Half.Y), Half.Z);
		const FVector Centre(
			FMath::FloorToDouble((Union.Min.X + Union.Max.X) * 0.005 + 0.5) * 100.0,
			FMath::FloorToDouble((Union.Min.Y + Union.Max.Y) * 0.005 + 0.5) * 100.0,
			FMath::FloorToDouble((Union.Min.Z + Union.Max.Z) * 0.005 + 0.5) * 100.0);
		FBox Rounded(Centre - RoundedHalf, Centre + RoundedHalf);
		Rounded.Max.Z -= Rounded.Min.Z;
		Rounded.Min.Z = 0.0;
		return Rounded;
	}

	bool SameBounds(const FBox& A, const FBox& B)
	{
		return A.Min.Equals(B.Min, SameBoundsCm) && A.Max.Equals(B.Max, SameBoundsCm);
	}

	// An architectural piece the game lets sit centred on a designer edge: its hologram class allows edge placement
	// (the flag ShouldIgnoreClearanceCheckForActor reads). Walls and foundations (ramps too) are the tile itself, and
	// belts and poles aren't architecture, so they keep their full box.
	bool IsCentredEdgePiece(const AFGBuildable* Buildable)
	{
		const AFGHologram* HologramDefaults = Buildable->mHologramClass ? Buildable->mHologramClass->GetDefaultObject<AFGHologram>() : nullptr;
		return HologramDefaults && FBoundsAccess::AllowsEdgePlacement(HologramDefaults)
			&& !Buildable->IsA<AFGBuildableWall>() && !Buildable->IsA<AFGBuildableFoundation>()
			&& !Buildable->IsA<AFGBuildableConveyorBelt>() && !Buildable->IsA<AFGBuildablePoleBase>();
	}

	// Centre line of a clearance box in hologram space, along the box's longest local axis (Z on a tie: beams run
	// along Z, pillars stand on it).
	void CentreLine(const FFGClearanceData& Entry, FVector& OutStart, FVector& OutEnd)
	{
		const FBox& Box = Entry.ClearanceBox;
		const FVector Size = Box.GetSize();
		const int32 Axis = Size.Z >= Size.X && Size.Z >= Size.Y ? 2 : Size.X >= Size.Y ? 0 : 1;
		FVector Start = Box.GetCenter();
		FVector End = Start;
		Start[Axis] = Box.Min[Axis];
		End[Axis] = Box.Max[Axis];
		OutStart = Entry.RelativeTransform.TransformPosition(Start);
		OutEnd = Entry.RelativeTransform.TransformPosition(End);
	}

	// Recomputes the bounds BeginPlay just stored, with centred edge pieces counted by their centre line. Leaves the game's
	// bounds when nothing changes or the clearance data can't be matched to its buildings.
	void ApplyCentreLineBounds(AFGBlueprintHologram* Hologram)
	{
		AFGBlueprintSubsystem* Subsystem = AFGBlueprintSubsystem::Get(Hologram->GetWorld());
		if (!Subsystem)
		{
			UE_LOG(LogBetterBlueprinters, Warning, TEXT("Blueprint %s bounds: no blueprint subsystem, game bounds kept"),
				*Hologram->mBlueprintDescName);
			return;
		}

		// LoadBlueprintToOtherWorld appends each blueprint-world building's clearance data in this order.
		const TArray<FFGClearanceData>& Clearance = FBoundsAccess::Clearance(Hologram);
		const TArray<AFGBuildable*>& Buildables = Subsystem->GetBlueprintWorldBuildables();
		TArray<bool> IsEdgeEntry;
		IsEdgeEntry.Reserve(Clearance.Num());
		TArray<FFGClearanceData> Scratch;
		for (const AFGBuildable* Buildable : Buildables)
		{
			if (!Buildable)
			{
				UE_LOG(LogBetterBlueprinters, Warning, TEXT("Blueprint %s bounds: empty building slot, game bounds kept"),
					*Hologram->mBlueprintDescName);
				return;
			}
			Scratch.Reset();
			Buildable->GetClearanceData_Implementation(Scratch);
			const bool bEdgePiece = IsCentredEdgePiece(Buildable);
			for (int32 Index = 0; Index < Scratch.Num(); ++Index)
			{
				IsEdgeEntry.Add(bEdgePiece);
			}
		}
		if (IsEdgeEntry.Num() != Clearance.Num())
		{
			UE_LOG(LogBetterBlueprinters, Warning,
				TEXT("Blueprint %s bounds: %d clearance boxes but its %d buildings give %d, game bounds kept"),
				*Hologram->mBlueprintDescName, Clearance.Num(), Buildables.Num(), IsEdgeEntry.Num());
			return;
		}

		FBox GameUnion(ForceInit);
		FBox CentreLineUnion(ForceInit);
		int32 EdgeBoxes = 0;
		for (int32 Index = 0; Index < Clearance.Num(); ++Index)
		{
			const FFGClearanceData& Entry = Clearance[Index];
			if (!Entry.IsValid())
			{
				continue;
			}
			const FBox Box = Entry.GetTransformedClearanceBox();
			GameUnion += Box;
			if (IsEdgeEntry[Index])
			{
				FVector Start, End;
				CentreLine(Entry, Start, End);
				CentreLineUnion += Start;
				CentreLineUnion += End;
				++EdgeBoxes;
				continue;
			}
			CentreLineUnion += Box;
		}
		if (EdgeBoxes == 0 || !GameUnion.IsValid)
		{
			return;
		}

		FBox& Bounds = FBoundsAccess::LocalBounds(Hologram);
		const FBox GameRounded = RoundLikeGame(GameUnion);
		if (!SameBounds(GameRounded, Bounds))
		{
			UE_LOG(LogBetterBlueprinters, Warning,
				TEXT("Blueprint %s bounds: game box %s differs from its recomputed %s, game bounds kept"),
				*Hologram->mBlueprintDescName, *Bounds.ToString(), *GameRounded.ToString());
			return;
		}

		const FBox NewBounds = RoundLikeGame(CentreLineUnion);
		const FVector OldSize = Bounds.GetSize();
		const FVector NewSize = NewBounds.GetSize();
		UE_LOG(LogBetterBlueprinters, Log,
			TEXT("Blueprint %s bounds: %d edge-piece boxes counted by centre line, %.0fx%.0fx%.0f cm -> %.0fx%.0fx%.0f cm"),
			*Hologram->mBlueprintDescName, EdgeBoxes, OldSize.X, OldSize.Y, OldSize.Z, NewSize.X, NewSize.Y, NewSize.Z);
		UE_LOG(LogBetterBlueprinters, Verbose, TEXT("Blueprint %s bounds: %s -> %s"), *Hologram->mBlueprintDescName,
			*Bounds.ToString(), *NewBounds.ToString());
		Bounds = NewBounds;
	}
}

void FBBRBlueprintBounds::InstallHooks()
{
	if (WITH_EDITOR || bBoundsHooksInstalled)
	{
		return;
	}
	bBoundsHooksInstalled = true;

	// BeginPlay stores the rounded clearance union in mLocalBounds right before this call; everything after it
	// (root alignment, the bounds mesh, snapping, the placed proxy's bounds) reads mLocalBounds.
	SUBSCRIBE_METHOD(AFGBlueprintHologram::AlignBuildableRootWithBounds, [](auto& Scope, AFGBlueprintHologram* Self)
	{
		ApplyCentreLineBounds(Self);
	});

	UE_LOG(LogBetterBlueprinters, Log, TEXT("Blueprint bounds hooks installed"));
}
