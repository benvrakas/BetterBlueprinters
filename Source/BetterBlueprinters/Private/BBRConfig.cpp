#include "BBRConfig.h"

#include "BetterBlueprinters.h"
#include "Configuration/ConfigManager.h"
#include "Configuration/Properties/ConfigPropertyBool.h"
#include "Configuration/Properties/ConfigPropertyFloat.h"
#include "Configuration/Properties/ConfigPropertySection.h"
#include "Configuration/Properties/WidgetExtension/CP_Float.h"
#include "Configuration/Properties/WidgetExtension/CP_Section.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

#define LOCTEXT_NAMESPACE "BetterBlueprinters"

namespace
{
	const TCHAR* BufferZoneKey = TEXT("BufferZoneMeters");
	const TCHAR* DetailedLoggingKey = TEXT("DetailedLogging");
	const TCHAR* SMLPropertyPath = TEXT("/SML/Interface/UI/Menu/Mods/ConfigProperties/");

	FConfigId MakeConfigId()
	{
		FConfigId Id;
		Id.ModReference = TEXT("BetterBlueprinters");
		return Id;
	}

	UConfigManager* FindManager(const UObject* WorldContext)
	{
		const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
		const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		return GameInstance ? GameInstance->GetSubsystem<UConfigManager>() : nullptr;
	}

	template <typename TProperty>
	TProperty* FindProperty(const UObject* WorldContext, const TCHAR* Key)
	{
		const UConfigManager* Manager = FindManager(WorldContext);
		const UConfigPropertySection* Root = Manager ? Manager->GetConfigurationRootSection(MakeConfigId()) : nullptr;
		const TObjectPtr<UConfigProperty>* Found = Root ? Root->SectionProperties.Find(Key) : nullptr;
		return Found ? Cast<TProperty>(Found->Get()) : nullptr;
	}

	// SML's Blueprint subclass of a property class, e.g. BP_ConfigPropertyFloat for UConfigPropertyFloat.
	UClass* LoadEditorClass(const UClass* NativeClass)
	{
		const FString Name = TEXT("BP_") + NativeClass->GetName();
		const FString Path = FString::Printf(TEXT("%s%s.%s_C"), SMLPropertyPath, *Name, *Name);
		UClass* Loaded = LoadClass<UConfigProperty>(nullptr, *Path);
		if (!Loaded || !Loaded->IsChildOf(NativeClass))
		{
			UE_LOG(LogBetterBlueprinters, Warning, TEXT("SML editor class %s not found; that setting won't be editable in the Mods menu"), *Path);
			return nullptr;
		}
		return Loaded;
	}

	UConfigProperty* CloneAs(const UConfigProperty* Source, UClass* EditorClass, UObject* Outer)
	{
		UConfigProperty* Clone = NewObject<UConfigProperty>(Outer, EditorClass, NAME_None, RF_Public);
		for (TFieldIterator<FProperty> It(Source->GetClass()); It; ++It)
		{
			It->CopyCompleteValue_InContainer(Clone, Source);
		}
		return Clone;
	}

	// Range of the buffer zone widget; SML defaults to a 0 to 1 text box.
	void ConfigureWidget(const FString& Key, UConfigProperty* Property)
	{
		if (UCP_Float* Float = Cast<UCP_Float>(Property); Float && Key == BufferZoneKey)
		{
			Float->MinValue = 0.0f;
			Float->MaxValue = UBBRConfig::MaxBufferZoneMeters;
		}
	}
}

UBBRConfig::UBBRConfig()
{
	ConfigId = MakeConfigId();
	DisplayName = LOCTEXT("ConfigName", "Better Blueprinters");
	Description = LOCTEXT("ConfigDescription", "Blueprint Designer rules. The host's or server's settings apply to everyone in the game.");
	RootSection = CreateDefaultSubobject<UConfigPropertySection>(TEXT("RootSection"));

	UConfigPropertyFloat* BufferZone = CreateDefaultSubobject<UConfigPropertyFloat>(TEXT("BufferZone"));
	BufferZone->DisplayName = LOCTEXT("BufferZone", "Buffer zone (m)");
	BufferZone->Tooltip = LOCTEXT("BufferZoneTip", "Extra space around each Blueprint Designer, in meters (0 to 32, default 8), on all four sides and above. Buildings whose center is in this zone count as inside the designer: they can be built there, they become part of the designer, and they are saved into the blueprint. 0 keeps the designer's own size. In multiplayer the host's or server's value applies; a dedicated server's admins can change it from their own Mods menu.");
	BufferZone->DefaultValue = UBBRConfig::DefaultBufferZoneMeters;
	BufferZone->Value = UBBRConfig::DefaultBufferZoneMeters;
	RootSection->SectionProperties.Add(BufferZoneKey, BufferZone);

	UConfigPropertyBool* DetailedLogging = CreateDefaultSubobject<UConfigPropertyBool>(TEXT("DetailedLogging"));
	DetailedLogging->DisplayName = LOCTEXT("DetailedLogging", "Detailed log");
	DetailedLogging->Tooltip = LOCTEXT("DetailedLoggingTip", "Write each designer edge decision to FactoryGame.log: which building was outside the designer and where. Useful for bug reports.");
	DetailedLogging->DefaultValue = false;
	DetailedLogging->Value = false;
	RootSection->SectionProperties.Add(DetailedLoggingKey, DetailedLogging);
}

