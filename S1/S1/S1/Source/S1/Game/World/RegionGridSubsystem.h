#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RegionGridSubsystem.generated.h"

/** Transient server-region visualization. Does not modify or partition map assets. */
UCLASS()

class S1_API URegionGridSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual void Tick(float DeltaTime) override;

	virtual TStatId GetStatId() const override
	{
		RETURN_QUICK_DECLARE_CYCLE_STAT(URegionGridSubsystem, STATGROUP_Tickables);
	}

	virtual bool IsTickableInEditor() const override
	{
		return true;
	}

	virtual bool DoesSupportWorldType(EWorldType::Type Type) const override;
	virtual void Deinitialize() override;

private:
	void BuildGrid();
	float GroundHeight(float X, float Y) const;
	float BuildDelay = 0.f;
	TArray<TWeakObjectPtr<class UStaticMeshComponent>> GroundMeshes;
	TArray<TPair<FVector, FVector>> Lines;
	UPROPERTY(Transient) TObjectPtr<class AActor> GridActor;
	UPROPERTY(Transient) TArray<TObjectPtr<class ATextRenderActor>> Labels;
};
