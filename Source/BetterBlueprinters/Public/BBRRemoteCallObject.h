#pragma once

#include "CoreMinimal.h"
#include "FGRemoteCallObject.h"
#include "BBRRemoteCallObject.generated.h"

// Carries a buffer zone a dedicated server admin set in their Mods menu to the server, which applies and saves it.
UCLASS(NotBlueprintable)
class BETTERBLUEPRINTERS_API UBBRRemoteCallObject : public UFGRemoteCallObject
{
	GENERATED_BODY()

public:
	// Sets the server's buffer zone if the sending player is a server admin.
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_SetBufferZone(float Meters);

	// Shows Text in the local player's chat.
	UFUNCTION(Client, Reliable)
	void Client_ShowMessage(const FString& Text);

	// Returns the local player's instance, or nullptr (logged) if the server doesn't run the mod.
	static UBBRRemoteCallObject* GetLocal(const UObject* WorldContext);

	// Returns whether the local player is logged in as an admin of the server they're connected to.
	static bool IsLocalAdmin(const UObject* WorldContext);

	// Shows Text in the local player's chat as a Better Blueprinters message.
	static void ShowInChat(const UObject* WorldContext, const FString& Text);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	// Returns the name of the player who owns this object, for messages and the log.
	FString GetPlayerName() const;

	UPROPERTY(Replicated, Meta = (NoAutoJson))
	bool mForceNetField_UBBRRemoteCallObject = false;
};
