#include "BBRRemoteCallObject.h"

#include "BBRConfig.h"
#include "BBRSubsystem.h"
#include "BetterBlueprinters.h"
#include "FGChatManager.h"
#include "FGPlayerController.h"
#include "FGPlayerState.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"

namespace
{
	const FLinearColor MessageColor(0.35f, 0.65f, 1.f);

	FChatMessageStruct MakeMessage(const UWorld* World, const FString& Text)
	{
		FChatMessageStruct Message;
		Message.MessageText = FText::FromString(Text);
		Message.MessageType = EFGChatMessageType::CMT_CustomMessage;
		Message.MessageSender = FText::FromString(TEXT("Better Blueprinters"));
		Message.MessageSenderColor = MessageColor;
		const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
		Message.ServerTimeStamp = GameState ? GameState->GetServerWorldTimeSeconds() : 0.f;
		return Message;
	}
}

void UBBRRemoteCallObject::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UBBRRemoteCallObject, mForceNetField_UBBRRemoteCallObject);
}

UBBRRemoteCallObject* UBBRRemoteCallObject::GetLocal(const UObject* WorldContext)
{
	AFGPlayerController* Controller = WorldContext ? Cast<AFGPlayerController>(UGameplayStatics::GetPlayerController(WorldContext, 0)) : nullptr;
	if (!Controller)
	{
		UE_LOG(LogBetterBlueprinters, Warning, TEXT("No local player controller to send settings through"));
		return nullptr;
	}
	UBBRRemoteCallObject* RCO = Controller->GetRemoteCallObjectOfClass<UBBRRemoteCallObject>();
	if (!RCO)
	{
		UE_LOG(LogBetterBlueprinters, Warning, TEXT("Remote call object not registered on the local player (is the mod installed on the server?)"));
	}
	return RCO;
}

bool UBBRRemoteCallObject::IsLocalAdmin(const UObject* WorldContext)
{
	const APlayerController* Controller = WorldContext ? UGameplayStatics::GetPlayerController(WorldContext, 0) : nullptr;
	const AFGPlayerState* State = Controller ? Cast<AFGPlayerState>(Controller->PlayerState) : nullptr;
	return State && State->IsServerAdmin();
}

void UBBRRemoteCallObject::ShowInChat(const UObject* WorldContext, const FString& Text)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (AFGChatManager* ChatManager = World ? AFGChatManager::Get(World) : nullptr)
	{
		ChatManager->AddChatMessageToReceived(MakeMessage(World, Text));
	}
}

FString UBBRRemoteCallObject::GetPlayerName() const
{
	const AFGPlayerController* Controller = GetOwnerPlayerController();
	const APlayerState* State = Controller ? Controller->GetPlayerState<APlayerState>() : nullptr;
	return State ? State->GetPlayerName() : GetNameSafe(Controller);
}

void UBBRRemoteCallObject::Client_ShowMessage_Implementation(const FString& Text)
{
	ShowInChat(this, Text);
}

bool UBBRRemoteCallObject::Server_SetBufferZone_Validate(float Meters)
{
	return FMath::IsFinite(Meters);
}

void UBBRRemoteCallObject::Server_SetBufferZone_Implementation(float Meters)
{
	const AFGPlayerController* Controller = GetOwnerPlayerController();
	const AFGPlayerState* State = Controller ? Cast<AFGPlayerState>(Controller->PlayerState) : nullptr;
	if (!State || !State->IsServerAdmin())
	{
		UE_LOG(LogBetterBlueprinters, Log, TEXT("Ignored buffer zone %.1f m from %s: not a server admin"), Meters, *GetPlayerName());
		Client_ShowMessage(TEXT("Only server admins can change this server's buffer zone. Your setting still applies in games you host."));
		return;
	}
	const float Stored = UBBRConfig::WriteBufferZoneMeters(this, Meters);
	if (Stored < 0.0f)
	{
		UE_LOG(LogBetterBlueprinters, Error, TEXT("Could not store buffer zone %.1f m from admin %s: configuration not registered"), Meters, *GetPlayerName());
		return;
	}
	UE_LOG(LogBetterBlueprinters, Log, TEXT("Admin %s set the buffer zone to %.1f m"), *GetPlayerName(), Stored);
	if (ABBRSubsystem* Subsystem = ABBRSubsystem::Get(this))
	{
		Subsystem->ApplyConfigNow();
	}
	if (AFGChatManager* ChatManager = AFGChatManager::Get(GetWorld()))
	{
		ChatManager->BroadcastChatMessage(MakeMessage(GetWorld(), FString::Printf(
			TEXT("%s set the Blueprint Designer buffer zone to %s m."), *GetPlayerName(), *FString::SanitizeFloat(Stored, 0))));
	}
}
