#include "BBRSubsystem.h"

#include "BBRConfig.h"
#include "BBRRemoteCallObject.h"
#include "BetterBlueprinters.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "Subsystem/SubsystemActorManager.h"
#include "TimerManager.h"

namespace
{
	constexpr float PollSeconds = 1.0f;
	// Seconds without further edits before a server admin's change is sent.
	constexpr double EditSettleSeconds = 2.0;
}

ABBRSubsystem::ABBRSubsystem()
{
	ReplicationPolicy = ESubsystemReplicationPolicy::SpawnOnServer_Replicate;
}

ABBRSubsystem* ABBRSubsystem::Get(const UObject* WorldContext)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	USubsystemActorManager* Manager = World ? World->GetSubsystem<USubsystemActorManager>() : nullptr;
	return Manager ? Manager->GetSubsystemActor<ABBRSubsystem>() : nullptr;
}

double ABBRSubsystem::GetBufferZoneCm(const UObject* WorldContext)
{
	const ABBRSubsystem* Subsystem = Get(WorldContext);
	return Subsystem ? static_cast<double>(Subsystem->mBufferZoneMeters) * 100.0 : 0.0;
}

void ABBRSubsystem::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABBRSubsystem, mBufferZoneMeters);
}

void ABBRSubsystem::BeginPlay()
{
	Super::BeginPlay();
	UBBRConfig::ApplyLogging(UBBRConfig::ReadDetailedLogging(this));
	if (HasAuthority())
	{
		mBufferZoneMeters = UBBRConfig::ReadBufferZoneMeters(this);
	}
	else
	{
		mLastLocalMeters = UBBRConfig::ReadBufferZoneMeters(this);
	}
	UE_LOG(LogBetterBlueprinters, Log, TEXT("Settings subsystem started (%s), buffer zone %.1f m"),
		HasAuthority() ? TEXT("server") : TEXT("client"), mBufferZoneMeters);
	GetWorldTimerManager().SetTimer(mPollTimer, this, &ABBRSubsystem::Poll, PollSeconds, true);
}

void ABBRSubsystem::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(mPollTimer);
	Super::EndPlay(EndPlayReason);
}

void ABBRSubsystem::ApplyConfigNow()
{
	if (!HasAuthority())
	{
		return;
	}
	const float Meters = UBBRConfig::ReadBufferZoneMeters(this);
	if (Meters != mBufferZoneMeters)
	{
		UE_LOG(LogBetterBlueprinters, Log, TEXT("Buffer zone %.1f m -> %.1f m"), mBufferZoneMeters, Meters);
		mBufferZoneMeters = Meters;
		ForceNetUpdate();
	}
}

void ABBRSubsystem::Poll()
{
	UBBRConfig::ApplyLogging(UBBRConfig::ReadDetailedLogging(this));
	if (HasAuthority())
	{
		ApplyConfigNow();
	}
	else
	{
		PollClient();
	}
}

void ABBRSubsystem::PollClient()
{
	const double Now = GetWorld()->GetRealTimeSeconds();
	const float Local = UBBRConfig::ReadBufferZoneMeters(this);
	if (Local != mLastLocalMeters)
	{
		mLastLocalMeters = Local;
		mLastLocalEditTime = Now;
		bLocalEditPending = true;
	}
	if (!bLocalEditPending || Now - mLastLocalEditTime < EditSettleSeconds)
	{
		return;
	}
	bLocalEditPending = false;
	if (Local == mBufferZoneMeters)
	{
		return;
	}

	if (!UBBRRemoteCallObject::IsLocalAdmin(this))
	{
		UE_LOG(LogBetterBlueprinters, Log, TEXT("Local buffer zone change to %.1f m not sent: not a server admin"), Local);
		UBBRRemoteCallObject::ShowInChat(this, FString::Printf(
			TEXT("This server's buffer zone is %s m, and only server admins can change it. Your setting still applies in games you host."),
			*FString::SanitizeFloat(mBufferZoneMeters, 0)));
		return;
	}
	if (UBBRRemoteCallObject* RCO = UBBRRemoteCallObject::GetLocal(this))
	{
		UE_LOG(LogBetterBlueprinters, Log, TEXT("Sending buffer zone %.1f m to the server"), Local);
		RCO->Server_SetBufferZone(Local);
	}
}

void ABBRSubsystem::OnRep_BufferZone()
{
	UE_LOG(LogBetterBlueprinters, Log, TEXT("Server buffer zone is %.1f m"), mBufferZoneMeters);
}
