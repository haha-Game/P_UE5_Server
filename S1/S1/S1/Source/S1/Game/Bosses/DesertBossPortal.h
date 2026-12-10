#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Blueprint/UserWidget.h"
#include "DesertBossPortal.generated.h"

UCLASS()

class S1_API UDesertPortalPrompt : public UUserWidget
{
	GENERATED_BODY()
public:
	TWeakObjectPtr<class ADesertBossPortal> Portal;
	TWeakObjectPtr<class ATempleSanctumGate> SanctumGate;
	bool FollowInvite = false;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	UFUNCTION() void Accept();
	UFUNCTION() void Decline();
};

UCLASS()

class S1_API ADesertBossPortal : public AActor
{
	GENERATED_BODY()
public:
	ADesertBossPortal();
	void Initialize(bool InWorldBoss, const FVector& InDestination);
	virtual void BeginPlay() override;
	UPROPERTY(EditAnywhere, Category = "Portal") bool PersistentEntrance = false;
	UPROPERTY(EditAnywhere, Category = "Portal", meta = (EditCondition = "PersistentEntrance")) FVector Destination;
	UPROPERTY(EditAnywhere, Category = "Portal", meta = (EditCondition = "PersistentEntrance")) FText EntrancePrompt;
	UPROPERTY(EditAnywhere, Category = "Portal", meta = (EditCondition = "PersistentEntrance"))
	FRotator ArrivalRotation = FRotator(-15.f, 0.f, 0.f);
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type InReason) override;
	void Respond(bool InAccept);
	bool VictoryReward = false;
	bool FinalVictory = false;
	int64 SourceBossId = 0;
	bool WorldBoss = false;
	bool TempleReturn = false;

private:
	void ClosePrompt();
	float Age = 0.f;
	bool Dismissed = false;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Gate;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> VictoryHalo;
	UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> HaloMaterial;
	UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> Motes;
	UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> GateMaterial;
	UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> MoteMaterial;
	UPROPERTY() TObjectPtr<UDesertPortalPrompt> Prompt;
};
