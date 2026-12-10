#pragma once
#include "CoreMinimal.h"
#include "Game/NetworkMotionBuffer.h"
#include "GameFramework/Character.h"
#include "Blueprint/UserWidget.h"
#include "DesertTown.generated.h"

namespace Protocol
{
	class S_NPC_STATE;
}
class UAnimSequence;
class UStaticMeshComponent;
class ADesertTown;

UCLASS()

class S1_API ADesertResident : public ACharacter
{
	GENERATED_BODY()
public:
	ADesertResident();
	virtual void Tick(float DeltaSeconds) override;
	void Configure(ADesertTown* InTown, int32 InSkin, int32 InRole, int32 InStyle);
	void ApplyNetworkMotion(const FVector& InLocation, float InYaw);
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly) int64 NetworkId = 0;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly) int32 ResidentRole = 0;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly) FName MotionState = TEXT("IDLE");
	UPROPERTY() TObjectPtr<ADesertTown> Town;

private:
	UPROPERTY() TObjectPtr<UAnimSequence> Idle;
	UPROPERTY() TObjectPtr<UAnimSequence> Walk;
	UPROPERTY() TObjectPtr<UAnimSequence> Run;
	UPROPERTY() TObjectPtr<UAnimSequence> Playing;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Hat;
	FVector Home;
	FNetworkMotionBuffer MotionBuffer;
	FVector NetworkPosition;
	float NetworkYaw = 0;
	bool NetworkReady = false;
	float Wait = 2.f;
	bool Travelling = false;
	bool Running = false;
};

UCLASS()

class S1_API UDesertTownPrompt : public UUserWidget
{
	GENERATED_BODY()
public:
	TWeakObjectPtr<ADesertTown> Town;
	bool ExitArena = false;
	virtual TSharedRef<SWidget> RebuildWidget() override;
	UFUNCTION() void Accept();
	UFUNCTION() void Decline();
	UFUNCTION() void MatchAI();
};

UCLASS()

class S1_API ADesertTown : public AActor
{
	GENERATED_BODY()
public:
	ADesertTown();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float SafeRadius = 6000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector ArenaCenter;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector Entrance;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly) TArray<TObjectPtr<ADesertResident>> Residents;
	static bool IsProtected(const UWorld* InWorld, const FVector& InPoint);
	static bool TryInteract(APlayerController* InPlayer);
	void OpenPrompt(APlayerController* InPlayer, bool InExit);
	void ApplyNpcSnapshot(const Protocol::S_NPC_STATE& InState);
	UFUNCTION(BlueprintCallable) void Respond(bool InAccept);
	bool PickDestination(const FVector& InOrigin, float InRadius, FVector& OutPoint) const;

private:
	UPROPERTY() TObjectPtr<UDesertTownPrompt> Prompt;
	TWeakObjectPtr<APlayerController> PromptPlayer;
	bool Leaving = false;
	float GuardTime = 0.f;
	FVector GroundAt(const FVector& InPoint) const;
};
