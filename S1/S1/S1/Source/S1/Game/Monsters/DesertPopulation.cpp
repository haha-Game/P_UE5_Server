#include "Game/Monsters/DesertPopulation.h"
#include "Game/Combat/S1PveSubsystem.h"
#include "Game/Town/DesertTown.h"
#include "Game/Monsters/DesertMonster.h"
#include "Game/Bosses/DesertBoss.h"
#include "Game/Combat/S1HealthComponent.h"
#include "Game/S1Player.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "NavigationSystem.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "TimerManager.h"

ADesertPopulation::ADesertPopulation()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("PopulationOrigin")));
}

void ADesertPopulation::BeginPlay()
{
	Super::BeginPlay();
	if (!HasAuthority() || US1PveSubsystem::Enabled(GetWorld()))
		return;
	// One manager owns the population in this world.
	for (TActorIterator<ADesertPopulation> It(GetWorld()); It; ++It)
		if (*It != this && It->PopulationTimer.IsValid())
			return;
	Random.Initialize(RandomSeed);
	for (int32 i = 0; i < 480; ++i)
		Cells.Add(i);
	for (int32 i = Cells.Num() - 1; i > 0; --i)
		Cells.Swap(i, Random.RandRange(0, i));
	for (TActorIterator<ADesertMonster> It(GetWorld()); It; ++It)
		if (!It->IsA<ADesertBoss>())
			RegisterMonster(*It);
	for (int32 i = Monsters.Num(); i < MaxMonsters; ++i)
		Vacancies.Add({0, FVector::ZeroVector, false});
	GetWorldTimerManager().SetTimer(PopulationTimer, this, &ADesertPopulation::UpdatePopulation, 1.f, true, 1.f);
}

void ADesertPopulation::RegisterMonster(ADesertMonster* InMonster)
{
	Monsters.Add(InMonster);
	InMonster->OnDestroyed.AddUniqueDynamic(this, &ADesertPopulation::HandleDestroyed);
}

void ADesertPopulation::HandleDestroyed(AActor* InActor)
{
	if (Ending || GetWorld()->bIsTearingDown)
		return;
	Monsters.RemoveAll(
		[InActor](const TWeakObjectPtr<ADesertMonster>& Item)
		{
			return !Item.IsValid() || Item.Get() == InActor;
		});
	if (Monsters.Num() + Vacancies.Num() < MaxMonsters)
		Vacancies.Add(
			{GetWorld()->GetTimeSeconds() + FMath::Max(0.f, RespawnDelay), InActor->GetActorLocation(), true});
	CurrentCount = Monsters.Num();
}

