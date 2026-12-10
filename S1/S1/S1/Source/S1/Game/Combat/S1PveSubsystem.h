#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Protocol.pb.h"
#include "Game/NetworkMotionBuffer.h"
#include "S1PveSubsystem.generated.h"
class ADesertMonster;
UCLASS()

class S1_API US1PveSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;

	virtual TStatId GetStatId() const override
	{
		RETURN_QUICK_DECLARE_CYCLE_STAT(US1PveSubsystem, STATGROUP_Tickables);
	}

	static bool Enabled(const UWorld* InWorld);
	UFUNCTION(BlueprintCallable, Category = "Combat|Network")
	bool RequestCast(AActor* InActor, AActor* InTarget, int32 InSlot);
	UFUNCTION(BlueprintCallable, Category = "Combat|Network") bool RequestTownRespawn();
	void RequestCancel(AActor* InActor);
	void ResetForRoom();
	void ApplyState(const Protocol::S_PVE_STATE& InPacket);
	void ApplyEvent(const Protocol::S_PVE_EVENT& InPacket);
	AActor* FindPlayer(uint64 InId) const;
	ADesertMonster* FindMonster(uint64 InId) const;

private:
	void Send(Protocol::C_PVE_REQUEST& InPacket);
	UPROPERTY() TMap<int64, TObjectPtr<ADesertMonster>> Monsters;
	TSet<int64> SnapshotMembers;
	TMap<int64, uint64> Generations;
	TMap<int64, Protocol::PveEntity> PendingStates;
	TMap<int64, double> DeadUntil;
	TMap<int64, FNetworkMotionBuffer> MotionBuffers;
	TMap<int64, FNetworkGroundPresentation> GroundPresentation;
	uint64 LocalId = 0, Sequence = 0, LastEvent = 0;
	float RegistrationTimer = 0;
	float PresentationTime = 0;
	bool Registered = false;
};
