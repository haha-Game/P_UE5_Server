#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "SunTempleSubsystem.generated.h"

class ACharacter;
class ULevelStreamingDynamic;

/** Keeps the temple in the same packet-connected world without replacing the desert map. */
UCLASS()

class S1_API USunTempleSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	bool EnterTemple(ACharacter* InPlayer);
	bool BeginSanctumTravel(ACharacter* InCharacter, const FVector& InDestination, bool InFollow);

private:
	UFUNCTION() void SanctumShown();
	void AddFlames(ULevelStreamingDynamic* InStream);
	UPROPERTY()
	TSoftObjectPtr<UWorld> SanctumAsset =
		TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Maps/L_SunSanctum.L_SunSanctum")));
	UPROPERTY() TObjectPtr<ULevelStreamingDynamic> SanctumStream;
	bool SanctumReady = false;
	UPROPERTY()
	TSoftClassPtr<class ADesertBoss> SovereignClass = TSoftClassPtr<class ADesertBoss>(
		FSoftObjectPath(TEXT("/Game/Blueprints/Monster/Boss/BP_SandSovereign.BP_SandSovereign_C")));
	UFUNCTION() void TempleShown();
	UPROPERTY()
	TSoftObjectPtr<UWorld> TempleAsset =
		TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Maps/L_SunTemple.L_SunTemple")));
	UPROPERTY() TObjectPtr<ULevelStreamingDynamic> TempleStream;
	bool ReturnGateCreated = false;
};
