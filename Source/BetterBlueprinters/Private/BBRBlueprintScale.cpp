#include "BBRBlueprintScale.h"

#include "BetterBlueprinters.h"
#include "BlueprintArchiveObjectTOCProxy.h"
#include "FGActorSaveHeaderTypes.h"
#include "FGBlueprintSubsystem.h"
#include "FGFactoryBlueprintTypes.h"
#include "GameFramework/Actor.h"
#include "Patching/NativeHookManager.h"
#include "SaveCustomVersion.h"
#include "Serialization/ArchiveProxy.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace
{
	using FTOCProxy = FBlueprintArchiveObjectTOCProxy;
	using FTOCSerializeMethod = FArchive& (FTOCProxy::*)(UObject*&);
	using FTOCSerializeFunction = FArchive& (*)(FTOCProxy*, UObject*&);
	using FBlueprintWriter = TMemoryWriter<32>;

	// Names the game's blueprint archives report: the writer has no name of its own, so it names its index size.
	const TCHAR* const WriterName = TEXT("FMemoryWriter4");
	const TCHAR* const ReaderName = TEXT("FMemoryReader");

	// An actor record ends with the header's scale (3 floats) and its WasPlacedInLevel flag (uint32).
	constexpr int64 ScaleFromRecordEnd = 3 * sizeof(float) + sizeof(uint32);
	// Lower bound of an actor record: actor flag, NeedTransform, the transform (10 floats) and WasPlacedInLevel; the
	// object header adds its strings.
	constexpr int64 MinActorRecordBytes = 4 + 4 + 10 * sizeof(float) + 4;

	// FArchiveProxy and TMemoryWriter keep these protected.
	struct FProxyAccess : FArchiveProxy
	{
		static FArchive& Inner(FArchiveProxy& Proxy) { return static_cast<FProxyAccess&>(Proxy).InnerArchive; }
	};
	struct FWriterAccess : FBlueprintWriter
	{
		static TArray<uint8>& GetBytes(FBlueprintWriter& Writer) { return static_cast<FWriterAccess&>(Writer).Bytes; }
	};

	FTOCSerializeFunction GOriginalSerialize = nullptr;

	// Scale of the actor the blueprint load is about to spawn; the next AActor::FinishSpawning on this thread takes it.
	thread_local bool GHasPendingScale = false;
	thread_local FVector GPendingScale = FVector::OneVector;

	// Scaled buildings written since the last blueprint file was written, and spawned during the current load.
	thread_local int32 GSavedScaled = 0;
	thread_local int32 GLoadedScaled = 0;

	bool bLoggedUnknownWriter = false;
	bool bLoggedUnknownReader = false;
	bool bScaleHooksInstalled = false;

	bool IsScaled(const FVector& Scale)
	{
		return !Scale.ContainsNaN() && Scale.GetAbsMin() > KINDA_SMALL_NUMBER && !Scale.Equals(FVector::OneVector, KINDA_SMALL_NUMBER);
	}

	// Reads the scale in the actor record at Reader's position, then puts Reader back. False for other records.
	bool PeekActorScale(FArchive& Reader, FVector& OutScale)
	{
		if (Reader.IsError())
		{
			return false;
		}
		const int64 Start = Reader.Tell();
		bool bIsActor = false;
		Reader << bIsActor;
		bool bRead = false;
		if (bIsActor && !Reader.IsError())
		{
			FActorSaveHeader Header;
			Header.Serialize(Reader, Reader.CustomVer(FSaveCustomVersion::GUID));
			if (!Reader.IsError())
			{
				OutScale = FVector(Header.Transform.GetScale3D());
				bRead = true;
			}
		}
		if (Reader.IsError())
		{
			Reader.ClearError();
		}
		Reader.Seek(Start);
		return bRead;
	}

	// Replaces the (1,1,1) scale the game wrote at the end of the actor record from Start to the writer's position.
	bool WriteRecordScale(FArchive& Archive, int64 Start, const FVector& Scale)
	{
		if (Archive.GetArchiveName() != WriterName)
		{
			if (!bLoggedUnknownWriter)
			{
				bLoggedUnknownWriter = true;
				UE_LOG(LogBetterBlueprinters, Warning, TEXT("Blueprint save uses archive %s, not %s; building scale is not saved"),
					*Archive.GetArchiveName(), WriterName);
			}
			return false;
		}
		TArray<uint8>& Bytes = FWriterAccess::GetBytes(static_cast<FBlueprintWriter&>(Archive));
		const int64 End = Archive.Tell();
		if (Start < 0 || End - Start < MinActorRecordBytes || End > Bytes.Num())
		{
			return false;
		}
		uint32 ActorFlag = 0;
		float Written[3];
		FMemory::Memcpy(&ActorFlag, &Bytes[Start], sizeof(ActorFlag));
		FMemory::Memcpy(Written, &Bytes[End - ScaleFromRecordEnd], sizeof(Written));
		if (ActorFlag != 1 || Written[0] != 1.0f || Written[1] != 1.0f || Written[2] != 1.0f)
		{
			UE_LOG(LogBetterBlueprinters, Warning, TEXT("Blueprint actor record has an unexpected layout (flag %u, scale %f %f %f); building scale not saved"),
				ActorFlag, Written[0], Written[1], Written[2]);
			return false;
		}
		const float Scaled[3] = { static_cast<float>(Scale.X), static_cast<float>(Scale.Y), static_cast<float>(Scale.Z) };
		FMemory::Memcpy(&Bytes[End - ScaleFromRecordEnd], Scaled, sizeof(Scaled));
		return true;
	}

	FArchive& SerializeRecord(FTOCProxy* Self, UObject*& Object)
	{
		FArchive& Inner = FProxyAccess::Inner(*Self);

		if (Inner.IsLoading())
		{
			FVector Scale = FVector::OneVector;
			bool bScaled = false;
			if (Inner.GetArchiveName() == ReaderName)
			{
				bScaled = PeekActorScale(Inner, Scale) && IsScaled(Scale);
			}
			else if (!bLoggedUnknownReader)
			{
				bLoggedUnknownReader = true;
				UE_LOG(LogBetterBlueprinters, Warning, TEXT("Blueprint load uses archive %s, not %s; building scale is not loaded"),
					*Inner.GetArchiveName(), ReaderName);
			}
			GHasPendingScale = bScaled;
			GPendingScale = Scale;
			FArchive& Result = GOriginalSerialize(Self, Object);
			if (bScaled && !GHasPendingScale)
			{
				++GLoadedScaled;
				UE_LOG(LogBetterBlueprinters, Verbose, TEXT("Spawned %s with scale %s"), *GetNameSafe(Object), *Scale.ToCompactString());
			}
			GHasPendingScale = false;
			return Result;
		}

		const AActor* Actor = Cast<AActor>(Object);
		const FVector Scale = Actor ? Actor->GetActorScale3D() : FVector::OneVector;
		if (!Inner.IsSaving() || !IsScaled(Scale))
		{
			return GOriginalSerialize(Self, Object);
		}
		const int64 Start = Inner.Tell();
		FArchive& Result = GOriginalSerialize(Self, Object);
		if (WriteRecordScale(Inner, Start, Scale))
		{
			++GSavedScaled;
			UE_LOG(LogBetterBlueprinters, Verbose, TEXT("Saved %s with scale %s"), *GetNameSafe(Actor), *Scale.ToCompactString());
		}
		return Result;
	}
}

