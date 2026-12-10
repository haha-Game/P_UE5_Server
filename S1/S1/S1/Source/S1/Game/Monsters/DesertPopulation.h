#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DesertPopulation.generated.h"
class ADesertMonster;

UCLASS()

class S1_API ADesertPopulation : public AActor
{
	GENERATED_BODY()
public:
	ADesertPopulation();
	UPROPERTY(EditAnywhere, Category = "Population", meta = (ClampMin = "1", ClampMax = "1000"))
	int32 MaxMonsters = 400;
	UPROPERTY(EditAnywhere, Category = "Population") TArray<TSubclassOf<ADesertMonster>> MonsterClasses;
	UPROPERTY(EditAnywhere, Category = "Population") FVector2D FieldHalfSize = FVector2D(35000, 27000);
	UPROPERTY(EditAnywhere, Category = "Population") float MinimumSpacing = 1800.f;
	UPROPERTY(EditAnywhere, Category = "Population") float RespawnDelay = 3.f;
	UPROPERTY(EditAnywhere, Category = "Population") float RespawnSeparation = 5000.f;
	UPROPERTY(EditAnywhere, Category = "Population") float ActiveDistance = 6500.f;
	UPROPERTY(EditAnywhere, Category = "Population") int32 RandomSeed = 11212;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Population") int32 CurrentCount = 0;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Population") int32 ActiveCount = 0;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FVacancy
	{
		double ReadyTime;
		FVector PreviousLocation;
		bool Respawn;
	};

	TArray<TWeakObjectPtr<ADesertMonster>> Monsters;
	TArray<FVacancy> Vacancies;
	TArray<int32> Cells;
	int32 CellCursor = 0;
	FRandomStream Random;
	FTimerHandle PopulationTimer;
	bool Ending = false;
	void UpdatePopulation();
	bool SpawnOne(const FVacancy& InVacancy, const TArray<FVector>& InPlayers);
	void RegisterMonster(ADesertMonster* InMonster);
	UFUNCTION() void HandleDestroyed(AActor* InActor);
};