float UBBRConfig::ReadBufferZoneMeters(const UObject* WorldContext)
{
	const UConfigPropertyFloat* BufferZone = FindProperty<UConfigPropertyFloat>(WorldContext, BufferZoneKey);
	return BufferZone ? FMath::Clamp(BufferZone->Value, 0.0f, MaxBufferZoneMeters) : DefaultBufferZoneMeters;
}

bool UBBRConfig::ReadDetailedLogging(const UObject* WorldContext)
{
	const UConfigPropertyBool* DetailedLogging = FindProperty<UConfigPropertyBool>(WorldContext, DetailedLoggingKey);
	return DetailedLogging && DetailedLogging->Value;
}

float UBBRConfig::WriteBufferZoneMeters(const UObject* WorldContext, float Meters)
{
	UConfigPropertyFloat* BufferZone = FindProperty<UConfigPropertyFloat>(WorldContext, BufferZoneKey);
	if (!BufferZone || !FMath::IsFinite(Meters))
	{
		return -1.0f;
	}
	BufferZone->Value = FMath::Clamp(Meters, 0.0f, MaxBufferZoneMeters);
	BufferZone->MarkDirty();
	if (UConfigManager* Manager = FindManager(WorldContext))
	{
		Manager->MarkConfigurationDirty(MakeConfigId());
	}
	return BufferZone->Value;
}

void UBBRConfig::ApplyLogging(bool bDetailedLogging)
{
	static const ELogVerbosity::Type StartupVerbosity = LogBetterBlueprinters.GetVerbosity();
	const ELogVerbosity::Type Wanted = bDetailedLogging
		? static_cast<ELogVerbosity::Type>(FMath::Max<int32>(StartupVerbosity, ELogVerbosity::Verbose))
		: StartupVerbosity;
	if (LogBetterBlueprinters.GetVerbosity() != Wanted)
	{
		LogBetterBlueprinters.SetVerbosity(Wanted);
	}
}

void UBBRConfig::UseSMLEditorClasses()
{
	UBBRConfig* Defaults = GetMutableDefault<UBBRConfig>();
	UConfigPropertySection* OldRoot = Defaults->RootSection;
	UClass* SectionClass = OldRoot ? LoadEditorClass(UConfigPropertySection::StaticClass()) : nullptr;
	if (!SectionClass || OldRoot->GetClass() == SectionClass)
	{
		return;
	}

	UConfigPropertySection* NewRoot = Cast<UConfigPropertySection>(CloneAs(OldRoot, SectionClass, Defaults));
	NewRoot->SectionProperties.Reset();
	if (UCP_Section* EditorSection = Cast<UCP_Section>(NewRoot))
	{
		EditorSection->WidgetType = ECP_SectionWidgetType::CPS_Vertical;
		EditorSection->HasHeader = false;
	}
	for (const TPair<FString, TObjectPtr<UConfigProperty>>& Pair : OldRoot->SectionProperties)
	{
		UConfigProperty* Old = Pair.Value;
		UClass* EditorClass = Old ? LoadEditorClass(Old->GetClass()) : nullptr;
		if (!EditorClass)
		{
			NewRoot->SectionProperties.Add(Pair.Key, Old);
			continue;
		}
		UConfigProperty* Clone = CloneAs(Old, EditorClass, NewRoot);
		ConfigureWidget(Pair.Key, Clone);
		NewRoot->SectionProperties.Add(Pair.Key, Clone);
	}
	Defaults->RootSection = NewRoot;
}

#undef LOCTEXT_NAMESPACE
