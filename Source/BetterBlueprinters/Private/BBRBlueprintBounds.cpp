#include "BBRBlueprintBounds.h"

#include "BetterBlueprinters.h"
#include "Buildables/FGBuildable.h"
#include "FGBlueprintSubsystem.h"
#include "FGBuildableBeam.h"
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
	};

	// A beam axis whose largest component is below this is diagonal (about 0.8 degrees off every blueprint axis).
	constexpr double AxisAlignedDot = 0.9999;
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

	// Centre line of a beam's clearance box in hologram space: beams run along the box's local Z.
	void BeamCentreLine(const FFGClearanceData& Entry, FVector& OutStart, FVector& OutEnd)
	{
		const FVector Centre = Entry.ClearanceBox.GetCenter();
		OutStart = Entry.RelativeTransform.TransformPosition(FVector(Centre.X, Centre.Y, Entry.ClearanceBox.Min.Z));
		OutEnd = Entry.RelativeTransform.TransformPosition(FVector(Centre.X, Centre.Y, Entry.ClearanceBox.Max.Z));
	}

	bool IsDiagonal(const FVector& Start, const FVector& End)
	{
		const FVector Axis = (End - Start).GetSafeNormal();
		return !Axis.IsZero() && Axis.GetAbsMax() < AxisAlignedDot;
	}

	// Recomputes the bounds BeginPlay just stored, with diagonal beams counted by their centre line. Leaves the game's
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
		TArray<bool> IsBeamEntry;
		IsBeamEntry.Reserve(Clearance.Num());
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
			const bool bBeam = Buildable->IsA<AFGBuildableBeam>();
			for (int32 Index = 0; Index < Scratch.Num(); ++Index)
			{
				IsBeamEntry.Add(bBeam);
			}
		}
		if (IsBeamEntry.Num() != Clearance.Num())
		{
			UE_LOG(LogBetterBlueprinters, Warning,
				TEXT("Blueprint %s bounds: %d clearance boxes but its %d buildings give %d, game bounds kept"),
				*Hologram->mBlueprintDescName, Clearance.Num(), Buildables.Num(), IsBeamEntry.Num());
			return;
		}

		FBox GameUnion(ForceInit);
		FBox CentreLineUnion(ForceInit);
		int32 DiagonalBoxes = 0;
		for (int32 Index = 0; Index < Clearance.Num(); ++Index)
		{
			const FFGClearanceData& Entry = Clearance[Index];
			if (!Entry.IsValid())
			{
				continue;
			}
			const FBox Box = Entry.GetTransformedClearanceBox();
			GameUnion += Box;
			if (IsBeamEntry[Index])
			{
				FVector Start, End;
				BeamCentreLine(Entry, Start, End);
				if (IsDiagonal(Start, End))
				{
					CentreLineUnion += Start;
					CentreLineUnion += End;
					++DiagonalBoxes;
					continue;
				}
			}
			CentreLineUnion += Box;
		}
		if (DiagonalBoxes == 0 || !GameUnion.IsValid)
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
			TEXT("Blueprint %s bounds: %d diagonal beam boxes counted by centre line, %.0fx%.0fx%.0f cm -> %.0fx%.0fx%.0f cm"),
			*Hologram->mBlueprintDescName, DiagonalBoxes, OldSize.X, OldSize.Y, OldSize.Z, NewSize.X, NewSize.Y, NewSize.Z);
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
