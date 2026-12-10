#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "S1OriginalVfxSet.generated.h"

class UNiagaraSystem;
USTRUCT(BlueprintType)

struct FS1OriginalVfxEmitter
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString SourceName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UNiagaraSystem> System;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FTransform Transform;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) bool FinishOnImpact = false;
};

UCLASS(BlueprintType)

class S1_API US1OriginalVfxSet : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString SourcePrefab;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FS1OriginalVfxEmitter> Projectile;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FS1OriginalVfxEmitter> Muzzle;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FS1OriginalVfxEmitter> Hit;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float OriginalSpeed = 3500.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float FinishDuration = 5.f;
};