void FBBRBlueprintScale::InstallHooks()
{
	if (WITH_EDITOR || bScaleHooksInstalled)
	{
		return;
	}
	bScaleHooksInstalled = true;

	// Every object of a blueprint passes through this when it is saved or loaded. The SML hook macros can't hook a
	// function returning a reference, so the hook is registered directly; the instance resolves the virtual call. Its
	// archive is a reader: the constructor asks it for the save version, which asserts on an archive that saves.
	{
		const TArray<uint8> SampleBytes;
		FMemoryReader SampleReader(SampleBytes);
		FTOCProxy Sample(SampleReader, nullptr, FTransform::Identity);
		const FMemberFunctionPointer Method = ConvertFunctionPointer(static_cast<FTOCSerializeMethod>(&FTOCProxy::operator<<));
		FNativeHookManagerInternal::RegisterHookFunction(TEXT("FBlueprintArchiveObjectTOCProxy::operator<<"), Method, &Sample,
			reinterpret_cast<void*>(&SerializeRecord), reinterpret_cast<void**>(&GOriginalSerialize));
	}

	// Gives a blueprint building its saved scale as it is constructed.
	SUBSCRIBE_METHOD(AActor::FinishSpawning, [](auto& Scope, AActor* Self, const FTransform& Transform, bool bIsDefaultTransform,
		const FComponentInstanceDataCache* InstanceDataCache, ESpawnActorScaleMethod ScaleMethod)
	{
		if (!GHasPendingScale)
		{
			return;
		}
		GHasPendingScale = false;
		FTransform Scaled = Transform;
		Scaled.SetScale3D(Transform.GetScale3D() * GPendingScale);
		Scope(Self, Scaled, bIsDefaultTransform, InstanceDataCache, ScaleMethod);
	});

	SUBSCRIBE_METHOD(AFGBlueprintSubsystem::LoadStoredBlueprint, [](auto& Scope, AFGBlueprintSubsystem* Self, UFGBlueprintDescriptor* Descriptor,
		const FTransform& Origin, TArray<AFGBuildable*>& OutSpawned, bool bUseBlueprintWorld, AFGBuildableBlueprintDesigner* Designer,
		APawn* Instigator, AFGBlueprintProxy* Proxy, const TFunction<void(AFGBuildable*, int32)>& PostSerialize, const TFunction<void()>& PreBeginPlay)
	{
		GLoadedScaled = 0;
	});

	SUBSCRIBE_METHOD_AFTER(AFGBlueprintSubsystem::LoadStoredBlueprint, [](AFGBlueprintSubsystem* Self, UFGBlueprintDescriptor* Descriptor,
		const FTransform& Origin, TArray<AFGBuildable*>& OutSpawned, bool bUseBlueprintWorld, AFGBuildableBlueprintDesigner* Designer,
		APawn* Instigator, AFGBlueprintProxy* Proxy, const TFunction<void(AFGBuildable*, int32)>& PostSerialize, const TFunction<void()>& PreBeginPlay)
	{
		if (GLoadedScaled > 0)
		{
			const TCHAR* Target = bUseBlueprintWorld ? TEXT("for the hologram") : Designer ? TEXT("into a designer") : TEXT("into the world");
			UE_LOG(LogBetterBlueprinters, Log, TEXT("Loaded %s %s: %d of %d buildings scaled"), *GetNameSafe(Descriptor), Target,
				GLoadedScaled, OutSpawned.Num());
		}
		GLoadedScaled = 0;
	});

	// Runs after a blueprint's objects are written, once per save.
	SUBSCRIBE_METHOD(AFGBlueprintSubsystem::WriteBlueprintToDisk, [](auto& Scope, AFGBlueprintSubsystem* Self, const FBlueprintRecord& Record)
	{
		if (GSavedScaled > 0)
		{
			UE_LOG(LogBetterBlueprinters, Log, TEXT("Saved blueprint %s with %d scaled buildings"), *Record.BlueprintName, GSavedScaled);
		}
		GSavedScaled = 0;
	});

	UE_LOG(LogBetterBlueprinters, Log, TEXT("Blueprint building scale hooks installed"));
}
