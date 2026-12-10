#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TempleSanctum.generated.h"

class ACharacter;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;

UCLASS()

class S1_API ATempleBrazierFlame : public AActor
{
	GENERATED_BODY()
public:
	ATempleBrazierFlame();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Flames;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Embers;
	UPROPERTY() TObjectPtr<UPointLightComponent> Glow;
	float Phase = 0.f;
};

UCLASS()

class S1_API ATempleLightTravel : public AActor
{
	GENERATED_BODY()
public:
	ATempleLightTravel();
	bool Initialize(ACharacter* InCharacter, const FVector& InDestination, bool InFollow);
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type InReason) override;

private:
	void RestoreCharacter();
	UPROPERTY() TObjectPtr<ACharacter> Character;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Core;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Trails;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> TrailMaterial;
	UPROPERTY() TArray<TObjectPtr<class USceneComponent>> VisibleChildren;
	UPROPERTY() TObjectPtr<class UCameraComponent> TravelCamera;
	UPROPERTY() TArray<TObjectPtr<class UWidgetComponent>> VisibleWidgets;
	TWeakObjectPtr<AActor> OriginalViewTarget;
	FVector CameraOffset;
	FRotator OriginalCameraRotation;
	FVector Start;
	FVector Destination;
	FVector OriginalScale;
	FRotator OriginalView;
	float Age = 0.f;
	uint8 OriginalMode = 0;
	bool Follow = false;
	bool OriginalTick = true;
	bool OriginalVisible = true;
	bool Restored = false;
	bool Faded = false;
};

UCLASS()

class S1_API ATempleSanctumGate : public AActor
{
	GENERATED_BODY()
public:
	ATempleSanctumGate();
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type InReason) override;
	void Respond(bool InAccept);

private:
	void ClosePrompt();
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Seal;
	UPROPERTY() TObjectPtr<class UDesertPortalPrompt> Prompt;
	bool Dismissed = false;
};
