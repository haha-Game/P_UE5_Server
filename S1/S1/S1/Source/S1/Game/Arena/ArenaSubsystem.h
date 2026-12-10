#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Blueprint/UserWidget.h"
#include "ArenaSubsystem.generated.h"

UCLASS()

class S1_API UArenaMatchWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	void Refresh(class UArenaSubsystem* InArena);
	UFUNCTION() void Leave();

private:
	UPROPERTY() TObjectPtr<class UTextBlock> Status;
	UPROPERTY() TObjectPtr<class UTextBlock> Opponent;
	UPROPERTY() TObjectPtr<class UTextBlock> Countdown;
	UPROPERTY() TObjectPtr<class UProgressBar> Health;
	UPROPERTY() TObjectPtr<class UButton> ExitButton;
};

struct FArenaFighter
{
	int64 Id = 0;
	bool AI = false;
	int32 Skin = 0;
	float HP = 1000, MP = 400, Yaw = 0;
	FVector Position = FVector::ZeroVector;
};
UCLASS()

class S1_API UArenaSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual void Deinitialize() override;

	virtual TStatId GetStatId() const override
	{
		RETURN_QUICK_DECLARE_CYCLE_STAT(UArenaSubsystem, STATGROUP_Tickables);
	}

	void Receive(const FString& InMessage);
	void Join(bool InAI);
	void Leave();
	bool RequestSkill(int32 InSlot);
	bool IsParticipant(const AActor* InActor) const;
	bool IsLocalParticipant() const;
	AActor* FindFighter(int64 InId) const;
	bool SelectOpponent();
	int64 LocalId() const;
	int32 Phase = 0;
	int64 Serial = 0, Winner = 0;
	float Remaining = 0, StartFlash = 0;
	FArenaFighter Fighters[2];
	FString Notice;

private:
	void Send(const FString& InCommand);
	void ApplyFighter(int32 InIndex, bool InTeleport);
	bool Locked = false;
	double LastSnapshot = 0;
	TWeakObjectPtr<AActor> Target;
	UPROPERTY() TObjectPtr<UArenaMatchWidget> Widget;
	UPROPERTY() TObjectPtr<class UDecalComponent> Marker;
};
