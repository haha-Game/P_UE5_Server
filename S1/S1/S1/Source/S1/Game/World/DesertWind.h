#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "DesertWind.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;

/** Client-only ambient wind, independent of combat and server simulation. */
UCLASS()

class S1_API ADesertWind : public AActor
{
	GENERATED_BODY()
public:
	ADesertWind();
	virtual void Tick(float DeltaSeconds) override;
	UPROPERTY(EditAnywhere, Category = "Desert Wind", meta = (ClampMin = "0", ClampMax = "2")) float Strength = .9f;

protected:
	virtual void BeginPlay() override;

private:
	void RefreshGround(const FVector& InCenter, APawn* InPawn);
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Dust;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Grains;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> DustMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> GrainMaterial;
	FIntPoint LastCell = FIntPoint(MAX_int32, MAX_int32);
	bool Visible = false;
};

UCLASS()

class S1_API UDesertWindSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
};
