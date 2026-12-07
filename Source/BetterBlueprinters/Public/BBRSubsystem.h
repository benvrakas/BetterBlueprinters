#pragma once

#include "CoreMinimal.h"
#include "Subsystem/ModSubsystem.h"
#include "BBRSubsystem.generated.h"

// Holds the buffer zone in force for this game: the host's or server's setting, replicated to every player.
UCLASS()
class BETTERBLUEPRINTERS_API ABBRSubsystem : public AModSubsystem
{
	GENERATED_BODY()

public:
	ABBRSubsystem();

	// Returns the world's instance, or nullptr before it is spawned or replicated.
	static ABBRSubsystem* Get(const UObject* WorldContext);

	// The buffer zone in force in WorldContext's world, in cm; 0 without the subsystem.
	static double GetBufferZoneCm(const UObject* WorldContext);

	// Re-reads the server's settings now instead of at the next poll. Server only.
	void ApplyConfigNow();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// Server: copies the server's settings into the replicated state. Client: sends a server admin's local changes.
	void Poll();
	void PollClient();

	UFUNCTION()
	void OnRep_BufferZone();

	UPROPERTY(ReplicatedUsing = OnRep_BufferZone)
	float mBufferZoneMeters = 0.0f;

	// Client: this player's own setting at the last poll, to detect their edits.
	float mLastLocalMeters = -1.0f;
	// Client: when this player last edited the setting, and the edit not yet sent.
	double mLastLocalEditTime = 0.0;
	bool bLocalEditPending = false;

	FTimerHandle mPollTimer;
};