bool ADesertPopulation::SpawnOne(const FVacancy& InVacancy, const TArray<FVector>& InPlayers)
{
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Nav || MonsterClasses.IsEmpty())
		return false;
	for (int32 Attempt = 0; Attempt < 40; ++Attempt)
	{
		const int32 Cell = Cells[CellCursor++ % Cells.Num()];
		const FVector Origin = GetActorLocation();
		const FVector Sample(Origin.X - FieldHalfSize.X + (Cell % 24 + Random.FRand()) * FieldHalfSize.X * 2 / 24,
							 Origin.Y - FieldHalfSize.Y + (Cell / 24 + Random.FRand()) * FieldHalfSize.Y * 2 / 20,
							 Origin.Z);
		FNavLocation Ground;
		FHitResult Surface;
		FCollisionObjectQueryParams GroundObjects(ECC_WorldStatic);
		if (!GetWorld()->LineTraceSingleByObjectType(Surface, FVector(Sample.X, Sample.Y, 10000),
													 FVector(Sample.X, Sample.Y, -3000), GroundObjects))
			continue;
		if (Surface.ImpactNormal.Z < .65f || ADesertTown::IsProtected(GetWorld(), Surface.ImpactPoint))
			continue;
		if (!Nav->ProjectPointToNavigation(Surface.ImpactPoint, Ground, FVector(400, 400, 200)))
			continue;
		if (FMath::Abs(Ground.Location.Z - Surface.ImpactPoint.Z) > 120.f)
			continue;
		if (FMath::Abs(Ground.Location.X - Origin.X) > FieldHalfSize.X ||
			FMath::Abs(Ground.Location.Y - Origin.Y) > FieldHalfSize.Y)
			continue;
		// Keep the arrival plaza, oasis water and high cliff tops clear.
		if (Ground.Location.Z > 2500.f || Ground.Location.Z < -1000.f ||
			Ground.Location.SizeSquared2D() < FMath::Square(3000.f) ||
			FVector::DistSquared2D(Ground.Location, FVector(-6400, 1400, 0)) < FMath::Square(3500.f))
			continue;
		if (InVacancy.Respawn &&
			FVector::DistSquared2D(Ground.Location, InVacancy.PreviousLocation) < FMath::Square(RespawnSeparation))
			continue;
		bool Clear = true;
		for (const FVector& Player : InPlayers)
			if (FVector::DistSquared2D(Player, Ground.Location) < FMath::Square(1800.f))
			{
				Clear = false;
				break;
			}
		if (!Clear)
			continue;
		for (const auto& Weak : Monsters)
			if (Weak.IsValid() &&
				FVector::DistSquared2D(Weak->GetActorLocation(), Ground.Location) < FMath::Square(MinimumSpacing))
			{
				Clear = false;
				break;
			}
		if (!Clear)
			continue;
		TSubclassOf<ADesertMonster> Class = MonsterClasses[Random.RandRange(0, MonsterClasses.Num() - 1)];
		if (!Class)
			continue;
		const ADesertMonster* Defaults = Class->GetDefaultObject<ADesertMonster>();
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
		FVector Location =
			Ground.Location + FVector(0, 0, Defaults->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 4.f);
		ADesertMonster* Monster = GetWorld()->SpawnActor<ADesertMonster>(
			Class, Location, FRotator(0, Random.FRandRange(-180, 180), 0), Params);
		if (!Monster)
			continue;
		RegisterMonster(Monster);
		return true;
	}
	return false;
}

void ADesertPopulation::UpdatePopulation()
{
	TArray<FVector> Players;
	for (TActorIterator<AS1Player> It(GetWorld()); It; ++It)
		Players.Add(It->GetActorLocation());
	int32 Spawned = 0;
	for (int32 i = Vacancies.Num() - 1; i >= 0 && Spawned < 25 && Monsters.Num() < MaxMonsters; --i)
	{
		if (GetWorld()->GetTimeSeconds() < Vacancies[i].ReadyTime)
			continue;
		if (!SpawnOne(Vacancies[i], Players))
			break;
		Vacancies.RemoveAtSwap(i);
		++Spawned;
	}
	ActiveCount = 0;
	for (const auto& Weak : Monsters)
	{
		ADesertMonster* Monster = Weak.Get();
		if (!Monster)
			continue;
		bool Active = false;
		for (const FVector& Player : Players)
			if (FVector::DistSquared2D(Player, Monster->GetActorLocation()) < FMath::Square(ActiveDistance))
			{
				Active = true;
				break;
			}
		if (const US1HealthComponent* Health = Monster->FindComponentByClass<US1HealthComponent>();
			Health && !Health->IsAlive())
			Active = true;
		Monster->SetPopulationActive(Active);
		if (Active)
			++ActiveCount;
	}
	CurrentCount = Monsters.Num();
}

void ADesertPopulation::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Ending = true;
	GetWorldTimerManager().ClearTimer(PopulationTimer);
	for (const auto& Weak : Monsters)
		if (Weak.IsValid())
			Weak->OnDestroyed.RemoveDynamic(this, &ADesertPopulation::HandleDestroyed);
	Super::EndPlay(EndPlayReason);
}
